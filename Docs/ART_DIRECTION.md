# 실험실의 화면과 소리

5라운드 일반 로봇은 레이저 사격 후 냉각에 들어갈 때 바퀴를 지면에 고정하고 몸통이 한 번 뒤로 튕긴 뒤 머리와 양팔이 시차를 두고 처진다. 어깨의 주황 방전은 냉각 중 장갑 타격이 가능한 구간에 보이고, 마지막 0.5초에 자세를 회복한다. 첫 방에서 공급선을 끊어 과부하를 일으키면 마지막 절단점에서 본체 쪽으로 빛이 흐르며 즉시 반동을 시작한다. 방전은 피해 판정이 없는 차체 위의 짧은 전기 불꽃으로 표현한다.

냉정하게 실험을 반복하는 가상 시험 시설이다. 밝은 외장 패널, 어두운 설비 틈, 실험체 식별 번호와 관절형 충돌 시험 더미가 기계적인 질서를 만든다. 전투를 읽는 순서는 다가오는 탄과 공격 경계, 플레이어와 목표, 장식 순으로 둔다.

| 대상 | 유지할 단서 | 검토 장면 |
|---|---|---|
| 환경 | [바닥](../Content/ReflectionLab/Art/Materials/World/M_LabFloorPanels.uasset)과 [벽](../Content/ReflectionLab/Art/Materials/World/M_LabWallPanels.uasset)의 패널 구획, 절제된 금속 반사 | 실제 게임 카메라에서 밝은 반사광 위로 탄이 지나갈 때와 복도 진입 시 벽 겹침 |
| 파괴 가능한 가벽 | 윗면을 가로질러 옆면까지 이어지는 짙은 균열을 처음부터 표시한다. | 튜토리얼 폭발탄 방과 R01에서 피격 전에도 일반 벽과 구분되는지, 파괴 후 균열이 남지 않는지 |
| 일반 적 | [ImpactDummy](../Content/ReflectionLab/Art/Enemies/ImpactDummy)의 관절과 파편, 배리어 충전·파열 | 스폰 첫 프레임과 사망 직후 배경에 묻히는지, 동시 파괴 시 위험탄을 가리는지 |
| 일반 적 사격 예고 | [M_MuzzleCharge](../Content/ReflectionLab/Art/Materials/Enemies/M_MuzzleCharge.uasset)의 가는 빛줄기가 손 앞이나 총구로 모이고 발사 순간 사라진다. 쌍둥이는 탄의 주황·청록색을 따르고 랠리는 보라색을 쓴다. | 탑뷰에서 배리어와 바닥 반사 위로 모이는 방향이 읽히는지, 여러 적의 연사 중 날아오는 탄과 구별되는지 |
| 공격과 패리 | 유색 테두리와 발광 코어, 매끈한 고리, 콤보에 따라 강해지는 방망이와 궤적 | 퍼펙트 패리 분산 중 정면탄과 적 탄의 진행 방향이 구분되는지 |
| 전투 커서 | 기본 폭 24px, 흰색 모서리 네 개와 청록색 좌우 표시, 검은 외곽선, 고정 중앙점 | 정밀 조준 때 18px로 수축, 패리 적중 때 최대 30px로 확장, 퍼펙트 때 청록색 발광, 재사용 대기 중 좌우 표시 채도 감소. 메뉴는 기본 포인터 사용 |
| 반사와 랠리 | 반투명 반사벽의 점유색, 보랏빛 랠리, [랠리 집중 연출](../Source/ReflectionLab/Private/Enemies/Components/RLRallyFocusComponent.cpp) | 벽 소유자가 바뀌는 순간, 전이가 도달한 사수와 후계자, 결투 종료 뒤 색상 복구 |
| 보스와 음향 | 그로기 별, 배리어 해제와 회복 구분, 전자식 파열음과 무거운 기계음 | 별이 사라지는 시점이 근접 피해 종료와 맞는지, 충전과 발사 및 점유와 탈환을 소리로 구별하는지 |

R01~R03 보스의 그로기 진입음은 [SFX_ShieldRupture](../SourceArt/Audio/SFX_ShieldRupture.wav)를 쓴다. 첫 충격에 저역을 싣고 짧은 방전음이 잦아들게 한다. 유리 파편이 길게 울리는 소리를 피하고 후속 방망이 타격이 들리는지 확인한다. 일반 적 배리어 파열음은 별도다.

