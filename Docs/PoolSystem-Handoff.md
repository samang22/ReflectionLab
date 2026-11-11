# Unreal Engine 객체 풀 구조 전달 문서

이 문서는 ReflectionLab의 현재 풀 구현을 다른 Unreal C++ 프로젝트에 적용하기 위한 설계 참고 자료다. 완성된 범용 플러그인이나 파일 복사만으로 동작하는 패키지는 아니다. 대상 프로젝트의 클래스, 모듈, 초기화 경로에 맞게 구현해야 한다.

## 1. 전달할 설계

월드별 `UWorldSubsystem`이 풀을 관리한다. 적, 투사체, Niagara 등 타입별 subsystem과 명확한 API를 유지하고, 저장소의 공통 연산만 공유한다.

- Actor 파생 타입은 `TSubclassOf<T>`별 버킷으로 분리한다.
- Niagara는 `UNiagaraSystem*`별 비활성 버킷으로 분리한다.
- 비활성 객체는 배열 끝에서 꺼내며, 파괴된 항목은 건너뛴다.
- 빈 풀이면 새 객체를 생성한다. 활성 객체 수를 보관 상한으로 제한하지 않는다.
- 활성화/비활성화는 실제 객체가 담당하고, 풀은 획득·반환·보관 정책을 담당한다.
- 활성 대여 목록에서 먼저 제거한 다음 비활성화한다. 비활성화 중 완료 이벤트가 다시 발생해도 중복 반환되지 않아야 한다.
- 클래스/시스템별 비활성 보관 상한을 둔다. 넘치는 객체는 반환 시 제거한다.
- 진단은 실제 소유권과 분리하며, 약한 참조로 객체를 관찰한다.

모든 객체를 하나의 거대한 범용 subsystem으로 통합하는 설계는 아니다. 공통 코드는 작은 저장소 도우미이며, 공격·체력·이펙트 설정 등의 게임 로직을 알지 못한다.

## 2. 현재 소스의 위치와 이식 범위

아래 소스·테스트·문서 경로는 모두 원본 프로젝트의 절대 경로다. 헤더와 구현 파일을 각각 명시했다.

### 공통 도우미 — 가장 먼저 참고

- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Framework/RLPoolStorage.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Framework/RLPoolStorage.cpp`
  - `FRLPoolLeases`: 현재 대여 중인 객체를 약한 참조 집합으로 추적한다.
  - `Acquire`, `Contains`, `Release`, `Reset` 제공. `Release`는 유효한 활성 대여만 한 번 소비한다.
  - 256회 획득마다 파괴된 대여 항목을 정리한다.
  - `RLPoolStorage::PopValid`: 비활성 배열을 pop하면서 무효 항목을 건너뛴다.
  - `GetMaxInactive`, `CanRetain`: 비활성 보관 정책을 공유한다.

### Actor 풀 — 대상 프로젝트의 클래스에 맞춰 재구현

- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Combat/RLProjectilePoolSubsystem.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Combat/RLProjectilePoolSubsystem.cpp`
  - 클래스별 버킷, `PrewarmPool`, `AcquireProjectile`, `ReleaseProjectile`
  - 새 Owner/Instigator와 Transform을 활성화 시 전달한다.
- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Enemies/RLEnemyPoolSubsystem.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Enemies/RLEnemyPoolSubsystem.cpp`
  - 클래스별 버킷, `PrewarmPool`, `AcquireEnemy`, `ReleaseEnemy`
  - deferred spawn으로 비활성 생성 상태를 준비한다.
- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Combat/RLRingAttackPoolSubsystem.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Combat/RLRingAttackPoolSubsystem.cpp`
  - 단일 고리 타입의 재사용 사례
- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Combat/RLProjectileEffectPoolSubsystem.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Combat/RLProjectileEffectPoolSubsystem.cpp`
  - 소멸 효과 Actor뿐 아니라 파편 컴포넌트와 MID도 유지하는 사례
- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Player/RLRollAfterimagePoolSubsystem.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Player/RLRollAfterimagePoolSubsystem.cpp`
  - 잔상 리소스 준비 및 월드 종료 시 명시적 정리 사례

Actor 풀에는 ReflectionLab 전용 Actor의 활성화 함수와 데이터 타입이 연결되어 있다. 원본 적·탄환 전체를 복사해서 의존성을 따라가는 대신, 대상 프로젝트의 적·탄환 생명주기에 같은 계약을 구현한다.

