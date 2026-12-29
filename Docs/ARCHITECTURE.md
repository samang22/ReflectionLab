# 런타임 구조와 변경 지점

[프로젝트 설정](../ReflectionLab.uproject)은 UE 5.9와 ReflectionLab 런타임 모듈을 사용한다. 모듈의 [Public](../Source/ReflectionLab/Public)에는 선언, [Private](../Source/ReflectionLab/Private)에는 구현과 테스트가 있다.

## 진행과 데이터 흐름

[DA_LinearRun](../Content/ReflectionLab/Data/Difficulty/DA_LinearRun.uasset)의 `Rounds` 배열 순서가 표시 번호, 시작 번호, 체크포인트와 플레이테스트 기록의 기준이다. [본편 순서](GAME_DESIGN.md)는 R01 → R03 → R04 → R02 → R05다. 맵 이름과 VERA 대사 키는 기존 전투의 식별자로 유지한다. 특정 기믹의 HUD와 전투 이벤트는 `ChamberEncounter`로 판정한다.

- 순서를 조정할 때는 행 전체를 옮기고 각 행의 `ExitConnectorLevel`에는 다음 방으로 이어지는 복도를 연결한다. 마지막 행에는 복도가 없다.
- `AttackFrequencyRound`가 0이면 진행 번호에 따른 공격 빈도 증가율을 사용한다. 과부하·쌍둥이·반사벽은 각각 3·4·2단계로 고정해 순서 변경 전의 공격 간격을 유지한다. 일반전의 직접 지정된 웨이브는 그대로 사용한다.
- 바닥 숫자는 메시의 일부다. 방 순서가 바뀌면 해당 일반방과 보스방의 바닥 FBX, VERA가 실험 번호를 읽는 행, PlayLab의 레벨 목록도 확인한다.

메인 메뉴에서 시작하면 `Main`에 캠페인 방과 복도를 스트리밍한다. `Main`의 구형 단일 전장에만 쓰는 바닥·벽·장식·표식에는 `RL.LegacyArena` 태그를 붙인다. `URLLinearChamberComponent::LoadRooms`는 방 로드가 끝나면 영구 레벨에서 이 태그가 있는 액터만 숨기고 충돌을 끈다. 공용 조명, 스포너, 캠페인 문에는 이 태그를 붙이지 않는다. 방을 직접 연 PIE에는 구형 전장이 없으므로 문을 바꿀 때는 메인 메뉴 진입 경로도 확인한다.

| 변경하려는 사항 | 첫 진입점 | 추적 방향 |
|---|---|---|
| 캠페인과 재도전 | [ARLGameModeBase](../Source/ReflectionLab/Private/Framework/GameMode/RLGameModeBase.cpp) | [DA_LinearRun](../Content/ReflectionLab/Data/Difficulty/DA_LinearRun.uasset) → 라운드 정의 → StartRound → BeginWave → UpdateRound → FinishRound |
| 방 구성과 진입 | [URLLinearChamberComponent](../Source/ReflectionLab/Private/Framework/RLLinearChamberComponent.cpp) | 방 마커·문·스폰 위치 → 진입·점유 상태 → 다음 구간. PIE 시작 경로는 [RoomPreview](../Source/ReflectionLab/Private/Framework/GameMode/RLGameModeRoomPreview.cpp)도 확인 |
| 전투 배치 | [URLWaveComponent](../Source/ReflectionLab/Private/Framework/RLWaveComponent.cpp) | Deploy가 웨이브 설정과 배치 정보를 받아 적을 준비하고 연습 규칙을 연결한다. 카메라 경계는 [RLRoomCameraBounds](../Source/ReflectionLab/Public/Framework/RLRoomCameraBounds.h)에서 확인 |
| 조작과 전투 | [Player](../Source/ReflectionLab/Private/Player) | [DA_PlayerStats](../Content/ReflectionLab/Data/Player/DA_PlayerStats.uasset) → 캐릭터와 이동·패리·구르기 컴포넌트 → [투사체](../Source/ReflectionLab/Private/Combat/RLProjectile.cpp) → 접촉 처리 → 피격 주체 |
| 적 행동 | [RLEnemyCharacter](../Source/ReflectionLab/Private/Enemies/RLEnemyCharacter.cpp) | 생명주기 조율 → [컴포넌트](../Source/ReflectionLab/Private/Enemies/Components)에서 이동, 공격, 배리어, 피드백 담당 |
| 일반 적 이동 사격 | [RLEnemyAttackComponent](../Source/ReflectionLab/Private/Enemies/Components/RLEnemyAttackComponent.cpp)와 [RLEnemyAnimInstance](../Source/ReflectionLab/Private/Animation/RLEnemyAnimInstance.cpp) | 패턴이 `PrepareShot`으로 발사까지 남은 시간을 알린다. 더미는 `spine_01` 위에 사격 첫 프레임을 유지해 하체 보행을 보존하고 발사 이벤트에서 반동을 재생한다. 로봇 미니언은 사격 직전부터 총열을 돌리며 `URLBossAimComponent`가 총구 정렬을 확인한 뒤 발사한다. 중단 시 `StopFiring` 또는 `CancelShotPose`로 예고를 해제한다. |
| 총구 충전 | [RLEnemyFeedbackComponent](../Source/ReflectionLab/Private/Enemies/Components/RLEnemyFeedbackComponent.cpp) | `BP_RLEnemyCharacter`와 `BP_RLRobotMinion`의 `ShotChargeMaterial`을 [SetupShotCharge.py](../Scripts/Editor/SetupShotCharge.py)로 연결한다. `OnShotPoseChanged`에서 표시 시점을 예약하고 사격 준비 동안만 빌보드의 `Charge`를 갱신한다. 발사와 취소 시 숨기고 풀 재사용 시 같은 빌보드를 쓴다. `-VerifyShotCharge`는 저장된 연결을 검사하고 `-RebuildShotCharge`는 기존 그래프를 교체한다. |
| 기록과 표시 | [URLGameInstance](../Source/ReflectionLab/Private/Framework/RLGameInstance.cpp) | 사망 누계는 URLPlayerSaveGame, 언어는 SetGameLanguage 경로를 확인한다. [UI](../Source/ReflectionLab/Private/UI)는 진행 상태를 표시하며 번역은 FText 기반으로 유지한다. |

