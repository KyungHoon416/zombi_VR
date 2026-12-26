//! ECLIPSE용 Rapier 3D C ABI.
//!
//! 단위는 m, kg, s이고 Y가 위쪽이다. 월드와 몸은 포인터가 아니라 세대 번호가 든
//! 정수 핸들로 넘긴다. 해제된 핸들을 다시 쓰면 오류 코드를 돌려준다.
//! 모든 함수는 panic을 잡아 `ECL_ERR_PANIC`으로 바꾼다.

use rapier3d::parry::query::{self, ShapeCastOptions};
use rapier3d::parry::shape::Capsule;
use rapier3d::prelude::*;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::Mutex;

pub const ECL_ABI_VERSION: u32 = 1;

pub const ECL_OK: i32 = 0;
pub const ECL_ERR_WORLD: i32 = 1;
pub const ECL_ERR_BODY: i32 = 2;
pub const ECL_ERR_ARGUMENT: i32 = 3;
pub const ECL_ERR_PANIC: i32 = 4;

const KIND_CAPSULE: u128 = 1;
const KIND_OBSTACLE: u128 = 2;
const KIND_GROUND: u128 = 3;

/// 이 거리보다 가까우면 맞닿은 것으로 본다. Rapier는 떨어진 쌍도 예측 접촉으로 보고한다.
const CONTACT_DISTANCE: f32 = 0.005;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct EclVec3 {
    pub x: f32,
    pub y: f32,
    pub z: f32,
}