### Niagara 풀 — 별도로 이식하기 쉬운 사례

- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Combat/RLVFXPoolSubsystem.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Combat/RLVFXPoolSubsystem.cpp`
  - `PlaySystemAtLocation`, `ReleaseSystem`
  - `InactiveBySystem`: 시스템별 빈 컴포넌트 목록
  - `PooledComponents`, `ComponentSystems`: 소유 참조와 시스템 연결
  - `OnSystemFinished`로 자동 반환, 수동 반환도 지원
  - `SetAutoActivate(false)`, `SetAutoDestroy(false)` 후 직접 수명 관리
  - `Deinitialize`에서 대여 상태 해제 → delegate 해제 → 컴포넌트 종료/제거

종료되지 않는 looping 시스템에는 자동 반환을 기대하지 말고 수동 반환 시점을 정한다. 외부에서 시스템 에셋이나 delegate를 임의로 바꾸는 것은 이 API의 지원 계약에 포함하지 않는다.

### 진단과 검증 — 게임 기능과 분리

- 헤더: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Public/Framework/RLPoolDiagnosticsSubsystem.h`
  - 구현: `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Framework/RLPoolDiagnosticsSubsystem.cpp`
  - `Created`, `Acquired`, `Released`, `Retired`
  - 현재 활성/비활성 수, 최고 활성 수, 측정 구간 생성/재사용/획득/반환 횟수
  - `rl.Pool start`, `rl.Pool snapshot`, `rl.Pool stop`
  - `C:/Report/Projects/ReflectionLab/Saved/Profiling/PoolDiagnostics`에 CSV 기록
  - Shipping에서는 진단 subsystem과 console command를 사용하지 않는다.
- `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Tests/RLPoolLifecycleTests.cpp`
- `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Tests/RLPoolSafetyTests.cpp`
- `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Tests/RLProjectileEffectPoolTests.cpp`
- `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Tests/RLRingAttackPoolTests.cpp`

## 3. 획득·반환 계약

### 획득

1. 클래스/시스템, World와 종료 상태를 확인한다.
2. 해당 버킷에서 유효한 비활성 객체를 꺼낸다.
3. 없으면 안전한 비활성 상태로 생성한다. 생성 실패는 `nullptr`로 전달한다.
4. 대여 목록과 진단 상태를 활성화보다 먼저 갱신한다.
5. Transform, Owner/Instigator, 설정과 런타임 상태를 복원하고 활성화한다.
6. 활성화 도중 overlap/delegate가 발생해 즉시 반환될 수 있음을 처리한다. 호출자가 무조건 활성이라고 가정하지 않도록 대상 API의 반환 계약을 정한다.

### 반환

1. 유효 객체인지, 같은 World인지, 해당 풀의 활성 대여인지 검사한다.
2. 활성 대여를 먼저 소비한다. 두 번째 반환은 여기서 종료한다.
3. 타이머와 비동기 작업, 공격, 이동, 완료 이벤트 등 객체별 상태를 정리한다.
4. Tick·충돌·표시를 비활성화하고 Owner/Instigator·이전 타깃 등 참조를 해제한다.
5. 진단의 유효 반환 횟수를 갱신한다.
6. 상한 미만이면 한 번만 보관한다. 초과하면 Actor/Component를 제거하고 소유 목록과 진단 목록도 정리한다.

Tick이나 타이머를 끄는 것만으로 모든 컴포넌트가 정지하는 것은 아니다. CharacterMovement, AI/path following, Niagara와 각종 gameplay delegate도 타입별로 점검해야 한다.

### 직접 생성하거나 맵에 배치한 Actor

현재 프로젝트는 적·투사체의 자기 반환에서 `AdoptActiveEnemy` / `AdoptActiveProjectile`로 명시적으로 풀에 편입할 수 있다. 기존 호출과의 호환을 위한 경로다.

일반 `Release`가 임의 객체를 자동으로 받아들이게 하지 않는다. 대상 프로젝트에 배치 Actor 재사용 요구가 없다면 이 편입 API를 생략해도 된다. 요구가 있다면 같은 World와 활성 상태를 검증하고, 초기화 계약을 만족하는 객체에만 편입을 허용한다.