### 일반전의 방과 웨이브

`DA_LinearRun`의 `ChamberApproach`와 `AdditionalChamberApproaches`가 순서를 정한다. 연속한 `RoomTagPrefix`가 같으면 문·진입 트리거·카메라·재도전 위치를 공유한다. `SpawnTagPrefix`를 지정하면 그 웨이브의 스폰과 조명만 분리한다. 미지정 시 해당 방의 접두사를 따른다. 적 수는 레벨 마커에서 읽는다.

결과 화면의 `RestartRun`은 `GetRoomStartWave`로 같은 방의 첫 웨이브를 찾는다. `<RoomTagPrefix>PlayerSpawn`이 없으면 기존 라운드 시작 지점을 사용한다. 카운트다운 시 모든 출구·가벽·포대·저장통을 초기화한 뒤 해당 방의 카메라와 전투 경계를 적용한다. 보스 직행과 보스 재도전은 별도 경로다.

## 수정 원칙

- 규칙과 판정은 C++에서, 외형·사운드 참조는 기존 BP에서, 조정값은 소유하는 데이터에서 다룬다. C++ 기본값, BP 오버라이드, 데이터 적용, 런타임 덮어쓰기 순서를 해당 기능에서 직접 확인한다.
- Actor는 수명과 협업을 조율한다. 기존 컴포넌트의 책임이 맞으면 확장한다. 분리할 때 기본 서브오브젝트 이름, 직렬화된 속성, 델리게이트 해제, BP 자식의 참조를 확인한다.
- 풀 객체는 주소가 같아도 다른 개체일 수 있다. 지연 이벤트에서는 약한 참조, 활성 여부, 적의 GetPoolActivationSerial 또는 탄의 GetLaunchSerial을 함께 확인한다. 재획득 후 이전 타이머·충돌 예외·표시 상태가 남지 않는지 시험한다.
- 테스트는 [Private/Tests](../Source/ReflectionLab/Private/Tests)의 관련 시나리오에 회귀 조건을 추가한다. 에셋 저장 검증은 [AssetAutomation](AssetAutomation.md), 풀 측정은 [PoolDiagnostics](PoolDiagnostics.md)를 따른다. 기존 개별 문서의 라운드 번호가 다르면 현재 실행 정의와 방 참조를 대조한다.

## 개발 도구의 경계

[FRLLabTuning](../Source/ReflectionLab/Private/Framework/PlayerController/RLLabTuning.cpp)은 로컬 컨트롤러에 귀속된 배율과 프리셋을 관리한다. [SRLLabPanel](../Source/ReflectionLab/Private/Framework/PlayerController/RLLabPanel.cpp)은 조작과 표시를 맡는다. F2를 닫을 때는 UI만 제거하며 컨트롤러의 소유가 끝나면 세션을 해제한다. 정식 게임의 데이터와 저장 파일에는 쓰지 않는다.

패리와 방망이는 Configure에서 원본과 보상을 적용한 뒤 조정한다. 일반 사수의 발사 간격과 일반탄 속도, 구르기와 과부하 보스의 그로기 길이는 각 동작을 시작할 때 읽는다. 새 설정을 넣을 때는 100%에서 기존 결과가 유지되는지, 프리셋 버전과 범위, 풀 재사용과 Shipping 제외를 함께 확인한다. 실행 예시는 [개발 하네스](HARNESS.md)에 모았다.