R03 랠리에서는 원형 스포트라이트를 쓰지 않는다. 두 참가자 주변과 밝은 공격색은 유지하고 배경은 저채도로 낮춘다. 세 번째 패리부터 외곽 집중선을, 다섯 번째부터 패리 지점에 약한 보라색 파동을 더한다. 승리 순간만 짧게 대비를 높인다. 일반 과부하병의 배리어는 보라색에서 자주색을 거쳐 적색으로 변한다. 주변 사수는 청록색 발광을 30%로 낮추고 실패 후 반격 예고 때만 적색으로 바꾼다. 승리하면 보라색 전이가 도달하는 순서대로 강화 색을 표시한다. 회피용 고리와 탄이 화면 외곽에서도 구분되는지 살핀다.

튜토리얼과 R01~R05의 일반탄은 패널에 작은 탄흔을 남긴다. 패리한 일반탄은 푸른 잔열로 구분한다. 폭발은 바닥과 인접한 벽에 가장자리가 불규칙한 그을음을 남긴다. 색은 일반탄 약 1.45초, 폭발 약 3.8초에 걸쳐 식고 이후에는 무광 탄화 흔적만 남는다. 피해 판정은 없다. 문과 가벽이 사라지거나 다음 전투실에 진입하면 해당 흔적을 정리한다.

`BP_RLGameMode → Impact Mark Material`에 연결한 `M_LabImpactMark`는 [생성 스크립트](../Scripts/Editor/SetupImpactMarks.py)로 만든다. 재생성은 렌더링을 켠 Python 명령렛에서 `-AllowCommandletRendering -RenderOffscreen -RebuildMarks`로 실행한다. 기존 그래프를 교체하므로 수동 편집을 먼저 확인한다. T00_Orientation과 R01~R05를 각각 열고 `RLEditor.ImpactMarks`로 충돌과 초기화를 검사한다. R01_Explosion은 문 이동과 풀 상한도 검사한다. `Saved/Screenshots/R01Marks.png`와 `R01Cooled.png`는 테스트용 충돌 직후와 잔열이 식은 시점의 화면이다.

측정 장면은 같은 해상도·카메라·조명·게임 단계로 맞춘다. 정지는 실루엣과 대비를, 영상은 떨림·지연·타격 리듬을 검토한다. 참고 자료와 채택 범위는 [기록 양식](References/README.md)에 남긴다.

## 특수 일반 적의 외장과 파편

흰색 충돌 시험 더미의 관절과 기존 보행·사격 동작을 유지한다. 기본 사수는 장비를 달지 않는다. 탑뷰에서 적의 역할은 큰 실루엣과 발광부로 구분한다.

| 구간 | 식별 형태와 움직임 |
| --- | --- |
| R01 | 폭발탄병의 주황색 압력구와 오른팔 포신, 직선 돌진병의 붉은 유선형 외피와 종아리 완충기 |
| R02 | 방패병의 세 구간 유리 방패, 저격병의 긴 조준경, 점유병의 반사벽 추적 접시, 반사 돌진병의 양팔 회전판 |
| R03 | 과부하병의 보라색 건틀릿 한 쌍, 전이 시점부터 차례로 솟아오르는 강화 사수의 축전지 세 개 |
| R04 | 포격병의 주황색 +와 삼연포, 추격병의 청록색 ×와 피스톤, 호위하는 동안만 나타나는 양팔 방향 표시 |
| R05 | 레이저 미니언의 세 다리와 붉은 렌즈. 기존 스켈레탈 메시는 숨기고 조준과 발사 소켓을 유지한다. 일반 로봇과 보스는 `M_R05PulseLaser`를 공유한다. 적색 예고선은 발사 직전에 밝아지고, 패리 시 청록색 광선과 접점의 불꽃이 반격 방향을 표시한다. 중심과 외곽의 폭은 월드 단위로 유지한다. |

