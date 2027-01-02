# Reflection Lab 개발과 검증

## 구축 판단과 우선순위

도입 시점에 UE 5.9 런타임 모듈 1개, 캠페인 방 단독 PIE, F1 개발 패널, 46개 자동화 테스트, 풀 진단과 에셋 변경 도구가 있었다. 반복 검증은 개별 명령과 로컬 스크립트에 분산되어 있었다. 다음 표는 측정된 절감 시간이 아니라 도입 순서와 비용 판단이다.

| 순서 | 기존 자산과 바꾼 범위 | 비용과 기대 효과 |
| --- | --- | --- |
| 1 | 기획·코드·아트의 탐색 경로를 바이블과 AGENTS에 연결 | 낮음. 이전 라운드 번호와 현재 맵을 혼동하는 비용 감소 |
| 2 | 반복 요청을 저장소 스킬로 분리 | 낮음. 작업별 맥락과 검증 범위를 짧게 유지 |
| 3 | UBT와 기존 테스트를 RunLab에서 실행 | 낮음. 실행 누락이나 일부 통과를 전체 성공으로 오인하는 문제 방지 |
| 4 | 로컬 컨트롤러에 튜닝 상태를 두고 동작 시작 시 배율 적용 | 중간. 수치마다 에셋을 다시 저장하고 빌드하는 과정 축소 |
| 5 | 기존 방과 PIE용 시작 설정에 PlayLab 연결 | 중간. 별도 테스트 맵과 본편이 달라지는 비용을 피하고 결과 재현 |
| 6 | 위 단계에서 출력한 캡처와 녹화를 로컬에서 비교 | 낮음. 별도 에디터 플러그인 없이 동일 조건의 후보를 빠르게 선택 |

현재 구조에서는 맵과 테스트 에셋을 복제하지 않는다. F5를 누르면 실제 전투 대상이 초기화되고 다시 생성된다. 정해진 조건의 단일 탄이 필요할 때는 시험탄만 별도로 만든다. 정식 수치 채택은 플레이어 관찰 후 결정한다.

## 무엇부터 실행할까

저장소 루트에서 PowerShell 7로 실행한다. 기본 설치 위치는 C:/Program Files/Epic Games/UE_5.9 이며 두 스크립트 모두 -EngineRoot로 바꿀 수 있다. 에디터가 모듈을 잠갔다면 편집 상태를 확인하고 저장되지 않은 작업을 보존한다. 실행 중인 에디터와 별도 프로세스는 메모리 상태를 공유하지 않는다.

```powershell
# 에디터 빌드 + 전체 ReflectionLab 자동화
pwsh -File Scripts/Tests/RunLab.ps1

# 현재 빌드로 전이 회귀만 재검사
pwsh -File Scripts/Tests/RunLab.ps1 -Mode Test -Filter ReflectionLab.Campaign.ChamberPractice

# 과부하 일반전 또는 보스전 한 장면 (진행 2, R03 맵)
pwsh -File Scripts/Tests/PlayLab.ps1 -Round 2 -Probe -Panel
pwsh -File Scripts/Tests/PlayLab.ps1 -Round 2 -Boss -Seconds 2 -UI
```

[RunLab](../Scripts/Tests/RunLab.ps1)의 -Mode Build는 ReflectionLabEditor Win64 Development만 빌드한다. Test는 소스 변경을 반영하지 않는다. All은 빌드 성공 후 테스트한다. 필터는 실제 테스트 이름 또는 공통 접두사를 사용한다. 프로젝트 전체가 아니면 보고에 필터를 명시한다.

- Saved/Logs/RunLab/실행ID 아래 Build.stdout.log, Automation.log에서 최초 컴파일 오류, 실패 테스트 경로, 완료 표식을 확인한다. 실패 수 외에 발견 수와 서로 다른 성공 경로의 수도 비교한다. 0건, 중단, 시간 초과는 실패로 처리한다. 무관한 엔진 경고와 테스트 결과는 구분한다.
- 빌드 경로나 UHT 이슈는 %LOCALAPPDATA%/UnrealBuildTool/Log.txt와 대상 구성을 확인한다. 동일한 실패 테스트부터 다시 실행하고 통합 시 전체를 확인한다. 실행시간 제한은 -TimeoutSeconds로 설정한다.
- Python 에셋 도구는 Python 3에서 `python -B -m unittest discover -s Scripts/Tests`로 검사한다. 모의 백엔드 테스트이므로 저장된 uasset 검증은 [별도 절차](AssetAutomation.md)를 따른다.

