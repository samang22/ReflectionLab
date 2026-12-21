# 전투 규칙 추적표

## 공통 판정

- 일반 전투에서 방망이로 배리어를 치면 가장 가까운 일반 사수 한 명이 기존 사격을 중단하고 0.32초 예고 후 일반탄 한 발로 반격한다. 직접 피해나 패리 콤보는 없고 빠른 후속 입력을 쓸 수 있다. 같은 사수는 유도부터 2초간 재유도가 제한된다. 같은 타격으로 탄을 패리하거나 체력 피해를 주면 반격을 추가하지 않는다. R01은 첫 사격 지연이 설정된 일반 사수도 유도할 수 있다. 돌진병·폭발병 등 특수 역할과 보스의 전용 공략은 유지한다.
- 유도 성공은 0.04초 히트스톱과 공명음으로 알린다. 반격이 불가능한 일반전 배리어 접촉은 한 스윙에 한 번만 약한 파동과 차단음을 낸다. 이때 공격 판정은 계속 유지하고 연격을 부여하지 않는다. 반격 대기 중인 적과 지원 보호 상태는 중복 반응하지 않는다.
- [패리](../Source/ReflectionLab/Private/Player/Components/RLParryComponent.cpp)는 판정에 들어온 탄을 반사한다. 퍼펙트 패리 분산과 랠리 단발 예외를 함께 확인한다. 일반 적은 배리어를 먼저 깨야 방망이 피해를 받는다.
- [정밀 조준](../Source/ReflectionLab/Private/Player/Components/RLParryAim.cpp)은 잡은 탄과 발사 일련번호를 보관한다. 과부하탄은 접촉한 순간부터 실제 시간으로 측정하며 한도를 넘기면 반동과 탄 소멸로 이어진다. 일반 조준 시간과 구분한다.
- [투사체 접촉](../Source/ReflectionLab/Private/Combat/RLProjectileContactComponent.cpp)은 대상별 예외와 피해를 처리한다. 현재 소유자와 최초 발사자는 서로 다를 수 있다. 풀 복귀·재사용, 패리 및 재반사 모두 시험한다.
- [진행](../Source/ReflectionLab/Private/Framework/GameMode/RLGameModeBase.cpp)에서 BeginWave는 체력을 복원하고 보스 진입 정보를 기록한다. FinishRound는 최종 완료, 보상 여부와 다음 방 진행을 결정한다. 보상은 조건을 만족하는 서로 다른 유형 세 개를 구성할 수 있을 때 선택하고 URLRunRewardComponent로 적용한다.

## 방별 확인 포인트

[방 에셋](../Content/ReflectionLab/Maps/Campaign/Rooms)은 파일명만으로 활성 여부를 판단하지 않는다. 아래는 현재 개발 중인 다섯 전투의 탐색 기준이다. 세부 수치와 패턴 순서는 실행 데이터 및 코드에서 확인한다.

| 방 | 익힐 행동 | 구현과 회귀 시나리오 |
|---|---|---|
| R01_Explosion | 폭발탄으로 부위 파괴 후 그로기 때 근접 공격 | [SetupExplosiveBoss](../Source/ReflectionLab/Private/Framework/RLLinearChamberExplosiveBoss.cpp)에서 파츠와 레이저 레인을 연결한다. 피해 기회를 놓친 경우에도 파츠 복구 후 재공략 가능한지 확인 |
| R02_Reflection | 방패 방향을 유도하고 벽에 튕겨 우회 | [방패 보스](../Source/ReflectionLab/Private/Enemies/RLDirectionalShieldBoss.cpp)와 [방 제어](../Source/ReflectionLab/Private/Framework/RLLinearChamberComponent.cpp)의 ReleaseOccupiedMirror를 함께 추적한다. 일반 탈환 누적, 정밀 도탄 예외, 그로기 종료 뒤 배리어 복귀를 구분 |
| R03_OverloadRally | 빨라지는 공을 짧게 패리해 랠리 유지 | [일반전](../Source/ReflectionLab/Private/Enemies/Components/RLChamberPracticeComponent.cpp)의 StartRallyGroup과 OnDefeated, [보스](../Source/ReflectionLab/Private/Enemies/RLOverloadRallyBoss.cpp)를 구분한다. 후계자가 생긴 뒤 사수가 경로를 가려도 랠리가 지속되어야 한다. 보스는 별도로 검사 |
| R04_TwinCores | 한쪽의 탄을 다른 쪽으로 반사 | [쌍둥이](../Source/ReflectionLab/Private/Enemies/RLCrossReturnBoss.cpp)의 TryHandleReflectedProjectile에서 상대가 발사한 유효탄만 피해를 준다. 자기 탄, 폭발 예외, 주 개체의 체력 처리와 동시 퇴장 확인 |
| R05_RobotBoss | 조준과 공격 예고에 맞춰 이동·반격 | [로봇 보스](../Source/ReflectionLab/Public/Enemies/RLRobotBossCharacter.h)의 조준, 레이저, 돌진, 소환 컴포넌트를 각각 추적한다. 사망 시 소환물 정리와 최종 완료 화면까지 확인 |