레이저 선두는 둥근 고휘도 코어로 표시하고 꼬리 120cm는 세 가닥 잔광으로 가늘게 흩어진다. `SetLaserProfile`은 발광 여백을 양끝에 80cm씩 더한다. 판정과 측정에는 원래의 `RayStart`와 `BeamLength`를 사용한다. `RayDir.z`가 음수이면 입사광 끝이 접점에 이어지고, 양수이면 반사광 시작점에 발광 구체를 표시한다. 분리 후 95cm 동안 구체가 사라지면서 꼬리가 드러난다.

레이저 패리 시 접촉점에서 주황색 입사광의 꼬리가 줄어드는 만큼 청록색 반사광이 자라고, 꼬리가 통과하면 반사광 전체가 분리되어 전진한다. 일반 50ms, 퍼펙트 90ms의 히트스톱 동안 방망이 접점에 빛이 모이며, 방출 시 일반은 한 겹, 퍼펙트는 두 겹의 파동이 퍼진다. `BP_RLPlayerCharacter → Parry | Laser`에서 `M_PP_LaserReturn`과 효과음 2종을 연결한다. 섬광과 흔들림은 사용자 옵션을 따른다. [효과음 생성기](../Scripts/GenerateLaserReturnAudio.py)의 방출 시점은 히트스톱과 함께 조정한다. 방출 직후 일반은 0.55배속으로 150ms 유지 후 120ms, 퍼펙트는 0.25배속으로 250ms 유지 후 180ms에 걸쳐 원래 속도로 복귀한다. 실제 시간 기준이며 정밀 조준이 우선한다.

[BuildTrialKits.py](../Scripts/Editor/BuildTrialKits.py)를 에디터의 `-ExecutePythonScript`로 실행하면 [TrialKits](../Content/ReflectionLab/Art/Enemies/TrialKits)에서 누락된 메시를 만들고 BP_RLEnemyCharacter와 BP_RLRobotMinion의 TrialKit → Meshes에 연결한다. 기존 메시를 덮어쓰지 않는다. `-TrialMeshesOnly`는 BP 연결을 생략하며 `-VerifyTrialKits`는 저장된 연결·재질·단순 충돌을 검사한다. 장비의 위치, 반동과 전개 동작은 [RLEnemyKitComponent](../Source/ReflectionLab/Private/Enemies/Components/RLEnemyKitComponent.cpp)에서 조정한다.

처치 시 [RLDummyDebris](../Source/ReflectionLab/Private/Enemies/RLDummyDebris.cpp)가 마지막 자세와 장비를 복사한다. 더미의 15개 관절 파편은 2.5초, 외장은 3초 후부터 0.4초간 축소된다. 레이저 미니언은 기계 부품만 남긴다. 잔해는 정적 지형에만 물리 반응하며 동시 네 묶음을 넘기면 가장 오래된 묶음부터 재사용한다. 변경 후 `ReflectionLab.Campaign.TrialKits`와 실제 전투 카메라에서 장비 전환 및 사망 장면을 확인한다.

## 본체 피격

- 더미는 충격 방향으로 척추, 머리, 팔이 시차를 두고 꺾인 뒤 0.30초 안에 돌아온다. 발과 충돌체는 유지한다. 모듈형 보스는 전용 동작을 유지하고 Enemy Feedback의 Impact Surfaces에 지정한 본체 메시에만 섬광을 낸다.
- 본체는 M_EnemyImpact로 약 0.04초 동안 밝게 강조하고 맞은 쪽에 남은 주황빛을 0.12초까지 지운다. 배리어 차단과 파괴는 본체 섬광과 구분한다. 사망 시 같은 섬광을 더미 파츠로 넘긴다.
- 일반 더미와 로봇 미니언의 본체를 방망이로 직접 때리면 Enemy Feedback의 Bat Hit Sounds에서 짧고 단단한 타격음 3종 중 하나를 고른다. 외장 타격 직후 약 0.02초에 관절이 맞물리고 방망이의 짧은 울림이 남는다.
- 1라운드 폭발 보스의 Bat Hit Sounds에는 SFX_ReactorBat 3종을 연결한다. 저음은 짧게 끊고, 방망이가 외장에 닿는 소리 직후 금속판이 튀는 소리를 낸다. 원음 길이는 0.19초다.
- 2~5라운드 보스는 SFX_BossBat 3종을 쓴다. 타격 순간의 날카로운 소리에 짧은 저음과 금속이 맞물리는 소리를 겹친다. 연타가 구분되도록 원음은 0.235초 안에 끝난다.
- 투사체 피격과 Bat Hit Sounds가 비어 있는 경우에는 Body Hit Sounds의 기존 저역 충격과 관절음을 쓴다. 각 개체는 같은 목록에서 직전에 재생한 음원을 피한다. SC_DummyImpact로 동시 재생을 3개로 제한한다. 원음은 Scripts/GenerateBodyHits.py, 연결 확인은 Scripts/Editor/SetupEnemyImpact.py의 -VerifyBodyImpact 옵션을 쓴다.

