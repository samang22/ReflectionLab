# 런타임 구조와 변경 지점

[프로젝트 설정](../ReflectionLab.uproject)은 UE 5.9와 ReflectionLab 런타임 모듈을 사용한다. 모듈의 [Public](../Source/ReflectionLab/Public)에는 선언, [Private](../Source/ReflectionLab/Private)에는 구현과 테스트가 있다.

## 진행과 데이터 흐름

메인 메뉴에서 시작하면 `Main`에 캠페인 방과 복도를 스트리밍한다. `Main`의 구형 단일 전장에만 쓰는 바닥·벽·장식·표식에는 `RL.LegacyArena` 태그를 붙인다. `URLLinearChamberComponent::LoadRooms`는 방 로드가 끝나면 영구 레벨에서 이 태그가 있는 액터만 숨기고 충돌을 끈다. 공용 조명, 스포너, 캠페인 문에는 이 태그를 붙이지 않는다. 방을 직접 연 PIE에는 구형 전장이 없으므로 문을 바꿀 때는 메인 메뉴 진입 경로도 확인한다.

| 변경하려는 사항 | 첫 진입점 | 추적 방향 |
|---|---|---|
| 캠페인과 재도전 | [ARLGameModeBase](../Source/ReflectionLab/Private/Framework/GameMode/RLGameModeBase.cpp) | [DA_LinearRun](../Content/ReflectionLab/Data/Difficulty/DA_LinearRun.uasset) → 라운드 정의 → StartRound → BeginWave → UpdateRound → FinishRound |
| 방 구성과 진입 | [URLLinearChamberComponent](../Source/ReflectionLab/Private/Framework/RLLinearChamberComponent.cpp) | 방 마커·문·스폰 위치 → 진입·점유 상태 → 다음 구간. PIE 시작 경로는 [RoomPreview](../Source/ReflectionLab/Private/Framework/GameMode/RLGameModeRoomPreview.cpp)도 확인 |
| 전투 배치 | [URLWaveComponent](../Source/ReflectionLab/Private/Framework/RLWaveComponent.cpp) | Deploy가 웨이브 설정과 배치 정보를 받아 적을 준비하고 연습 규칙을 연결한다. 카메라 경계는 [RLRoomCameraBounds](../Source/ReflectionLab/Public/Framework/RLRoomCameraBounds.h)에서 확인 |
| 조작과 전투 | [Player](../Source/ReflectionLab/Private/Player) | [DA_PlayerStats](../Content/ReflectionLab/Data/Player/DA_PlayerStats.uasset) → 캐릭터와 이동·패리·구르기 컴포넌트 → [투사체](../Source/ReflectionLab/Private/Combat/RLProjectile.cpp) → 접촉 처리 → 피격 주체 |
| 적 행동 | [RLEnemyCharacter](../Source/ReflectionLab/Private/Enemies/RLEnemyCharacter.cpp) | 생명주기 조율 → [컴포넌트](../Source/ReflectionLab/Private/Enemies/Components)에서 이동, 공격, 배리어, 피드백 담당 |
| 일반 적 이동 사격 | [RLEnemyAnimInstance](../Source/ReflectionLab/Private/Animation/RLEnemyAnimInstance.cpp) | 발사 이벤트로 사격을 재생한다. 이동 중에는 골반과 다리에 보행을 유지하고 `spine_01`부터 사격을 혼합한다. 멈추면 전신 사격 자세로 돌아간다. |
| 기록과 표시 | [URLGameInstance](../Source/ReflectionLab/Private/Framework/RLGameInstance.cpp) | 사망 누계는 URLPlayerSaveGame, 언어는 SetGameLanguage 경로를 확인한다. [UI](../Source/ReflectionLab/Private/UI)는 진행 상태를 표시하며 번역은 FText 기반으로 유지한다. |

## 수정 원칙

- 규칙과 판정은 C++에서, 외형·사운드 참조는 기존 BP에서, 조정값은 소유하는 데이터에서 다룬다. C++ 기본값, BP 오버라이드, 데이터 적용, 런타임 덮어쓰기 순서를 해당 기능에서 직접 확인한다.
- Actor는 수명과 협업을 조율한다. 기존 컴포넌트의 책임이 맞으면 확장한다. 분리할 때 기본 서브오브젝트 이름, 직렬화된 속성, 델리게이트 해제, BP 자식의 참조를 확인한다.
- 풀 객체는 주소가 같아도 다른 개체일 수 있다. 지연 이벤트에서는 약한 참조, 활성 여부, 적의 GetPoolActivationSerial 또는 탄의 GetLaunchSerial을 함께 확인한다. 재획득 후 이전 타이머·충돌 예외·표시 상태가 남지 않는지 시험한다.
- 테스트는 [Private/Tests](../Source/ReflectionLab/Private/Tests)의 관련 시나리오에 회귀 조건을 추가한다. 에셋 저장 검증은 [AssetAutomation](AssetAutomation.md), 풀 측정은 [PoolDiagnostics](PoolDiagnostics.md)를 따른다. 기존 개별 문서의 라운드 번호가 다르면 현재 실행 정의와 방 참조를 대조한다.

## 개발 도구의 경계

[FRLLabTuning](../Source/ReflectionLab/Private/Framework/PlayerController/RLLabTuning.cpp)은 로컬 컨트롤러에 귀속된 배율과 프리셋을 관리한다. [SRLLabPanel](../Source/ReflectionLab/Private/Framework/PlayerController/RLLabPanel.cpp)은 조작과 표시를 맡는다. F2를 닫을 때는 UI만 제거하며 컨트롤러의 소유가 끝나면 세션을 해제한다. 정식 게임의 데이터와 저장 파일에는 쓰지 않는다.

패리와 방망이는 Configure에서 원본과 보상을 적용한 뒤 조정한다. 일반 사수의 발사 간격과 일반탄 속도, 구르기와 과부하 보스의 그로기 길이는 각 동작을 시작할 때 읽는다. 새 설정을 넣을 때는 100%에서 기존 결과가 유지되는지, 프리셋 버전과 범위, 풀 재사용과 Shipping 제외를 함께 확인한다. 실행 예시는 [개발 하네스](HARNESS.md)에 모았다.
