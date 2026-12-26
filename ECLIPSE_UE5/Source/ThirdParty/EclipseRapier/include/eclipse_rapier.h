// ECLIPSE Rapier 3D C ABI. 구현은 Native/eclipse_rapier/src/lib.rs.
// 단위는 m, kg, s. Y가 위쪽. 핸들 0은 항상 무효다.
#pragma once

#include <stdint.h>

#define ECL_ABI_VERSION 1u

#define ECL_OK 0
#define ECL_ERR_WORLD 1    // 해제됐거나 잘못된 월드 핸들
#define ECL_ERR_BODY 2     // 해제됐거나 종류가 다른 몸 핸들
#define ECL_ERR_ARGUMENT 3 // null 포인터, 비유한 값, 범위 밖 값
#define ECL_ERR_PANIC 4    // 라이브러리 내부 오류. 월드를 버리고 다시 만들 것

#ifdef __cplusplus
extern "C" {
#endif

typedef struct EclVec3 { float x, y, z; } EclVec3;

typedef struct EclCapsuleDesc {
	EclVec3 center;
	float radius;
	float half_height; // 원통 부분의 절반. 전체 높이 = 2 * (half_height + radius)
	float mass;
	float linear_damping;
} EclCapsuleDesc;

typedef struct EclBodyState { EclVec3 center; EclVec3 velocity; } EclBodyState;

typedef struct EclContact {
	int32_t touching;
	EclVec3 point;
	float distance;
	float impulse;
} EclContact;

uint32_t ecl_abi_version(void);

int32_t ecl_world_create(float dt, uint64_t* out_world);
int32_t ecl_world_destroy(uint64_t world);
uint32_t ecl_world_count(void);
int32_t ecl_world_step(uint64_t world);

int32_t ecl_capsule_add(uint64_t world, const EclCapsuleDesc* desc, uint64_t* out_body);
int32_t ecl_box_add(uint64_t world, EclVec3 center, EclVec3 half_extents, float yaw, uint64_t* out_body);
int32_t ecl_body_remove(uint64_t world, uint64_t body);

int32_t ecl_capsule_drive(uint64_t world, uint64_t body, float target_vx, float target_vz, float max_accel);
int32_t ecl_capsule_teleport(uint64_t world, uint64_t body, EclVec3 center);
int32_t ecl_capsule_state(uint64_t world, uint64_t body, EclBodyState* out_state);

int32_t ecl_contact(uint64_t world, uint64_t a, uint64_t b, EclContact* out_contact);
int32_t ecl_segment_blocked(uint64_t world, EclVec3 from, EclVec3 to, int32_t* out_blocked);
int32_t ecl_capsule_sweep(uint64_t world, EclVec3 center, float radius, float half_height,
	float dir_x, float dir_z, float max_distance, float* out_distance);
int32_t ecl_capsule_free(uint64_t world, EclVec3 center, float radius, float half_height,
	uint64_t ignore, int32_t* out_free);

#ifdef __cplusplus
}
#endif