### 처치와 동시 타격

- 일반 더미와 로봇 미니언의 체력을 소진시키는 본체 타격에만 Enemy Feedback의 Defeat Sound를 겹친다. SFX_DummyDefeat는 약 0.03초 뒤 외장이 풀리며 짧게 방전된다. SC_DummyDefeat는 45ms 내 중복과 3개를 넘는 동시 재생을 막는다. 보스는 전용 타격음을 유지한다.
- 방망이로 적을 때리면서 같은 휘두르기로 패리하면 손잡이 타격음을 생략한다. 해당 프레임의 패리 단계음은 기존 이득의 25%, 퍼펙트 패리와 강화 알림은 45%로 재생한다. 패리만 성공하면 정상 음량을 쓴다.
- 과부하병 랠리 승리 시 Shield의 Overload Defeat Sound가 배리어 파열음을 대체한다. SFX_OverloadDefeat의 에너지 수축과 폭발을 한 번 재생하고 기존 섬광과 파편은 유지한다. 플레이어의 과부하탄 홀드 실패는 기존 소리를 쓴다.
- 웨이브 종료, 랠리 전환, 쌍둥이 그로기 등 일괄 정리는 ARLProjectile::ReturnForCleanup을 사용한다. 파편과 페이드아웃은 유지하고 해당 탄의 반환음만 끈다. 일반 충돌의 ReturnToPool과 다음 활성화의 음원 설정은 유지한다.
- 원음은 Scripts/GenerateDefeatSounds.py로 만들고 Scripts/Editor/SetupEnemyImpact.py로 신규 음원과 BP를 연결한다. 별도 에디터에서 같은 스크립트에 -VerifyBodyImpact를 주면 저장된 연결을 검증한다.

## 폭발탄 연출

1라운드 보스 처치 시 [원자로 분해 연출](../Source/ReflectionLab/Private/Enemies/RLReactorBreakup.cpp)이 본체와 모듈의 마지막 자세를 복사한다. 바깥쪽 모듈부터 안쪽으로 폭발이 이어지고 0.34초에 코어가 터진다. 파편과 폭발은 충돌과 피해가 없으며, 연출이 끝나는 0.94초에 보상 선택 화면을 열 수 있다.

4라운드 점유병이 죽으면 탈환한 벽 하단에서 청록색 파동이 퍼진다. [M_ControlDischarge](../Content/ReflectionLab/Art/Materials/Projectiles/M_ControlDischarge.uasset)는 가는 흰색 선두와 잔류 전류를 0.44초에 걸쳐 지운다. BP_RLGameMode의 Control Discharge Material로 연결한다. 반사와 배리어 해제는 처치 즉시 처리한다.

일반 폭발탄과 지연 폭발탄은 [NS_LabExplosion](../Content/ReflectionLab/Art/VFX/Explosion/NS_LabExplosion.uasset)을 공유한다. 적탄은 주황색, 패리한 탄은 청록색이다. 짧은 섬광 뒤에 화염과 불티가 퍼지고, 약한 굴절이 먼저 사라진다. 약 0.56초 안에 연기가 걷힌 뒤에는 바닥과 벽에 그을음이 남는다. 고리 공격과 구분하기 위해 뚜렷한 원형 테두리는 그리지 않는다.