### 그래픽 설정 검증

- `ReflectionLab.UI.Graphics`는 5단계 프리셋과 후처리 배율을, `ReflectionLab.UI.InputBindings`는 설정 저장과 재로드를 검사한다.
- MainMenu에서 `-game -RenderOffscreen -RLCheckGraphics "-GameUserSettingsINI=<프로젝트 절대 경로>/Saved/Lab/GraphicsCheck/Graphics.ini" "-ExecCmds=Automation RunTests RLClient.Options;Quit" "-TestExit=Automation Test Queue Empty"`로 실행한다. 저장용 폴더는 먼저 만든다. 이 테스트는 해당 파일의 그래픽 값을 덮어쓴다. 일반 실행의 사용자 설정 보호를 위해 Saved/Lab 아래의 별도 파일만 허용한다.
- Main에서 같은 파일로 다시 실행할 때는 `-RLCheckGraphics`를 뺀다. 일시정지의 사용자 지정 값이 렌더링 76%, 그림자 중간, 반사 높음, 이펙트 낮음, 블룸과 모션 블러 0%, 흔들림 25%인지 확인한다. 메인 메뉴와 일시정지 캡처는 각각 `Saved/Screenshots/Title2Options.png`, `Saved/Screenshots/Pause2Options.png`다.
- 낮은 품질에서의 가독성은 별도로 전투 중 확인한다. 렌더링 70%, 이펙트 낮음, 블룸 0%에서 밝은 바닥 위 탄환, 패리 범위, 배리어와 공격 예고를 확인한다.

## 반복 테스트

[PlayLab](../Scripts/Tests/PlayLab.ps1)은 [전용 Python 진입점](../Scripts/Tests/play_lab.py)을 별도 에디터 프로세스에서 실행한다. 빌드된 모듈과 디스크에 저장된 방을 사용한다. 자동 저장을 끄고 해당 프로세스에서만 DA_LinearRun의 보스 시작과 무적 옵션을 바꾼다. 테스트 종료 시 그 프로세스를 닫는다. 같은 프로젝트의 다른 PIE가 아니라 이 프로세스의 로그를 확인한다.

| 옵션 | 의미 |
| --- | --- |
| -Round 1~5 | 진행 순서대로 폭발탄, 과부하, 쌍둥이, 반사벽, 로봇 중 해당 방의 첫 일반전. 생략하면 3 (쌍둥이) |
| -Boss | 같은 방의 보스전으로 진입. 실제 보스 참조와 웨이브를 점검 |
| -Seconds 2 | PlayingRound 진입 이후 게임 시간 2초를 기준으로 캡처. 1~60초 |
| -UI / -Panel | -UI는 HUD가 포함된 에디터 창, -Panel은 F2 패널까지 포함. 기본은 게임 화면만 캡처 |
| -Preset A 또는 B | F2로 미리 저장한 배율을 적용한다. 생략하면 원래 설정. 파일이 없거나 잘못되면 실패 |
| -Probe | 캡처 약 0.3초 전 일반탄 한 발 발사. 정면에 장애물이 있으면 실패할 수 있다 |
| -Swing | 캡처 약 0.14초 전 StartParry 호출. 실제 패리 활성 구간을 관측하지 못하면 실패. 물리 키 입력, 반사 성공까지 보장하지 않는다 |

Saved/Lab/Runs/실행ID 아래 **frame*.png**, **session.json**, **PIE.log**를 함께 본다. RLLAB OK status에 실제 배율이 기록된다. 웨이브 인덱스는 0부터 시작한다. 통과는 요청한 진입과 시점, 명령 실행, 캡처 생성 범위다. AI 난수, 프레임과 커서 방향이 달라질 수 있고 무적·무음이라 생존 난이도와 음향 평가는 직접 플레이해야 한다. 타임아웃이나 실패 시 PLAYLAB FAIL과 첫 오류를 확인한다.