## 4. 객체별 초기화 점검

- 투사체: 속도/가속, 수명 타이머, 소유자, 충돌 무시 대상, 반사 여부, 관통/튕김 잔여 횟수, 타깃, trail과 이전 특수탄 상태
- 적: 현재 체력, 사망/무적/보호막 상태, AI 타깃과 경로, 공격 타이머, 이동, 애니메이션, 생성·사망 연출
- 효과: 경과 시간, 지속 시간, 위치/스케일, opacity, MID 파라미터, 사용 중인 mesh/material, 활성 컴포넌트
- Niagara: 시스템별 재사용, transform/visibility, 완료 delegate, 활성 상태, 외부에서 설정한 user parameter 및 attachment

현재 Niagara 구현은 범용 user parameter와 attachment를 모두 자동 초기화하는 장치가 아니다. 이를 사용하는 대상 프로젝트에서는 파라미터 복원/해제 계약을 추가한다.

초기화는 무조건 모든 리소스를 다시 만드는 작업이 아니다. 파편 컴포넌트나 재질 인스턴스를 유지할 수 있으면 재사용하고, 원본 리소스가 바뀌었을 때 필요한 부분만 갱신한다.

## 5. 소유권·수명·설정의 주의점

- `FRLPoolLeases`의 약한 참조는 GC 소유권을 제공하지 않는다. 비활성 배열과 필요한 UObject/컴포넌트 소유 목록은 `UPROPERTY` 등으로 유지한다. Actor의 월드 소유와 임의 UObject의 수명을 혼동하지 않는다.
- 현재 대여 기록은 객체 단위다. 이전 활성화의 늦은 비동기 callback이 같은 객체의 새 대여를 반환하는 문제까지 막는 세대 핸들은 없다. 타이머/작업 취소를 기본으로 하고, 취소 불가능한 작업이 있으면 대상 프로젝트에서 activation serial/token을 검증한다.
- 보관 상한 기본값은 클래스/시스템별 256, `0`은 무제한이다. `rl.Pool.MaxInactivePerBucket`으로 설정하며 게임 스레드에서 사용한다. 대상 게임의 부하에 맞춰 값을 다시 결정한다.
- 현재는 반환 시 초과분을 제거하는 정책이다. 이미 쌓인 빈 목록을 설정 변경 즉시 일괄 축소하거나 시간 경과로 trim하는 기능은 없다. 보관 상한을 낮추면 반복 burst에서 생성·파괴가 다시 늘 수 있다.
- 투사체/적의 `PrewarmPool(DesiredInactiveCount)`는 비활성 개수를 목표로 한다. 잔상 풀은 활성 포함 전체 개수를 목표로 한다. 대상 API에는 의미를 이름과 문서에 명확히 표시한다.
- World를 넘겨 객체를 공유하지 않는다. 대상 프로젝트에서는 gameplay/PIE 등 어떤 WorldType에서 subsystem을 생성할지 명시한다. 현재 모든 전용 풀이 같은 WorldType 필터를 구현한 것은 아니다.
- 현재 적에는 기존 `friend class URLEnemyPoolSubsystem`이 남아 있다. 이것을 이식 요구사항으로 삼지 않는다. 대상에는 공개된 좁은 lifecycle 함수나 별도 인터페이스를 사용하고 새 `friend`를 추가하지 않는다.
- 적 풀의 `WITH_DEV_AUTOMATION_TESTS` 전용 unpooled helper는 측정을 위한 접근 경로다. 일반 게임 API로 이식할 필요가 없다.

## 6. 대상 프로젝트에 적용하는 순서

1. 현재 Spawn/Destroy 경로, 기존 풀 유무, Actor/Component 소유권, 활성화/사망/완료 이벤트와 예상 동시 개수를 조사한다.
2. 기존 풀이 있다면 먼저 재사용하고 중복 subsystem을 만들지 않는다. 첫 적용 대상은 수명이 짧고 생성 빈도가 높은 타입 하나로 제한한다.
3. prefix와 module export macro를 대상에 맞춰 바꾸고, 작은 공통 도우미와 타입별 풀을 구현한다. 공통 함수를 별도 모듈에 놓으면 해당 모듈의 API export도 필요하다.
4. 객체의 공개 lifecycle 계약을 구현하고 직접 Spawn/Destroy하는 호출부를 획득/반환으로 연결한다. map-loaded 객체 편입 여부는 별도로 결정한다.
5. Niagara가 필요하면 시스템별 버킷과 완료/수동 반환을 추가한다.
6. 월드 종료, 실패/무효 입력, 중복 반환, 외부 파괴, 초과 보관, 재활성화 상태를 검사한다.
7. 실제 대상 클래스와 이펙트로 사전 생성량·보관 상한을 조절하고 성능을 측정한다.