R03 일반전은 첫 방 6회, 둘째 방 7회, 후계자 8회 반사탄을 적중시키면 0.15초 히트스톱 후 과부하병이 폭사한다. 폭사는 플레이어에게 피해를 주지 않으며, 사망 시 살아 있는 사수에게 전이된다. 2웨이브는 한 번만 계승한다.

일반 과부하병과 2웨이브 후계자, 3웨이브 최종 후계자는 두 번째 적중 후 분홍색 고리를 발사한다. R03 보스도 랠리 2단계와 최종 랠리 5단계에서 같은 고리를 쓴다. 고리에 처음 닿는 순간 구르기 중이어야 랠리가 이어진다. 피격되거나 반격 대기 시간이 끝날 때까지 구르기로 통과하지 않으면 랠리 실패로 처리한다. 보스의 일반 공격과 일반 사수의 고리에는 이 조건이 없다.

R03 일반 전투방은 각각 2,600 × 2,000cm(벽 중심선 기준)다. 첫 방은 과부하병 1명을 중앙선에, 사수 8명을 양옆에 배치한다. 둘째 방은 과부하병을 중앙선에서 Y 방향으로 190cm 옮기고 사수 10명을 양측에 배치한다. 카메라 바운드는 각 방 중심을 따라가며 기존 크기를 유지한다. 일반 전투 카메라는 플레이어와 추적 중인 적 전체를 담고, R03 랠리 집중 중에는 플레이어와 랠리 상대만 담도록 계산한다. 화면비와 원근을 반영해 대상 중심이 화면 가장자리에서 7% 안쪽에 들어오도록 구도를 잡는다. 중심 이동은 방의 카메라 바운드로 제한하며 실제 중심에서 필요한 거리를 다시 구한다. 거리 보간 속도는 줌아웃 10, 줌인 3이고 줌인 전 0.8초 대기한다. 모든 일반방의 줌아웃 상한은 6,240cm다. 보간 중인 중심에서 대상의 여백이 3% 미만이 될 때는 필요한 최소 거리를 확보하고 5% 이내의 줌아웃 요청도 반영한다. 보스전 카메라는 별도로 동작한다.

R03 3웨이브(RallySuccession)는 2웨이브 클리어 1.5초 후 같은 RallyPressure 방의 스폰 포인트를 다시 사용한다. DA_LinearRun에서 연속한 두 구간의 RoomTagPrefix가 같으면 문을 닫은 채 다음 웨이브를 시작한다. 최초 과부하병은 기본 강타(6회), 1차 후계자는 횡이동과 페인트(7회), 2차 후계자는 충격파와 15% 빠른 반격(8회)을 사용한다. 살아 있는 사수에게만 최대 두 번 계승한다. 잔여 사수까지 처치하면 보스방 문이 열린다. 보스는 기존 그로기와 방망이 마무리를 유지한다.

R03 전이 강화 사수가 반사탄을 받아 반격을 준비할 때 피격 방향으로 배리어 공명 파동과 낮은 효과음을 재생한다. 배리어 파괴 연출은 기존대로 유지한다.

R03 일반전에서는 과부하병이나 후계자가 발사한 랠리탄을 패리해 발사자에게 명중시키면 집중 연출, 주변 사수 경직과 적탄 정리가 시작된다. 첫 반사탄이 빗나가면 집중 연출과 실패 일제사격 없이 다시 발사한다. 집중 중에는 플레이어가 패리한 랠리탄이 현재 플레이어 기준으로 상대보다 멀어지는 즉시 실패 처리하고 집중 해제를 시작한다. 거리는 수평면에서 비교하며 같은 거리에서는 유지한다.

자동화 필터 예시는 `ReflectionLab.Campaign.ChamberPractice`, `ReflectionLab.Campaign.ExplosiveBossParts`, `ReflectionLab.Combat.RobotPracticeLaser`다. 각 테스트가 구성한 조건만 보장하므로 맵 배치, 타격감과 실제 가시성은 별도 PIE 기록을 남긴다.

## 사망과 재투입

URLSubjectDisposalComponent는 기존 사망 기록 갱신 전의 번호로 연출을 시작하고 ReviveAtCheckpoint에서 새 번호와 원래 외형을 복원한다. 월드 시간과 재도전 규칙은 유지한다. 보스 재시도 대기 0.5초가 지나도 남은 파편은 사망 위치에서 사라진다.

현재 플레이어에 최근 사망 지점 최대 4개를 충돌 없는 바닥 표식으로 보관한다. 같은 라운드·웨이브에서 125cm 미만으로 가까운 표식은 최신 번호로 대체하고 해당 전투를 클리어하면 지운다. 위치는 세이브에 기록하지 않는다.