| 대상 | 자동화 필터 또는 도구 | 사람이 확인할 것 |
| --- | --- | --- |
| 조작 및 회피 | ReflectionLab.Player. 와 -Swing | 키 입력과 모션 연결, 구르기 후 제어 복귀 |
| 전투, AI | ReflectionLab.Combat. 와 ReflectionLab.Campaign.ChamberPractice | 사격 간격, 랠리 상대와 주변 사수의 역할 |
| 보스 직전 일반전 | ReflectionLab.Combat.EnergyCanister, ReflectionLab.Campaign.MirrorControl, ReflectionLab.Campaign.PracticeFinales | 저장통의 재점화 방지, 탈환 순서, 방전 전파와 풀 재사용, 공급 및 동시 포격 중단 |
| 방 단위 재도전 | ReflectionLab.Run.TutorialReward | 실제 캠페인 데이터로 새 방의 배치, 후속 웨이브, 사망 후 방 입구 복귀, 보상과 회복 확인 |
| 보스 | ReflectionLab.Boss. 와 -Boss | 패턴의 예고, 공략 가능성, 그로기 후 복귀 |
| 탄·충돌·풀 | ReflectionLab.Diagnostics. 및 -Probe | F2 Arc, 피격과 반사 위치, 재사용 후 초기화 |
| 애니메이션·VFX | -Swing, -Seconds, 동일 구도 녹화 | 경계 시점, 가독성, 효과음 |
| UI | ReflectionLab.UI. 및 -UI | 한국어·영어, 해상도, 일시정지와 복귀 |

언어 전환 검사 `ReflectionLab.Localization.PauseMenu`는 ClientContext 전용이다. 위 에디터 테스트와 별도로 `UnrealEditor-Cmd.exe`에 프로젝트 경로와 `/Game/ReflectionLab/Maps/Main -game -RenderOffscreen -unattended "-ExecCmds=Automation RunTests ReflectionLab.Localization.PauseMenu;Quit"`를 전달한다. 실행 중 설정을 변경하므로 검증용 `-UserDir`을 분리한다.

### 본편 방송 확인

R01_Explosion, R02_Reflection, R03_OverloadRally 맵을 각각 독립 에디터에서 열고 `-unattended -AudioMixer -ExecCmds="Automation RunTests RLEditor.CampaignVera;Quit"`로 실행한다. Start From Boss를 끄고 오디오 장치를 활성화한다. 다른 맵은 건너뛰므로 로그에서 `VERA campaign:` 행 두 개도 확인한다. 도입 방송 종료 후 첫 웨이브를 디버그 클리어해 다음 방송과 자막 위젯을 검사한다. 보스 공략과 실제 음질은 별도 확인한다.

## 실시간 조정

플레이 중 게임 뷰포트에서 **F2**를 누른다. 패널을 닫아도 배율은 유지된다. 싱글플레이 PIE와 Development 게임에서 로컬 권한을 가진 첫 컨트롤러만 사용한다. Shipping에서 코드와 단축키를 제외한다. 게임 입력이 허용되는 동안만 표시하며 피격 회복 중에는 수치 적용을 막는다.

- 각 행의 − / +로 10%p씩 바꾸고 하단에서 허용 범위를 본다. 기준 100%는 현재 캐릭터·보상·전투 설정이다. Defaults로 전체 복원한다. 기존 방 입장 또는 보상 로직이 값을 다시 설정하면 프리셋을 다시 불러와 확인한다.
- 이동 속도, 가속도, 카메라 FOV, 패리 거리는 즉시 반영한다. FOV는 렌즈 시야각이므로 방의 카메라 경계와 별개다. 게임의 조준 방향은 그대로 유지한다.
- 받는 피해, 일반 근접 피해, 패리 및 구르기 쿨다운, 구르기 재생률, 일반 사수의 연사 묶음 간격·일반탄 속도, 과부하 보스 그로기 시간은 다음 해당 이벤트부터 적용한다. 전용 피해 경로, 이미 예약된 타이머, 특수탄, 그로기 피해 상한은 변경하지 않는다. 구르기는 루트 모션도 함께 관찰한다.
- Save A/B는 해당 슬롯을 Saved/Lab/A.txt 또는 B.txt에 덮어쓴다. Load A/B로 전환한다. 새 실행에서 자동 적용하지 않는다. 버전, 값 개수, 형식, 범위가 맞지 않으면 전체를 거부한다. 스키마 순서를 바꾸면 버전도 올린다.
- Heal은 생존 중 체력을 복구한다. Arc는 패리 부채꼴과 시험탄의 충돌 반경을 그린다. Fire at me는 정면 650 유닛에서 플레이어를 향해 실제 일반탄을 발사한다. Clear shot은 그 탄의 현재 대여분만 회수한다. 실전 판정과 진행에 영향을 주므로 기록용 플레이와 분리한다.
- 콘솔에서는 `rl.Lab status`, `rl.Lab panel`, `rl.Lab A`, `rl.Lab B`, `rl.Lab fire`, `rl.Lab clear`, `rl.Lab reset`을 사용할 수 있다.
- PIE 전용 **F1** 메뉴에서 P 무적, F5 현재 웨이브 재생성, F6 강제 완료, F7 지원하는 보스 그로기, F8 체력 회복을 쓴다. 방을 직접 열어 PIE로 시작하고 보스만 볼 때는 DA_LinearRun의 Start From Boss를 확인한다. 웨이브 없는 임의 적 추가로 클리어 카운트를 바꾸지 않는다.