[PlayBurst](../Source/ReflectionLab/Private/Combat/RLExplosionVisual.cpp)는 풀에서 꺼낼 때마다 `User.BlastColor`, `User.BlastDiameter`, `User.SparkSpeed`를 설정한다. 크기와 불티 속도는 현재 폭발 반경과 `ExplosionVFXScale`을 따른다. 전용 효과는 별도의 방사형 파편 액터를 생략한다. [T_LabBlast 생성기](../SourceArt/VFX/Explosion/BakeLabBlast.cpp)는 열기·불투명도·재의 명암을 RGB에 담은 8×4 프레임을 굽는다. 재생성한 TGA는 선형 색상으로 임포트하고 밉맵을 끈다.

## 폭발탄과 코어 효과음

폭발탄은 첫 충격 뒤에 화염이 퍼지듯 낮은 굉음이 부풀었다가 잦아든다. 충격음 두 종류와 화염 폭음 두 종류를 교차 조합해 네 가지 단발음을 만들었다. 패리음과 처치음이 겹쳐도 폭발 시점을 알아듣도록 첫 충격의 중역을 강조하고 0.32초부터는 원래 잔향을 유지한다. 연속 폭발은 게임에서 개별 폭발 시점에 맞춰 재생한다.

[원본 WAV](../SourceArt/Audio/SFX)의 `SFX_PlasmaBurst_01`~`04`는 잔향을 포함해 각각 1.04초다. `BP_RLGameMode → Combat → Presentation → Explosion Audio`에서 Source에 지정한 `SFX_ExplosiveDetonation`에만 음원 네 개를 연결한다. 별도 음원을 지정한 투사체는 해당 음원을 유지한다.

[FRLExplosionAudio](../Source/ReflectionLab/Private/Combat/RLExplosionAudio.cpp)가 폭발탄·돌격병 사망·코어 보상에 같은 재생 기준을 적용한다. 직전 재생 음원은 후보에서 제외하고 피치 0.94~1.06, 음량 ±5%를 적용한다. 동시 재생은 두 개까지 허용하며 세 번째 소리가 시작되면 가장 오래된 소리를 20ms에 걸쳐 줄인다.

직전 재생 시작 후 80ms 미만은 소리만 생략한다. 80~200ms 미만은 기본 음량의 40%, 200~400ms 미만은 65%, 400ms부터는 100%로 재생한다. 생략된 요청은 시간을 갱신하지 않는다. 보스 배리어 파열 시 20%로 낮추는 처리와 코어 효과별 음량 배율은 그대로 적용한다.

## 배리어 타격

BP_RLPlayerCharacter의 ParryFeedbackComponent에서 Bat Hit → Barrier 항목으로 M_BarrierResonance와 성공·차단 음원을 연결한다. 일반 사수의 반격이 예약되면 접촉 방향에서 청백색 파동이 퍼지고 배리어 표면이 수축한 뒤 발사 직전 붉은 파동이 되돌아온다. 피격 스파크는 체력 타격에 남겨 둔다. 수축은 시각 메시만 바꾸며 패리 범위와 겹친 상태에서도 동심원이 보이는지 확인한다.

## R03 보스 벽 충돌

두 번째 벽 충돌 후 탈출하는 보스는 반격 직전에 랠리탄을 밝히고 높은 충전음을 낸다. 최종 랠리 7단계에서는 주변을 한층 어둡게 하고, 낮은 충전음과 붉은 배리어 점멸로 마지막 고리와 강타를 예고한다.

랠리에서 퍼펙트 반사탄을 맞고 반격을 준비하는 보스는 팔을 벌리고 다리를 굽히며 상체를 젖힌다. 후퇴가 벽에 막히면 남은 후퇴 거리 비율에 맞춰 벽면을 따라 보라색 파동과 스파크가 퍼지고 금속 충돌음과 짧은 카메라 진동이 발생한다. BP_RLOverloadRallyBoss의 WallImpactSound가 충돌음이다. 앞으로 튕기는 동작은 모델에만 적용하며 캡슐 위치, 과부하 수치와 반격 시간은 유지한다.

## 생체 신호 HUD