impl EclVec3 {
    fn finite(self) -> bool {
        self.x.is_finite() && self.y.is_finite() && self.z.is_finite()
    }
    fn to_vec(self) -> Vector {
        Vector::new(self.x, self.y, self.z)
    }
    fn from_vec(v: Vector) -> Self {
        Self {
            x: v.x,
            y: v.y,
            z: v.z,
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct EclCapsuleDesc {
    /// 캡슐 중심.
    pub center: EclVec3,
    pub radius: f32,
    /// 원통 부분의 절반 높이. 전체 높이는 2 * (half_height + radius).
    pub half_height: f32,
    pub mass: f32,
    pub linear_damping: f32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct EclBodyState {
    pub center: EclVec3,
    pub velocity: EclVec3,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct EclContact {
    /// 1이면 접촉 중.
    pub touching: i32,
    pub point: EclVec3,
    /// 표면 사이 거리. 음수면 파고든 깊이.
    pub distance: f32,
    /// 직전 스텝의 접촉 충격량 크기 (N·s).
    pub impulse: f32,
}

struct Slot {
    generation: u32,
    world: Option<Box<PhysicsWorld>>,
}

static WORLDS: Mutex<Vec<Slot>> = Mutex::new(Vec::new());

fn guard(f: impl FnOnce() -> Result<(), i32>) -> i32 {
    match catch_unwind(AssertUnwindSafe(f)) {
        Ok(Ok(())) => ECL_OK,
        Ok(Err(code)) => code,
        Err(_) => ECL_ERR_PANIC,
    }
}

fn worlds() -> std::sync::MutexGuard<'static, Vec<Slot>> {
    WORLDS.lock().unwrap_or_else(|e| e.into_inner())
}

fn with_world(id: u64, f: impl FnOnce(&mut PhysicsWorld) -> Result<(), i32>) -> i32 {
    guard(|| {
        let mut slots = worlds();
        let index = (id as u32).checked_sub(1).ok_or(ECL_ERR_WORLD)? as usize;
        let slot = slots.get_mut(index).ok_or(ECL_ERR_WORLD)?;
        if slot.generation != (id >> 32) as u32 {
            return Err(ECL_ERR_WORLD);
        }
        f(slot.world.as_mut().ok_or(ECL_ERR_WORLD)?)
    })
}

fn pack(h: RigidBodyHandle) -> u64 {
    let (index, generation) = h.into_raw_parts();
    ((generation as u64) << 32) | (index as u64 + 1)
}

fn unpack(id: u64) -> Result<RigidBodyHandle, i32> {
    let index = (id as u32).checked_sub(1).ok_or(ECL_ERR_BODY)?;
    Ok(RigidBodyHandle::from_raw_parts(index, (id >> 32) as u32))
}

fn capsule_body(w: &mut PhysicsWorld, id: u64) -> Result<&mut RigidBody, i32> {
    let body = w.bodies.get_mut(unpack(id)?).ok_or(ECL_ERR_BODY)?;
    if body.user_data != KIND_CAPSULE {
        return Err(ECL_ERR_BODY);
    }
    Ok(body)
}

fn check(ok: bool) -> Result<(), i32> {
    if ok {
        Ok(())
    } else {
        Err(ECL_ERR_ARGUMENT)
    }
}

/// # Safety
/// `out`은 null이거나 쓰기 가능한 주소여야 한다.
unsafe fn write<T>(out: *mut T, value: T) -> Result<(), i32> {
    check(!out.is_null())?;
    out.write(value);
    Ok(())
}

fn kind_of(w: &PhysicsWorld, c: &Collider) -> u128 {
    c.parent()
        .and_then(|h| w.bodies.get(h))
        .map_or(0, |b| b.user_data)
}

#[no_mangle]
pub extern "C" fn ecl_abi_version() -> u32 {
    ECL_ABI_VERSION
}

/// 윗면이 Y=0인 고정 지면이 있는 월드를 만든다.
///
/// # Safety
/// `out_world`는 유효한 쓰기 주소여야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_world_create(dt: f32, out_world: *mut u64) -> i32 {
    guard(|| {
        check(!out_world.is_null() && dt.is_finite() && dt > 0.0)?;
        let mut w = Box::new(PhysicsWorld::new());
        w.gravity = Vector::new(0.0, -9.81, 0.0);
        w.integration_parameters.dt = dt;
        w.insert(
            RigidBodyBuilder::fixed()
                .translation(Vector::new(0.0, -0.5, 0.0))
                .user_data(KIND_GROUND),
            // 지면 마찰은 0이다. 수평 감속은 이동 제어와 선형 감쇠가 맡는다.
            ColliderBuilder::cuboid(100.0, 0.5, 100.0)
                .friction(0.0)
                .friction_combine_rule(CoefficientCombineRule::Min),
        );
        let mut slots = worlds();
        let index = match slots.iter().position(|s| s.world.is_none()) {
            Some(i) => i,
            None => {
                slots.push(Slot {
                    generation: 0,
                    world: None,
                });
                slots.len() - 1
            }
        };
        let slot = &mut slots[index];
        slot.generation = slot.generation.wrapping_add(1);
        slot.world = Some(w);
        write(
            out_world,
            ((slot.generation as u64) << 32) | (index as u64 + 1),
        )
    })
}

#[no_mangle]
pub extern "C" fn ecl_world_destroy(world: u64) -> i32 {
    guard(|| {
        let mut slots = worlds();
        let index = (world as u32).checked_sub(1).ok_or(ECL_ERR_WORLD)? as usize;
        let slot = slots.get_mut(index).ok_or(ECL_ERR_WORLD)?;
        if slot.generation != (world >> 32) as u32 || slot.world.is_none() {
            return Err(ECL_ERR_WORLD);
        }
        slot.world = None;
        Ok(())
    })
}

/// 살아 있는 월드 수. 누수 검사용.
#[no_mangle]
pub extern "C" fn ecl_world_count() -> u32 {
    worlds().iter().filter(|s| s.world.is_some()).count() as u32
}

#[no_mangle]
pub extern "C" fn ecl_world_step(world: u64) -> i32 {
    with_world(world, |w| {
        w.step();
        Ok(())
    })
}

/// 회전이 잠긴 Dynamic 캡슐을 추가한다.
///
/// # Safety
/// 두 포인터 모두 유효해야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_capsule_add(
    world: u64,
    desc: *const EclCapsuleDesc,
    out_body: *mut u64,
) -> i32 {
    with_world(world, |w| {
        check(!desc.is_null() && !out_body.is_null())?;
        let d = *desc;
        check(d.center.finite())?;
        check(d.radius > 0.0 && d.half_height > 0.0 && d.mass > 0.0 && d.linear_damping >= 0.0)?;
        check(d.radius.is_finite() && d.half_height.is_finite() && d.mass.is_finite())?;
        let (h, _) = w.insert(
            RigidBodyBuilder::dynamic()
                .translation(d.center.to_vec())
                .lock_rotations()
                .linear_damping(d.linear_damping)
                .can_sleep(false)
                .user_data(KIND_CAPSULE),
            ColliderBuilder::capsule_y(d.half_height, d.radius)
                .mass(d.mass)
                .friction(0.0)
                .restitution(0.0),
        );
        write(out_body, pack(h))
    })
}

/// 고정 상자 장애물을 추가한다. `yaw`는 Y축 회전(rad).
///
/// # Safety
/// `out_body`는 유효한 쓰기 주소여야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_box_add(
    world: u64,
    center: EclVec3,
    half_extents: EclVec3,
    yaw: f32,
    out_body: *mut u64,
) -> i32 {
    with_world(world, |w| {
        check(!out_body.is_null() && center.finite() && half_extents.finite() && yaw.is_finite())?;
        check(half_extents.x > 0.0 && half_extents.y > 0.0 && half_extents.z > 0.0)?;
        let (h, _) = w.insert(
            RigidBodyBuilder::fixed()
                .translation(center.to_vec())
                .rotation(Vector::new(0.0, yaw, 0.0))
                .user_data(KIND_OBSTACLE),
            ColliderBuilder::cuboid(half_extents.x, half_extents.y, half_extents.z).friction(0.0),
        );
        write(out_body, pack(h))
    })
}

#[no_mangle]
pub extern "C" fn ecl_body_remove(world: u64, body: u64) -> i32 {
    with_world(world, |w| {
        w.remove_body(unpack(body)?).ok_or(ECL_ERR_BODY)?;
        Ok(())
    })
}

/// 수평 목표 속도를 향해 제한된 임펄스를 한 번 준다. 다음 스텝에 반영된다.
/// 속도를 덮어쓰지 않으므로 충돌로 생긴 속도 변화가 남는다.
#[no_mangle]
pub extern "C" fn ecl_capsule_drive(
    world: u64,
    body: u64,
    target_vx: f32,
    target_vz: f32,
    max_accel: f32,
) -> i32 {
    with_world(world, |w| {
        check(target_vx.is_finite() && target_vz.is_finite())?;
        check(max_accel.is_finite() && max_accel >= 0.0)?;
        let dt = w.integration_parameters.dt;
        let b = capsule_body(w, body)?;
        let v = b.linvel();
        // Rapier는 감쇠 전 속도로 위치를 옮긴다. 목표를 보정하면 실제 이동이 그만큼 빨라진다.
        let (mut dx, mut dz) = (target_vx - v.x, target_vz - v.z);
        let len = (dx * dx + dz * dz).sqrt();
        let limit = max_accel * dt;
        if len > limit {
            let k = limit / len;
            dx *= k;
            dz *= k;
        }
        let m = b.mass();
        b.apply_impulse(Vector::new(dx * m, 0.0, dz * m), true);
        Ok(())
    })
}

/// 재동기화용 순간 이동. 이전 속도를 지운다.
#[no_mangle]
pub extern "C" fn ecl_capsule_teleport(world: u64, body: u64, center: EclVec3) -> i32 {
    with_world(world, |w| {
        check(center.finite())?;
        let b = capsule_body(w, body)?;
        b.set_translation(center.to_vec(), true);
        b.set_linvel(Vector::new(0.0, 0.0, 0.0), true);
        Ok(())
    })
}

/// # Safety
/// `out_state`는 유효한 쓰기 주소여야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_capsule_state(
    world: u64,
    body: u64,
    out_state: *mut EclBodyState,
) -> i32 {
    with_world(world, |w| {
        let b = capsule_body(w, body)?;
        let s = EclBodyState {
            center: EclVec3::from_vec(b.translation()),
            velocity: EclVec3::from_vec(b.linvel()),
        };
        write(out_state, s)
    })
}