## 비교와 의사결정

[CompareLab.html](../Scripts/Tests/CompareLab.html)을 브라우저로 열어 같은 조건에서 찍은 두 이미지 또는 영상 파일을 고른다. 나란히 보기와 단독 보기, 공통 재생 위치와 속도를 사용한다. 영상은 음소거로 시작하며 프레임 단위 동기화는 보장하지 않는다. 판정 직전과 직후를 비교하고 선택과 이유를 JSON으로 내려받는다. 로컬 미디어는 전송하지 않는다.

[레퍼런스 양식](References/README.md)에 가설, 고정 조건, 변경 변수, 플레이어의 실제 행동과 의견을 적는다. 예를 들어 R03에서는 랠리 중 탄을 놓친 횟수와 실패 원인이 보였는지를 비교한다. 후보를 선택한 뒤 소유 데이터에 따로 반영하고 기본 배율로 회귀 검사를 다시 한다. 개발 패널의 Save는 정식 밸런스를 바꾸지 않는다.

## 캠페인 플레이테스트 통계

CSV의 `round`는 플레이 당시의 진행 번호다. 순서 변경 전 기록과 비교할 때는 과부하 3→2, 쌍둥이 4→3, 반사벽 2→4로 대응시킨다.

별도 명령 없이 싱글플레이 PIE와 Development 게임에서 캠페인을 플레이한다. 튜토리얼과 Shipping은 제외한다. [기록기](../Source/ReflectionLab/Private/Framework/RLPlaytest.cpp)는 RunStats에 속하며 플레이어 세이브와 독립적이다. 외부 전송은 없다.

```powershell
pwsh -File Scripts/Tests/ShowPlaytest.ps1
pwsh -File Scripts/Tests/ShowPlaytest.ps1 -IncludeTuned
pwsh -File Scripts/Tests/ShowPlaytest.ps1 -IncludeDebug
```

[요약 스크립트](../Scripts/Tests/ShowPlaytest.ps1)는 조건에 맞는 기록이 있는 가장 최근 폴더를 읽는다. 엔진 자동화 테스트 월드의 기록은 Saved/Lab/AutomationStats로 분리한다. 이전 기록은 -Run "Saved/Lab/Playtests/폴더명"으로 지정한다. 기본은 일반 사망·클리어만 집계한다. -IncludeTuned는 배율 조정도 포함하며 -IncludeDebug는 중단·강제 종료·개발 개입까지 모두 표시한다. PlayLab은 무적으로 시작하므로 -IncludeDebug로 확인한다.

