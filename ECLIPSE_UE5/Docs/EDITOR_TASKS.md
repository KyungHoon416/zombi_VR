# 에디터 작업 절차

에디터가 없어 만들지 못한 에셋과 확인 항목이다. 모두 미실시다.

## 1. 첫 컴파일과 PIE

1. UE 5.9와 Visual Studio의 "C++를 사용한 게임 개발" 워크로드를 설치한다.
2. `ECLIPSE_UE5.uproject`를 열고 모듈 빌드를 승인한다. 실패하면 최초 오류를 남긴다.
3. Play → 클릭으로 바닥 확인 → 워커가 3.05 m 앞에서 다가오는지 본다.
4. Tab 탑뷰를 켜고 회전, 옆걸음, 후퇴, T(추적 손실)를 확인한다.
5. Output Log에서 `LogEclipse`를 찾는다. `input=MOCK`과 `result=HIT` 또는 `OUT_OF_RANGE`가 나와야 한다.

## 2. MCP 연결

1. Plugins에서 Unreal MCP, All Toolsets, Geometry Script를 켜고 재시작한다.
2. 에디터 Cmd에서 `ModelContextProtocol.GenerateClientConfig ClaudeCode`를 실행한다.
3. `.uproject` 폴더에서 Claude Code를 새로 시작하고 `/mcp`로 연결을 확인한다.

`.mcp.json`은 PC마다 다르므로 저장소에 올리지 않는다.

## 3. 만들 에셋

| 에셋 | 내용 |
|---|---|
| `/Game/MCP_Lab/L_MCP_Lab` | 조명과 바닥이 있는 실습 맵 |
| `/Game/MCP_Lab/SM_EclipseShield` | +X 앞, +Z 위. 지름 80 cm, 두께 5 cm, 24각 몸체. 중앙 장식 반지름 9 cm, 리벳 8개. 피벗은 가운데 |
| `/Game/MCP_Lab/BP_EclipseShield` | Actor. `ShieldMesh`에 위 메시 지정, Mobility는 Movable |
| `/Game/Eclipse/BP_Walker` | 부모 `EclipseWalker`. 최종 메시와 `OnStateChanged` 연출 |
| `/Game/Eclipse/WBP_CombatTopView` | 부모 `EclipseHudWidget`. 꾸밀 필요가 있을 때만 |

### BP_EclipseShield 연결

| 출발 핀 | 도착 핀 |
|---|---|
| Event BeginPlay `then` | Print String `execute` |
| Print String `then` | Add Local Rotation `execute` |
| `ShieldMesh` 변수 | Add Local Rotation `Target` |

Print String의 In String은 `ECLIPSE_MCP_OK`, Delta Rotation의 Yaw는 30이다. Tick은 쓰지 않는다.
핀 이름은 설치된 버전에서 다시 확인한다. 이 회전과 로그는 실습용이며 본편에는 넣지 않는다.

### BP_Walker 사용

레벨에 `EclipseCombatDirector`를 놓고 `Walker Class`를 `BP_Walker`로 바꾼다. 탑뷰를 꾸몄다면 `Hud Class`도 바꾼다.
Blueprint에서는 위치를 옮기거나 체력을 바꾸지 않는다. 루트 모션도 끈다.

## 4. iPhone 빌드

Mac에서 UE 5.9가 요구하는 Xcode를 설치하고 서명 정보를 프로젝트 설정에 넣는다. 서명 파일은 저장소에 올리지 않는다.
링크 성공, 앱 실행, `input=AR` 로그, 바닥 인식, 걸을 때 거리 변화, 추적 손실 복구를 각각 기록한다.