[플레이어 체력](../Source/ReflectionLab/Private/UI/RLPlayerHealthWidget.cpp)은 왼쪽 아래에 심전도, 두 자리 체력 수치, 절반 지점에 간격을 둔 계기판을 한 줄로 표시한다. 체력 1당 한 칸이며 최대 체력이 증가해도 패널과 숫자의 위치는 그대로 유지한다. 피격 시 잃은 칸은 붉게, 회복 시 채워진 칸은 민트색으로 잠깐 켜진다. 청록색 심전도는 평소 0.96초마다 뛰고, 체력 2 이하에서는 주황색 경고와 함께 주기가 0.46초로 짧아진다.

사망 직후 숫자가 00이 되고 심전도가 일직선으로 멈춘다. 0.42초에 계기판을 숨기고 [피험체 폐기 화면](../Source/ReflectionLab/Private/UI/RLSubjectLossOverlay.cpp)으로 이어진다. 재투입 시 이전 피격이나 회복 표시를 재생하지 않는다.

## 피험체 폐기

치명타 순간의 자세를 복사해 짧게 발광시키고, 주변의 밝기와 채도를 낮추면서 피격 방향으로 밀어낸다. 붉은 균열이 드러나면 방망이가 먼저 회전하며 떨어지고, 관절이 분리되면서 작은 발광 파편이 튄다. 화면 중앙의 결과 안내와 구분하도록 캐릭터 옆에 폐기 번호(X)와 재투입 번호(+)를 차례로 표시한다. BP_RLPlayerCharacter의 DisposalMaterial과 DisposalSound로 균열과 충격·전원 차단·금속 낙하음을 연결한다.

사망 0.42초부터 전투 화면을 어둡게 하고 중앙에 가로 띠를 펼친다. 사망한 피험체 번호와 붉은 ‘피험자 손실’(SUBJECT LOST) 문구 아래 마지막 심전도 파형이 지나간 뒤 직선이 남는다. 베라의 방송과 하단 자막은 유지한다. 2.6초부터 띠를 걷어내고 3초에 일반전 결과 메뉴 또는 보스전 재투입으로 이어진다.

`BP_RLPlayerCharacter.DisposalSound`에 연결한 [SFX_SubjectShutdown](../SourceArt/Audio/SFX/SFX_SubjectShutdown.wav)에 마지막 맥박음과 정지음을 함께 담는다. 사망 1.29초에 짧게 울리고, 1.965초부터 약 1초 동안 같은 높이의 소리를 유지하다가 재투입 직전에 잦아든다. 심전도 이동 시간을 바꿀 때는 이 파일의 신호음 위치도 맞춘다.

### R03 근접 연타

보스가 상체를 비틀어 한 팔을 들어 올리고 양팔로 번갈아 휘두른다. 예고 면은 전방 120도, 반경 480cm로 판정과 같은 방향을 쓴다. 첫 타 0.6초와 둘째 타 0.42초 동안 붉은 면을 채우며 각 타격 시점에 주먹과 자홍색 잔상이 정면을 지난다. 잔상은 타격 후 0.22초 안에 사라진다. BP_RLOverloadRallyBoss의 SweepMaterial과 SweepSound에서 M_R03Sweep 및 휘두르는 소리를 교체한다.

### R03 인력장

BP_RLOverloadRallyBoss의 Rally > Gravity에서 GravityMaterial(M_PP_GravityDistortion), GravityRadius(700cm), DistortionStrength(1), WaveSpeed(1.6), VortexStrength(0.1)를 설정한다. 카메라에 인력장 동안만 후처리를 붙이고 바닥의 월드 좌표로 수축과 회전을 계산한다. 캐릭터 주변과 인력장에서 발사한 네 탄의 위치, 높이 차가 큰 표면은 왜곡을 억제한다. 마지막 근거리 폭발은 반경 320cm 원으로 예고한다. 정상 종료와 조기 해제 시 0.17초간 복원하고 전투 종료 시 즉시 분리한다.

## R04 쌍둥이 보스

주황색 포격형은 넓은 어깨와 3연장 포, 청록색 돌진형은 긴 다리와 접히는 어깨 날개로 구분한다. 등판의 발광 기호는 카메라 방향에 맞춰 회전하므로 기체가 돌아도 포격형은 +, 돌진형은 ×로 보인다. 두 기체는 공통 조립 링에서 등을 맞대고 일어나 각자의 판정 위치로 분리된다.

