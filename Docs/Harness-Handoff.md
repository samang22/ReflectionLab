# ReflectionLab 개발 하네스 이식 가이드

다른 UE 프로젝트에서 **원하는 장면을 바로 실행하고, 한 가지 설정을 바꾸고, 같은 조건에서 결과를 비교**하는 것이 목표다. 첫 적용은 대표 장면 하나로 시작한다. 보스전, 특정 영업일, 퍼즐 한 판처럼 시작과 결과를 관찰할 수 있는 단위가 적합하다.

## 전달 방법

- 같은 PC에서는 원본 절대 경로 `C:/Report/Projects/ReflectionLab`를 읽기 전용으로 참조한다. 아래 경로는 이 루트 기준이다. [사용법](HARNESS.md)과 [다른 프로젝트에 전달할 지시문](Harness-ImplementationPrompt.txt)을 함께 본다.
- 다른 PC에서는 ZIP을 **대상 프로젝트 바깥**에 풀고 Harness-ImplementationPrompt.txt를 새 프로젝트의 Codex에 전달한다. ZIP의 Reference 폴더가 원본 루트에 대응한다. INDEX.tsv에는 원본 절대 경로, 이식 자료 경로, SHA-256이 있다. Hooks.md에는 실제 C++ 호출 위치가 있다.
- 원본은 UE 5.9, Windows, PowerShell 7, C++ 싱글플레이 기준이다. 기준 커밋 bba427f 이후 작업 트리의 플레이테스트 통계도 포함한다. 해당 커밋만 체크아웃하면 통계 코드가 빠진다.
- ZIP은 구현 예제 모음이다. 게임 전체 소스, 에셋, 엔진, 개인 설정, 실측 플레이 기록은 제외했다. 대상 루트에 일괄 복사하지 않는다. 기존 CI·치트 메뉴·기록기가 있으면 빠진 기능만 보완한다.

## 적용 순서

| 순서 | 기능 | 재사용할 부분 | 대상별 변경 | 비용 |
|---|---|---|---|---|
| 1 | 바이블·AGENTS·Skills | 문서 역할과 검증 절차 | 규칙, 경로, 기존 지침 병합 | 낮음 |
| 2 | RunLab | 실행·실패 판정·로그 | 타깃, 필터, 플랫폼 | 낮음~중간 |
| 3 | PlayLab | 실행 격리·준비 대기·캡처 | 맵과 시작·성공 조건 | 중간 |
| 4 | F1·F2 | 디버그 명령, 배율, 프리셋, Slate UI 분리 | 입력과 실제 상태 변경 경로 | 중간~높음 |
| 5 | 플레이 통계 | 시도와 사건을 분리한 CSV | 장르별 지표와 집계 | 중간 |
| 수시 | CompareLab | HTML 단독 사용 가능 | 관찰 조건 | 낮음 |
| 선택 | MCP·DataAsset | 변경 계획, 충돌 검사, 재로드 검증 | 에디터 API와 경로 제한 | 중간 |
| 선택 | 풀 진단·성능 비교 | 구간 계측과 반복 실행 | 실제 풀과 비교군 구현 | 높음 |

### 1. 대상 조사와 개발 지침

먼저 .uproject, *.Target.cs, *.Build.cs, 실제 엔진 경로, 지원 플랫폼, 기존 테스트와 CI를 확인한다. 정상 진입 → 준비 완료 → 행동 → 결과 → 재시작을 소유한 코드를 찾는다. 기존 빌드 실패와 미커밋 상태를 기록한다. 테스트가 실제 세이브·업적·외부 요청을 바꿀 수 있으면 테스트 프로필부터 격리한다.

AGENTS.md에는 작업별 진입점과 공통 규칙만 둔다. Docs 안에서 GAME_DESIGN은 핵심 재미와 루프, GAMEPLAY_SYSTEMS는 현행 규칙과 예외, ARCHITECTURE는 소유자와 데이터 흐름, ART_DIRECTION은 가독성과 연출, DECISIONS는 채택·기각 근거, KNOWN_ISSUES는 재현과 해결 상태, HARNESS는 실행과 결과 해석, References/README는 관찰 양식을 담당한다. 변경된 내용만 갱신하고 확인되지 않은 기획은 제안으로 남긴다.

`.agents/skills/<이름>/SKILL.md`의 name, description, 호출 조건, 작업 순서, 검증과 완료 기준을 대상에 맞춘다.