/// 직전 스텝에서 계산된 두 몸의 접촉을 조회한다.
///
/// # Safety
/// `out_contact`는 유효한 쓰기 주소여야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_contact(
    world: u64,
    a: u64,
    b: u64,
    out_contact: *mut EclContact,
) -> i32 {
    with_world(world, |w| {
        let collider = |id: u64| -> Result<ColliderHandle, i32> {
            let body = w.bodies.get(unpack(id)?).ok_or(ECL_ERR_BODY)?;
            body.colliders().first().copied().ok_or(ECL_ERR_BODY)
        };
        let (ca, cb) = (collider(a)?, collider(b)?);
        let mut out = EclContact::default();
        // 접촉 매니폴드의 dist는 해석 전 값이 재사용되므로 현재 위치로 다시 잰다.
        let c1 = w.colliders.get(ca).ok_or(ECL_ERR_BODY)?;
        let c2 = w.colliders.get(cb).ok_or(ECL_ERR_BODY)?;
        let now = query::contact(
            c1.position(),
            c1.shape(),
            c2.position(),
            c2.shape(),
            CONTACT_DISTANCE,
        )
        .map_err(|_| ECL_ERR_ARGUMENT)?;
        if let Some(c) = now {
            out.point = EclVec3::from_vec((c.point1 + c.point2) * 0.5);
            out.distance = c.dist;
            out.touching = 1;
        }
        if let Some(pair) = w.contact_pair(ca, cb) {
            out.impulse = pair.total_impulse_magnitude();
        }
        write(out_contact, out)
    })
}