일반적인 모듈 의존성은 `Core`, `CoreUObject`, `Engine`이며 Niagara 구현에는 `Niagara`가 필요하다. ReflectionLab의 AI·UI·전투 의존성을 공통 풀 때문에 함께 가져오지 않는다.

## 7. 완료 조건

- 최소 10회 획득/반환에서 같은 객체 재사용과 상태 초기화 확인
- 중복 반환 및 비활성화 중 완료 callback 재진입이 목록/카운터를 중복 갱신하지 않음
- 풀에서 발급하지 않은 객체와 다른 World 객체의 일반 반환 거부
- 필요하면 명시적 편입 경로 검증
- 풀 부족 시 정상 생성하고, 사전 생성과 보관 상한 의미 검증
- 상한을 넘는 활성 객체는 유지하고 반환된 초과 객체만 제거
- 외부에서 파괴한 비활성 항목을 재사용하지 않음
- 재시작/맵 종료 후 delegate·timer·component가 이전 World 상태를 사용하지 않음
- Shipping에서 개발 진단을 노출하지 않음
- 기존 gameplay 회귀 검사 및 실제 플레이 확인

성능 테스트와 기능 테스트는 별도로 둔다. 반복 월드 tick 테스트라면 엔진 프레임 카운터/TimerManager가 실제로 진행하는지 먼저 확인한다.

## 8. 측정 근거와 이식 시 해석

원본 보고서: `C:/Report/Projects/ReflectionLab/Docs/Performance/PoolComparison-2026-11-04/THREE-WAY.md`

현재 측정은 UE 5.8 Development Editor/NullRHI에서 네이티브 적·투사체·소멸 효과 및 빈 Niagara 시스템 8종의 배치 CPU 비용을 비교한 것이다. 기존 풀/개선 풀/생성·파괴를 각각 5회 측정했고, 원본 CSV와 실행 방법을 기록했다.

- Actor 계열은 두 풀 모두 생성·파괴보다 호출 비용이 낮았다.
- 개선 풀의 안전성 검사 때문에 기존 풀 대비 일부 Actor 배치는 소폭 느려졌다.
- 큰 Niagara 배치에서는 시스템별 버킷이 유리했지만 작은 배치에는 검사/진단 비용이 추가됐다.
- 렌더링, 실제 emitter simulation, 전체 프레임 시간, 메모리 감소량을 측정한 결과가 아니다.
- 풀 미사용군의 강제 GC 시간은 별도 측정이다. 풀의 GC를 0으로 놓거나 이 시간을 그대로 절약했다고 주장하지 않는다.

이 수치를 다른 프로젝트의 성능 보장으로 인용하지 않는다. 대상의 실제 클래스와 workload로 풀 미사용/기존 방식/새 방식의 작업량을 맞춰 다시 측정한다.

측정 참고 파일:

- `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Tests/RLPoolBenchmarkTests.cpp`
- `C:/Report/Projects/ReflectionLab/Source/ReflectionLab/Private/Tests/RLUnpooledBenchmarkTests.cpp`
- `C:/Report/Projects/ReflectionLab/Scripts/Tests/RunPoolBenchmark.ps1`
- `C:/Report/Projects/ReflectionLab/Scripts/Tests/summarize_pool_benchmarks.py`

## 9. 다른 개발자 또는 AI에게 전달할 요청문

함께 제공한 `C:/Report/Projects/ReflectionLab/Docs/PoolSystem-ImplementationPrompt.txt`를 사용한다. 원본 저장소에 접근할 수 없는 수신자에게는 이 문서와 공통 도우미·진단·Niagara 풀 소스를 함께 제공하고, 대상 프로젝트의 타입별 lifecycle은 직접 구현하도록 전달한다. 원본 적/탄환/에셋 경로까지 무분별하게 복사하지 않는다.