| 작업 | 원본 스킬 |
|---|---|
| 구현과 구조 | ue-cpp-implementation, ue-component-refactor |
| 오류와 재현 | ue-build-fix, ue-gameplay-test |
| 리뷰와 비용 | ue-code-review, ue-performance-review |
| 에디터와 데이터 | ue-mcp-workflow, ue-asset-workflow |
| 실험과 이력 | ue-prototyping, git-workflow |

기존 스킬과 중복되면 병합한다. 반복되는 교훈만 저장한다. 병렬 작업은 독립 파일로 한정하고 바이너리별 쓰기 담당자를 한 명으로 둔다. 공통 인터페이스와 최종 검증은 주 담당자가 맡는다.

### 2. 빌드와 자동화

`Scripts/Tests/RunLab.ps1`은 Build, Test, All을 지원한다. Test는 기존 바이너리를 쓴다. 프로젝트명 외에 ValidatePattern과 기본 테스트 접두사, 에디터 타깃, 엔진 설치 위치, 소스 빌드의 EngineAssociation, MCP 포트, 로그 성공 표식을 교체한다.

빌드 종료 코드와 성공 표식, 발견 테스트 수 > 0, 고유 성공 경로 수 일치, 큐 완료를 확인한다. 0건, 중단, 시간 초과는 실패로 처리한다. 정상 필터와 존재하지 않는 필터를 각각 실행한다. 결과는 Saved/Logs/RunLab 아래 실행별로 남긴다. 에디터 빌드·일반 게임 빌드·Shipping 패키징은 확인 범위가 다르다.

### 3. 특정 장면만 실행

`Scripts/Tests/PlayLab.ps1`은 별도 에디터 프로세스와 제한 시간을, `play_lab.py`는 PIE 시작·상태 관찰·행동·캡처·종료를 담당한다. 1~5 맵 매핑, DA_LinearRun, 무적, Start From Boss, 웨이브 인덱스, Python에 노출된 함수, 적 수 판정을 대상 조건으로 교체한다.

준비된 뒤에만 시간을 잰다. 잘못된 장면, 대상 부재, 상태 미도달, 캡처 누락을 구분한다. Saved/Lab/Runs에 로그·session.json·frame.png를 남긴다. 직접 함수 호출, 키 입력, 실제 명중을 구분한다. 디스크에 저장된 맵으로 실행하므로 미저장 편집은 반영되지 않는다.

### 4. 개발 메뉴와 실시간 튜닝

`Source/ReflectionLab/Private/Framework/PlayerController/`를 본다.

- RLPIETools.cpp의 F1은 PIE 전용이다. P 무적, F5 재시작, F6 강제 완료, F7 강제 그로기, F8 회복을 대상 게임의 기존 상태 전환으로 교체한다. 타이머, 풀 객체, UI와 입력 포커스 복구를 확인한다.
- RLLabTuning.h/.cpp는 값·범위·저장, RLLabPanel.cpp는 Slate 화면과 입력을 담당한다. 컨트롤러가 소유한다. 실제 계산 지점은 Hooks.md에서 찾는다. 초기에는 변수 하나와 복원부터 검증한다.
- 기준값에 선택 배율을 한 번만 적용한다. 즉시 변하는 값과 다음 행동부터 적용되는 값을 구분한다. 보상, 재생성, 재진입 뒤 이전 값이 누적되지 않는지 확인한다.
- A/B 프리셋은 Saved/Lab에만 저장한다. 버전·개수·형식·범위를 모두 확인한 뒤 일괄 적용한다. 정식 데이터 변경은 채택 이후 별도로 한다.
- 원본 F2는 로컬 싱글플레이 PIE·Development용이다. 네트워크 환경에서는 서버 권한 검증 전까지 끈다. Shipping에서 개발 메뉴·명령·기록이 노출되지 않도록 한다.

### 5. 플레이 기록

`Source/ReflectionLab/Public/Framework/RLPlaytest.h`와 `Source/ReflectionLab/Private/Framework/RLPlaytest.cpp`를 본다. RunStats가 기록기를 소유하고 GameMode가 시도를 열고 닫는다. 실제 판정 코드가 Event를 호출한다.