/// 장애물만 검사하는 선분. 막히면 `out_blocked`가 1이다.
///
/// # Safety
/// `out_blocked`는 유효한 쓰기 주소여야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_segment_blocked(
    world: u64,
    from: EclVec3,
    to: EclVec3,
    out_blocked: *mut i32,
) -> i32 {
    with_world(world, |w| {
        check(from.finite() && to.finite())?;
        let ray = Ray::new(from.to_vec(), to.to_vec() - from.to_vec());
        // 스텝 전에 추가한 장애물도 바로 보이도록 전체를 직접 검사한다. 개수가 적다.
        let hit = w.colliders.iter().any(|(_, c)| {
            kind_of(w, c) == KIND_OBSTACLE
                && c.shape().cast_ray(c.position(), &ray, 1.0, true).is_some()
        });
        write(out_blocked, i32::from(hit))
    })
}

/// 캡슐을 수평 방향으로 밀어 봤을 때 장애물까지 갈 수 있는 거리.
///
/// # Safety
/// `out_distance`는 유효한 쓰기 주소여야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_capsule_sweep(
    world: u64,
    center: EclVec3,
    radius: f32,
    half_height: f32,
    dir_x: f32,
    dir_z: f32,
    max_distance: f32,
    out_distance: *mut f32,
) -> i32 {
    with_world(world, |w| {
        check(center.finite() && radius > 0.0 && half_height > 0.0)?;
        check(dir_x.is_finite() && dir_z.is_finite() && max_distance.is_finite())?;
        let shape = Capsule::new_y(half_height, radius);
        let pose = Pose::from_translation(center.to_vec());
        let options = ShapeCastOptions {
            max_time_of_impact: max_distance,
            stop_at_penetration: false,
            ..Default::default()
        };
        let mut best = max_distance;
        for (_, c) in w.colliders.iter() {
            if kind_of(w, c) != KIND_OBSTACLE {
                continue;
            }
            let hit = query::cast_shapes(
                &pose,
                Vector::new(dir_x, 0.0, dir_z),
                &shape,
                c.position(),
                Vector::new(0.0, 0.0, 0.0),
                c.shape(),
                options,
            )
            .map_err(|_| ECL_ERR_ARGUMENT)?;
            if let Some(h) = hit {
                best = best.min(h.time_of_impact);
            }
        }
        write(out_distance, best)
    })
}