- Saved/Lab/Playtests 아래 실행별 attempts.csv는 출전 한 번당 한 행이다. id로 events.csv와 연결한다. round와 wave는 1부터 시작한다. kind가 boss이면 보스전이다. attempt는 해당 라운드의 같은 웨이브에 들어온 순번이며 개발 재시작도 순번을 사용한다. Reentries는 포함된 행 중 2회차 이후 진입 수다.
- 배치 성공부터 클리어 조건 충족, 사망 또는 중단까지 측정한다. seconds는 슬로우에 영향받지 않는 초 단위 시간이다. 일시정지, 복도, 보상 선택, 사망 후 대기는 제외한다. 합계는 전투 시간이며 캠페인 총 소요 시간과 다르다. 전투 중 메모리에 모으고 종료 시 기록하므로 비정상 종료 시 진행 중인 시도는 유실될 수 있다.
- 결과는 clear, death, interrupted, debug_restart, forced_clear다. last_hit은 마지막 유효 피격 종류이며 사망한 행에서만 사인으로 읽는다. 무적, 강제 그로기, 시험탄, 개발 회복은 assisted로 표시한다. tuned는 기본 배율에서 벗어난 기록이다. tune_N의 N은 F2 항목의 0부터 시작하는 순번이고 값은 퍼센트다.
- 비율은 0~1이며 분모가 없으면 빈칸이다. parry_rate는 시작된 스윙에서 근접만 명중한 스윙을 빼고 계산한다. 헛스윙 의도는 구분할 수 없다. 동시에 여러 탄을 쳐도 성공 1회다. 퍼펙트 패리 비율은 성공 중, 퍼펙트 구르기 비율은 전체 구르기 중 비율이다.
- R01 part_rate는 반사한 폭발탄 대비 파츠 체력을 줄인 횟수다. part_broken은 방 진입 이후 파괴 시점이다. ring_hit_rate는 활성 고리, hazard_hit_rate는 레이저와 구역 공격 발동 대비 피해 발생 비율이다. 동시 발사된 레이저 구역은 한 묶음이다.
- R02 bank_rate는 첫 도탄을 기록한 반사탄 중 적 접촉을 기록한 비율이다. 배리어 접촉을 포함하며 HP 피해율로 해석하지 않는다. mirror_reclaimed와 점유 예고 차단은 구분한다. 방패 반환, 일반 도탄, 정밀 이중 도탄에 따른 그로기는 events에서 구분한다.
- R03 rally_rate는 승패가 확정된 랠리 중 승리 비율이다. rally_fail 값은 첫 탄 실패 시 0, 이후 일반전은 반격 단계, 보스는 과부하 카운트다. 보스가 수신 지점을 고정하면 rally_course, 구르기 연계면 rally_course_roll, 두 경로가 불가능하면 rally_course_blocked에 그때의 과부하 칸 수가 남는다. transfer는 전이 파동, successor는 후계자 생성이다. 전이 후 시간은 첫 파동부터 시도 종료까지다.
- R01~03 그로기별 피해 합계와 평균을 기록한다. R04~05는 공통 전투 지표 위주다. 피격 원인은 피해 발생 액터 기준이며 같은 종류의 일반탄을 쏘는 여러 패턴은 구분하지 않는다.
- R04 일반전 `events.csv`에서 `twin_cyan_return`은 포격병에게 돌려보낸 청록탄, `twin_orange_return`은 추격병에게 돌려보낸 주황탄의 적중 건수다. 연결이 끊기거나 두 적이 그로기에 빠진 뒤의 적중은 제외한다. `twin_overload` 한 행은 포격병 단독 폭발 한 번이며 값은 범위 안에서 경직된 지원 사수 수다. 빠른 양쪽 방전은 별도 보상이므로 이 값에 포함하지 않는다.
- 3라운드(R04) 보스전의 `twin_first_runner`와 `twin_first_gun`은 한쪽 배리어의 첫 파괴를 기록한다. 5초 복구 후 재시도도 포함된다. `twin_guard_block`은 잠금으로 막은 타격, `twin_guard_counter`는 방망이로 유도한 반격 발사, 보스전의 `twin_flank`는 X의 측면 이동 시작이다.
- `twin_reverse`는 방망이 역류 성공, `twin_reverse_ready`는 교차 적중으로 역류 재충전, `twin_stagger`는 동시 그로기다. `twin_cover`는 X 구출 개시, `twin_cover_burst`는 엄호 일제 사격 한 번, `twin_rescue_ring`은 고리 방출이다. `twin_rescue_dash`, `twin_rescue_round`, `twin_rescue_crash`는 각각 + 구출 돌진 준비, 주황탄 한 발, 파트너와의 충돌이다.
- `twin_crossfire`는 최종 교차 사격 준비, `twin_volley_forward`와 `twin_volley_reverse`는 각각 + X, X + 도착 순서의 사격 개시다. `twin_crossfire_return`은 교차 적중 한 발, `twin_crossfire_four`는 네 발 모두 성공, `twin_crossfire_followup`은 실패로 발사된 보복탄 한 발이다.
- 2·3웨이브에서 `twin_barrage` 값은 청록탄 발사부터 집중 사격까지 잡은 대기 시간(초)이다. `twin_flank`는 측면 이동 시작, `twin_wing_fire` 값은 퇴로 사격 때 실제 발사한 호위 사수 수다. 사격이 취소되거나 합류한 사수가 없으면 퇴로 사격 이벤트가 없다.