1. 시작 성공 후 ID를 발급한다. 사망 콜백이 즉시 시도를 종료할 수 있으므로 원인과 피해를 먼저 기록한다. 중복 종료는 무시한다.
2. 행동 시작, 성공, 실패 사유, 상태 전환, 보상을 기록한다. 매 프레임 위치는 수집하지 않는다. 일시정지를 제외하고 슬로우 영향을 받지 않는 시계를 사용한다.
3. Saved/Lab/Playtests 아래 시도별 attempts.csv와 사건별 events.csv를 실행 폴더와 id로 연결한다. 종료 시 저장하므로 비정상 종료 시 진행 중 데이터는 유실될 수 있다. 엔진 테스트는 Saved/Lab/AutomationStats로 분리한다.
4. clear, death, interrupted, forced_clear, debug_restart와 assisted, tuned를 구분한다. 분모 0은 빈칸으로 둔다. 여러 시도 합산 시 총 성공 횟수를 총 유효 시도 횟수로 나눈다.
5. `Scripts/Tests/ShowPlaytest.ps1`의 필드와 필터도 같이 바꾼다. -IncludeTuned, -IncludeDebug를 확인한다. 로컬에 필요한 수치만 남긴다.

| 원본 사례 | 다른 장르에서 정의할 값 |
|---|---|
| 웨이브·보스 | 조작 가능한 과제의 시작, 완료, 포기, 재시도 |
| 패리 시도와 성공 | 핵심 행동의 유효 시도와 성공 조건 |
| 랠리 실패 단계 | 연속 행동이 끊긴 단계와 원인 |
| 도탄 접촉과 피해 | 중간 성공과 최종 보상 |
| 그로기당 피해 | 기회 한 번당 성과 |

### 6. 시각 비교

`Scripts/Tests/CompareLab.html`을 브라우저에서 열고 이미지나 영상 두 개를 비교한다. 장면, 카메라, 해상도, 입력과 시간을 고정하고 한 변수만 바꾼다. 영상의 프레임 단위 동기화는 보장하지 않는다. 선택과 근거를 JSON으로 내보낸다. 사용자 체감과 로그 관측값을 나눠 기록한다.

### 7. 선택 도구

**에셋 자동화** — Content/Python/init_unreal.py의 등록 코드를 기존 초기화와 병합한다. rl_asset_toolset.py는 MCP에 호출을 노출하며 rl_asset_changes.py가 변경과 검증을 수행한다. Python Editor Script Plugin, ToolsetRegistry, ModelContextProtocol 지원과 실제 프로젝트 세션을 확인한다. Config/AssetAutomation.json의 allowed_roots는 대상 테스트 전용 하위 폴더부터 시작한다. 개인 MCP 설정은 복사하지 않는다.

기존 DataAsset의 지원 속성에 read_property → preview → apply → verify를 사용한다. 미저장 변경, 계획 이후 충돌, PIE, 허용 경로 밖 요청을 거부해야 한다. 테스트 사본에서 rollback과 재로드를 확인한다. Text, Map, Set, 임의 BP 그래프에는 적용하지 않는다. Python 모의 검사와 에디터 저장 검증은 별도다. [상세 절차](AssetAutomation.md)

**풀 진단** — 이미 풀을 쓰는 대상에서 RLPoolDiagnosticsSubsystem과 [계측 정의](PoolDiagnostics.md)를 참조한다. rl.Pool start → 선택적 snapshot → stop으로 생성·재사용·반환·최대 동시 수를 확인한다. RunPoolBenchmark.ps1의 before와 after는 결과 라벨이다. 이전·개선 구현은 각각 준비해야 한다. none은 별도 미사용 테스트다. 부하, 워밍업, 반복 수와 빌드 조건을 맞춘다. CPU 배치 비용으로 GPU 성능이나 실전 FPS를 단정하지 않는다.

## 인수 확인표

- [ ] 기존 작업·세이브가 보존됐고 정상 테스트가 통과하며 잘못된 필터는 실패한다.
- [ ] 지정 장면 단독 진입과 정상 진행의 초기 상태를 비교했다.
- [ ] 기본 → A → B → 기본을 반복해도 값이 누적되지 않는다.
- [ ] 정상 완료, 실패 후 재시도, 중도 종료, 강제 완료가 구별된다.
- [ ] 자동화와 실제 기록이 분리되며 사건 수와 요약 수치가 일치한다.
- [ ] Shipping에서 개발 단축키, 콘솔, 기록 파일이 노출되지 않는지 별도 확인했다.
- [ ] 기존 실패, 미검증 항목, 정식 수치 채택 여부를 기록했다.