/// 지정 위치의 캡슐이 다른 몸이나 장애물과 겹치지 않으면 1. `ignore`는 0이면 무시하지 않는다.
///
/// # Safety
/// `out_free`는 유효한 쓰기 주소여야 한다.
#[no_mangle]
pub unsafe extern "C" fn ecl_capsule_free(
    world: u64,
    center: EclVec3,
    radius: f32,
    half_height: f32,
    ignore: u64,
    out_free: *mut i32,
) -> i32 {
    with_world(world, |w| {
        check(center.finite() && radius > 0.0 && half_height > 0.0)?;
        let shape = Capsule::new_y(half_height, radius);
        let pose = Pose::from_translation(center.to_vec());
        let skip = if ignore == 0 {
            None
        } else {
            Some(unpack(ignore)?)
        };
        for (_, c) in w.colliders.iter() {
            if kind_of(w, c) == KIND_GROUND || (skip.is_some() && c.parent() == skip) {
                continue;
            }
            // 위치를 방금 바꾼 몸도 맞게 보도록 충돌체가 아니라 몸의 위치를 쓴다.
            let at = c
                .parent()
                .and_then(|h| w.bodies.get(h))
                .map_or(*c.position(), |b| *b.position());
            if query::intersection_test(&pose, &shape, &at, c.shape())
                .map_err(|_| ECL_ERR_ARGUMENT)?
                .intersecting
            {
                return write(out_free, 0);
            }
        }
        write(out_free, 1)
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    const DT: f32 = 1.0 / 60.0;

    fn world() -> u64 {
        let mut w = 0;
        assert_eq!(unsafe { ecl_world_create(DT, &mut w) }, ECL_OK);
        w
    }

    fn capsule(w: u64, x: f32, z: f32) -> u64 {
        let d = EclCapsuleDesc {
            center: EclVec3 { x, y: 0.85, z },
            radius: 0.28,
            half_height: 0.57,
            mass: 75.0,
            linear_damping: 0.0,
        };
        let mut b = 0;
        assert_eq!(unsafe { ecl_capsule_add(w, &d, &mut b) }, ECL_OK);
        b
    }

    fn state(w: u64, b: u64) -> EclBodyState {
        let mut s = EclBodyState::default();
        assert_eq!(unsafe { ecl_capsule_state(w, b, &mut s) }, ECL_OK);
        s
    }

    /// 마주 보고 구동 없이 부딪혀 운동량이 보존되고 둘 다 속도가 변하는지 본다.
    fn collide() -> (EclBodyState, EclBodyState) {
        let w = world();
        let (a, b) = (capsule(w, -1.0, 0.0), capsule(w, 1.0, 0.0));
        for (id, v) in [(a, 1.5), (b, -0.5)] {
            // 가속 한도를 크게 두어 한 번에 초기 속도를 준다.
            assert_eq!(ecl_capsule_drive(w, id, v, 0.0, 1000.0), ECL_OK);
        }
        let mut touched = false;
        for _ in 0..120 {
            assert_eq!(ecl_world_step(w), ECL_OK);
            let mut c = EclContact::default();
            assert_eq!(unsafe { ecl_contact(w, a, b, &mut c) }, ECL_OK);
            touched |= c.touching == 1 && c.impulse > 0.0;
        }
        assert!(touched);
        let r = (state(w, a), state(w, b));
        assert_eq!(ecl_world_destroy(w), ECL_OK);
        r
    }

    #[test]
    fn both_bodies_change_velocity_and_momentum_is_kept() {
        let (a, b) = collide();
        assert!(a.velocity.x < 1.4, "{a:?}");
        assert!(b.velocity.x > -0.4, "{b:?}");
        assert!(
            (a.velocity.x + b.velocity.x - 1.0).abs() < 0.02,
            "{a:?} {b:?}"
        );
        assert!(b.center.x - a.center.x > 0.55);
        assert!(
            (a.center.y - 0.85).abs() < 0.01,
            "지면에 서 있어야 한다: {a:?}"
        );
    }

    #[test]
    fn recreate_gives_identical_result() {
        let (a1, b1) = collide();
        let (a2, b2) = collide();
        assert_eq!(a1.center, a2.center);
        assert_eq!(b1.velocity, b2.velocity);
    }

    #[test]
    fn stale_handles_and_bad_arguments_are_rejected() {
        let w = world();
        let b = capsule(w, 0.0, 0.0);
        assert_eq!(
            ecl_capsule_drive(w, b, f32::NAN, 0.0, 1.0),
            ECL_ERR_ARGUMENT
        );
        assert_eq!(ecl_body_remove(w, b), ECL_OK);
        assert_eq!(ecl_body_remove(w, b), ECL_ERR_BODY);
        let c = capsule(w, 0.0, 0.0);
        assert_ne!(b, c, "재사용한 칸이라도 핸들은 달라야 한다");
        assert_eq!(ecl_capsule_drive(w, b, 1.0, 0.0, 1.0), ECL_ERR_BODY);
        assert_eq!(
            unsafe { ecl_capsule_state(w, c, std::ptr::null_mut()) },
            ECL_ERR_ARGUMENT
        );
        assert_eq!(ecl_world_destroy(w), ECL_OK);
        assert_eq!(ecl_world_destroy(w), ECL_ERR_WORLD);
        assert_eq!(ecl_world_step(w), ECL_ERR_WORLD);
        assert_eq!(ecl_world_step(0), ECL_ERR_WORLD);
    }

    #[test]
    fn obstacle_queries_work_before_first_step() {
        let w = world();
        let mut o = 0;
        let half = EclVec3 {
            x: 0.1,
            y: 1.0,
            z: 0.5,
        };
        let at = EclVec3 {
            x: 1.0,
            y: 1.0,
            z: 0.0,
        };
        assert_eq!(unsafe { ecl_box_add(w, at, half, 0.0, &mut o) }, ECL_OK);
        let from = EclVec3 {
            x: 0.0,
            y: 1.0,
            z: 0.0,
        };
        let mut blocked = 0;
        let mut seg = |z: f32| {
            let to = EclVec3 { x: 2.0, y: 1.0, z };
            assert_eq!(
                unsafe { ecl_segment_blocked(w, from, to, &mut blocked) },
                ECL_OK
            );
            blocked
        };
        assert_eq!(seg(0.0), 1);
        assert_eq!(seg(3.0), 0);
        let (mut d, mut free) = (0.0, 0);
        let c = EclVec3 {
            x: 0.0,
            y: 0.85,
            z: 0.0,
        };
        unsafe {
            assert_eq!(
                ecl_capsule_sweep(w, c, 0.28, 0.57, 1.0, 0.0, 3.0, &mut d),
                ECL_OK
            );
            assert!((d - 0.62).abs() < 0.01, "{d}");
            assert_eq!(ecl_capsule_free(w, c, 0.28, 0.57, 0, &mut free), ECL_OK);
            assert_eq!(free, 1);
            let inside = EclVec3 { x: 0.9, ..c };
            assert_eq!(
                ecl_capsule_free(w, inside, 0.28, 0.57, 0, &mut free),
                ECL_OK
            );
            assert_eq!(free, 0);
        }
        assert_eq!(ecl_world_destroy(w), ECL_OK);
    }
}
