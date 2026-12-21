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

자동화 필터 예시는 `ReflectionLab.Campaign.ChamberPractice`, `ReflectionLab.Campaign.ExplosiveBossParts`, `ReflectionLab.Combat.RobotPracticeLaser`다. 각 테스트가 구성한 조건만 보장하므로 맵 배치, 타격감과 실제 가시성은 별도 PIE 기록을 남긴다.

## 사망과 재투입

URLSubjectDisposalComponent는 기존 사망 기록 갱신 전의 번호로 연출을 시작하고 ReviveAtCheckpoint에서 새 번호와 원래 외형을 복원한다. 월드 시간과 재도전 규칙은 유지한다. 보스 재시도 대기 0.5초가 지나도 남은 파편은 사망 위치에서 사라진다.

현재 플레이어에 최근 사망 지점 최대 4개를 충돌 없는 바닥 표식으로 보관한다. 같은 라운드·웨이브에서 125cm 미만으로 가까운 표식은 최신 번호로 대체하고 해당 전투를 클리어하면 지운다. 위치는 세이브에 기록하지 않는다.
