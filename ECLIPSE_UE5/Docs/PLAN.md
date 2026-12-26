# ECLIPSE UE 5.9 · 시스템 구조와 개발 계획

작성일 2026-12-26. 개발은 Claude Code 한 명이 맡는다.

## 1. 점검 결과

| 항목 | 상태 |
|---|---|
| 기존 프로젝트 | 없음. 작업 폴더와 원격 저장소 모두 비어 있었다 |
| Unreal Engine 5.9 | 이 PC에 없음 (Epic Launcher만 있음) |
| Visual Studio C++ / Windows SDK | 없음 |
| Unreal MCP | 연결 안 됨. 에디터가 없고 세션에 관련 도구도 없다 |
| Xcode, Android SDK/NDK | 없음. iOS 링크와 서명에는 Mac이 필요하다 |
| Rust 1.101.0, llvm-mingw, MinGit | 사용자 승인 후 휴대용으로 준비 |

키트에는 WebAR 소스가 없다. 따라서 `walking.mts` 등 기존 코드와 직접 대조하지 못했고, 지시서의 수치와 GIF로 동작을 옮겼다.

## 2. 참고 GIF 분석

| 자료 | 확인한 동작 | 이번 구현의 대응 |
|---|---|---|
| WebAR_Motion (275프레임) | 회전하면 시야만 돌고 거리는 3.05 m 유지. 옆걸음에 추격 방향 변경, 후퇴로 회피, 정지 시 HP 100→80 | 검증 A |
| 19-8.2 Chase (194프레임) | 휴대폰과 몸을 따로 표시. 걷는 중 간격 약 0.07 m, 빗나간 뒤 RECOVER, 재추격 후 0.99 m 명중 | 검증 A, 간격 기록 |
| 19-8.2 Contact (108프레임) | 75 kg, 1.05 m/s 접근. 정면은 상대를 밀고, 0.45 m 어긋나면 양쪽이 옆으로 갈라짐 | 검증 B |

GIF는 비교 자료일 뿐이며 이번 검증 결과로 쓰지 않는다.

## 3. 구조

```mermaid
flowchart TD
  AR[AR 추적 포즈] --> CAM[렌더 카메라·조준·시야]
  AR --> COORD[앵커 역변환과 단위 변환]
  COORD --> FILTER[손떨림·점프 필터]
  FILTER --> PDRIVE[플레이어 제한 임펄스]
  PBODY[플레이어 Dynamic 캡슐] --> AI[워커 추격 의도]
  AI --> ZDRIVE[워커 제한 임펄스]
  PDRIVE --> RAPIER[(하나의 Rapier 월드 · 60Hz)]
  ZDRIVE --> RAPIER
  RAPIER --> PBODY
  RAPIER --> ZBODY[워커 Dynamic 캡슐]
  PBODY --> STRIKE[타격 판정 · 공격 ID당 1회]
  ZBODY --> STRIKE
  CAM --> STRIKE
  STRIKE --> VIEW[UE 모델·HUD·탑뷰]
  RAPIER --> VIEW
```

| 층 | 위치 | 역할 |
|---|---|---|
| Rapier C ABI | `Native/eclipse_rapier` | 월드, 캡슐, 구동, 스텝, 접촉, 광선 |
| 전투 코어 | `Source/ECLIPSE_UE5/Core` | 좌표, 필터, AI, 판정, 고정 스텝. UE 헤더에 의존하지 않아 에디터 없이 시험할 수 있다 |
| UE 연결 | `Source/ECLIPSE_UE5/Game` | AR 입력, 액터, HUD, 탑뷰. 상태를 표시만 하고 피해를 계산하지 않는다 |

물리는 앵커 로컬 공간에서 돌고 지면은 항상 Y=0이다. 바닥 보정은 앵커 변환 한 곳에만 적용되므로 모델과 캡슐이 함께 움직이고 두 번 더해지지 않는다.

## 4. 단계와 통과 조건

| 단계 | 내용 | 통과 조건 |
|---|---|---|
| 1 | Rapier 네이티브 | 생성→접근→충돌→양쪽 속도 변화→해제→재생성 |
| 2 | 워커 전투 코어 | 검증 A·B·C와 경계값 시험 |
| 3 | UE 5.9 컴파일과 PIE | 에디터 빌드, 모의 입력으로 플레이 |
| 4 | MCP 실습과 에셋 | SM_EclipseShield, BP_EclipseShield, BP_Walker |
| 5 | iPhone 실기기, 이후 Android | arm64 링크·실행, 추적 안정성과 프레임 측정 |
| 6 | 방패 기사 3분 전투 | 지시서 8장 인수 조건 |

이번 1차 범위는 단계 1과 2, 그리고 단계 3의 소스 작성이다. 단계 3의 컴파일부터는 UE 5.9와 Visual Studio가 필요하다.

지시서의 순서는 MCP 실습이 먼저지만 에디터가 없어 막혀 있다. 독립적으로 진행할 수 있는 Rapier 검증을 앞으로 옮겼다.
