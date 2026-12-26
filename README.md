# ECLIPSE · UE 5.9 모바일 AR

휴대폰을 든 사용자와 좀비가 같은 Rapier 3D 월드의 Dynamic 캡슐로 움직이고 부딪히는 AR 전투 프로젝트다.

> **현재 상태 (2026-12-26)**: Rapier 네이티브 라이브러리와 전투 코어는 모의 입력으로 검증했다.
> UE 5.9 컴파일, PIE, MCP 작업, 실기기 실행은 아직 하지 않았다.
> 자세한 내용은 [PROGRESS.md](ECLIPSE_UE5/Docs/PROGRESS.md)에 있다.

| 추격과 공격 | 정면과 비스듬한 충돌 |
|---|---|
| ![검증 A](ECLIPSE_UE5/Docs/Evidence/chase.gif) | ![검증 B](ECLIPSE_UE5/Docs/Evidence/contact.gif) |

두 GIF는 `Docs/Evidence`의 물리 로그로 그렸다. PIE나 실기기 화면이 아니다.

## 폴더

| 경로 | 내용 |
|---|---|
| `ECLIPSE_UE5/Native/eclipse_rapier` | Rapier 3D 0.36.1을 감싼 Rust C ABI |
| `ECLIPSE_UE5/Source/ECLIPSE_UE5/Core` | 좌표, 추격, 충돌, 공격 판정 (UE 비의존 C++) |
| `ECLIPSE_UE5/Source/ECLIPSE_UE5/Game` | AR 입력, 워커 액터, HUD와 탑뷰 |
| `ECLIPSE_UE5/Source/ThirdParty/EclipseRapier` | 헤더와 Win64·iOS·Android 정적 라이브러리 |
| `ECLIPSE_UE5/Tests`, `ECLIPSE_UE5/Tools` | 검증 프로그램과 빌드·시험·GIF 스크립트 |
| `ECLIPSE_UE5/Docs` | 계획, 진행 기록, 에디터 작업 절차, 검증 로그 |

## 시작하기

UE 5.9와 Visual Studio의 C++ 게임 개발 도구를 설치한 뒤 `ECLIPSE_UE5/ECLIPSE_UE5.uproject`를 연다.
라이브러리가 들어 있으므로 Rust는 네이티브 코드를 고칠 때만 필요하다.

에디터에서 Play를 누르면 모의 입력으로 동작한다.

| 키 | 동작 |
|---|---|
| WASD, 마우스 | 휴대폰 이동과 회전 |
| 클릭 또는 Space | 바닥 확인, 복구 확인, 사격 |
| T | 추적 손실 흉내 |
| Tab | 개발용 탑뷰 |
| R | 다시 시작 |

## 시험

Rust와 llvm-mingw가 필요하다. 도구 위치는 `ECLIPSE_TOOLS` 환경 변수로 지정하거나 PATH에 넣는다.

```powershell
.\ECLIPSE_UE5\Tools\Run-Tests.ps1     # Rust와 전투 코어 시험, 물리 로그 저장
.\ECLIPSE_UE5\Tools\Run-Tests-MSVC.ps1  # Visual Studio만으로 전투 코어 시험
.\ECLIPSE_UE5\Tools\Render-Gif.ps1    # 로그를 GIF로 변환
.\ECLIPSE_UE5\Tools\Build-Rapier.ps1  # 플랫폼 라이브러리 다시 만들기
```