포격 전에는 세 발광창이 순차 점등되고 발사 시 포신이 뒤로 밀린다. 돌진 준비 중에는 무릎과 어깨 날개를 접는다. 에너지 공급과 방망이 역류는 기존 연결선 화살표와 같은 시계를 사용한다. 두 배리어가 무너지면 상체를 낮추고 어깨를 열며, 사망 시에는 판정이 없는 부품만 중앙으로 모였다가 분해된다.

일반 추격병과 보스 X 모두 [돌진 컴포넌트](../Source/ReflectionLab/Private/Enemies/Components/RLBossChargeComponent.cpp)에서 같은 바닥 표시를 사용한다. 조준 중에는 청록색 화살표가 보이고 플레이어가 비켰을 때 +와 충돌하는 경로면 초록색으로 바뀐다. 방향이 고정되면 화살표가 빨갛게 변하며 보스는 몸을 더 낮춘다. 양쪽 경계선과 HUD 게이지가 0.9초 동안 차오르고 출발하거나 돌진이 취소되면 사라진다. 구르기 안내는 일반전에서는 좌측 상단 상태창에, 보스전에서는 보스 체력창에 표시한다.

- `BP_RLCrossReturnBoss`의 **TwinReactor → Meshes**에서 부품을 연결하고 **Preview Runner**로 미리 볼 역할을 바꾼다. 실제 역할은 `LinkTwin`에서 결정한다. 위치와 자세는 `RLTwinReactorComponent.cpp`에서 계산하며 공격 판정과 이동은 기존 보스가 맡는다.
- 두 역할 모두 **TwinReactor → Transform → Scale**에 균일 배율 1.5를 사용한다. **Enemy → Shield → Shield Visual Radius**는 148.5cm로 배리어와 투사체 충돌 구에 함께 적용된다. 이동·돌진용 캡슐 크기는 유지한다.
- [BuildR04Twins.py](../Scripts/Editor/BuildR04Twins.py)는 Geometry Script로 `Art/Enemies/Twin04`에 없는 부품만 만들고 해당 BP만 저장한다. `-VerifyTwinReactor`로 실행하면 저장 없이 연결을 확인한다. 기존 메시를 덮어쓰지 않으므로 모델을 수정할 때는 새 이름으로 검토한 뒤 해당 키를 교체한다.
- `ReflectionLab.Campaign.TwinCores`로 등장 높이, 돌진 준비, 그로기, 풀 재사용과 합동 사망을 확인한다. 연출은 PIE에서 실제 카메라와 근접 구도를 모두 확인한다.

## 복도 벽 하단 마감

튜토리얼의 `SM_LabSpine`과 캠페인의 `SM_LabShortX/Y`, `SM_LabMediumX/Y`, `SM_LabLongX/Y`는 양쪽 흰 패널을 하단 띠보다 안쪽에 둔다. 원본 메시에서 두께 축의 중심부터 패널 표면까지는 48.25cm, 띠까지는 50cm다. 같은 평면에 두면 이동 중 띠가 깜빡인다. 재제작 시 이 간격과 기존 충돌 박스를 유지하고 튜토리얼 첫 복도에서 이동하며 확인한다.

## 실험실 외부 설비

- 대상은 `T00_Orientation`, 캠페인 R01~R05와 `DA_LinearRun`이 참조하는 복도 4개다. 방 바깥에 직선 설비와 굽은 배관, 정비함을 연결한다. 양 끝에서는 엘보가 횡방향 설비로 돌아간다. 복도 아래와 보스 방의 오목한 부분은 한 층 낮은 철골과 배관으로 채운다.
- Warmup과 Pressure 사이 150cm 단차는 `SM_LabServiceStep150`이 벽 사이의 106cm 틈을 덮는다. 이미 닫힌 벽에는 `SM_LabServicePier`를 덧댄다. R02 보스 방 남쪽 출입구는 문틀 여유가 좁아 기둥을 생략한다. 장식에는 충돌을 사용하지 않는다.
- [배치 스크립트](../Scripts/Editor/ConnectLabServices.py)의 RUNS와 ENTRY_SHIFT는 현재 로컬 배치와 문 연결 기준이다. 맵 구조 변경 시 수치를 확인하고 에디터에서 해당 레벨을 열어 스크립트를 실행한 후 검토하고 저장한다. 이름으로 기존 액터를 찾아 갱신한다. 게임 실행 중 자동 생성하지 않는다. 최초 R01 하단 샘플은 [전용 스크립트](../Scripts/Editor/ConnectR01Services.py)로 관리한다.
- [원본과 생성기](../SourceArt/Environment/Service)는 별도 bpy 4.3 프로세스에서 프로젝트 루트를 기준으로 실행한다. 최초 샘플은 BuildServiceOffset.py, 나머지는 BuildServiceKit.py로 생성한다. 링크 이름의 두 숫자는 길이와 단차(cm)다. FBX 정점색을 유지하고 M_LabAssembly를 사용한다.

### R01~R03 일반전 실험실

| 라운드 | 방과 형태 | 시각적 구분 |
| --- | --- | --- |
| R01 폭발 | Ignition은 입구에서 넓어지고 Compression은 앞뒤에 대피 공간이 있다. Fracture는 가벽에서 좁아지고 후방 증원 구역으로 펼쳐진다. | 주황색 배기구와 폭발 반경을 연상시키는 끊긴 원, 압력 눈금 |
| R02 반사 | Facet과 Prism은 네 모서리를 45도로 깎는다. 반사면은 벽의 전투 구역 쪽에 둔다. | 유리와 평행한 청록색 레일과 각도 눈금 |
| R03 과부하 | Duel은 모서리를 둥글게 처리한 결투장이고 Relay는 좌우에 사격 공간이 한 쌍씩 있다. 중앙은 비워 둔다. | 보라색 표시등과 랠리 축을 따라 이어지는 바닥 눈금 |

[BuildTrialRooms.py](../SourceArt/Environment/TrialRooms/BuildTrialRooms.py)의 `LAYOUT`에 각 방의 중심과 X 위치별 Y 반폭(cm)이 있다. 프로젝트 루트에서 bpy 4.3으로 실행하면 방마다 `SM_LabDeck*`과 `SM_LabPlant*` FBX가 생성된다. R04와 같은 타일 및 스텐실 생성 함수를 사용한다. UE에서 정점색과 UV 두 채널을 유지하고 Nanite를 끈다. 바닥에는 M_R02Porcelain과 구간별 UCX 충돌체를 사용하고 외곽 설비에는 M_LabAssembly를 연결해 충돌을 끈다. 레벨의 `Trial_*` 벽 패널과 반사벽은 별도 액터다. 외곽선을 바꾸면 에디터에서 이 액터들과 출입구, 스폰 위치도 함께 확인한다.

### R04 일반전 실험실

첫 방은 두 개의 계측 원을 세로로 잇고, 둘째 방과 셋째 방은 하나의 원을 네 방향에서 둘러싼다. 셋째 방에서는 비대칭 조의 대각선 조명에서 동시 포격 조의 상하 조명으로 바뀐다. 전투 중인 조의 격납 장치와 원의 일부만 켠다. 주황색 +와 청록색 X는 대각선 외벽에서도 화면 기준으로 읽혀야 한다. 조명 전환 시점은 [게임플레이 규칙](GAMEPLAY_SYSTEMS.md)을 따른다.

청록탄을 +로 돌려보내면 포격병 중심에서 청록색 파편과 바닥 빛이 퍼진다. 경직된 지원 사수는 머리 위 고리와 어두워진 배리어로 표시한다. 두 배리어를 빠르게 파괴했을 때는 기존 양쪽 방전 연출만 재생한다.

[BuildTwinCores.py](../SourceArt/Environment/TwinCores/BuildTwinCores.py)는 위와 같은 bpy 환경에서 전용 바닥과 장치를 생성한다. 바닥 FBX는 정점색과 두 UV 채널, 구간별 UCX 충돌체를 유지해서 가져오고 M_R02Porcelain을 연결한다. 첫 방의 볼록 충돌체는 7개, 둘째 방은 9개다. 격납 장치와 표시부는 M_LabAssembly를 사용하고 충돌을 끈다. 외벽은 레벨의 개별 패널이 담당하며, 바닥 형상을 바꾸면 패널과 카메라 영역, 외부 설비 위치도 맞춘다.
