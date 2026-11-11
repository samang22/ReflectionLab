# Pool CPU comparison — 2026-11-04

최신 추가 결과: [풀 미사용·기존 풀·개선 풀 3군 비교](THREE-WAY.md) — 풀 미사용 5회와 별도 강제 GC 측정 추가

## 결론

Niagara의 전체 배열 검색을 시스템별 비활성 버킷으로 바꾼 것은 큰 배치에서 효과가 있었다. 반면 작은 배치에서는 추가된 소속 검사와 진단을 포함한 전체 호출 비용이 증가했다. 적·투사체는 이번 측정에서 성능 향상이 확인되지 않았다. 이 변경은 모든 풀을 빠르게 만든 최적화가 아니라, Niagara의 확장성 개선과 공통 수명 관리의 안전성 개선으로 설명해야 한다.

## 측정 조건

- CPU: AMD Ryzen 7 9700X, 8 cores / 16 threads; physical memory approximately 32 GB
- UE 5.8, Win64 Development Editor, MSVC 14.44.35229, NullRHI, no sound
- Before: commit `7ebd2d3a42978fc73a047132ed7ab1b9065de451` plus the new benchmark test only
- After: current working-tree pool changes; exact source hashes in `source-hashes.json`
- 동일한 `RLPoolBenchmarkTests.cpp`로 변경 전 5회, 최종 변경 후 5회 독립 프로세스 실행
- 각 배치는 객체 N개를 모두 획득한 뒤 모두 반환. CSV 시간은 전체 배치의 acquire + activate + release + deactivate 비용
- 적·투사체·소멸 효과: 배치 32/128개, 22 iterations. Niagara: 32/128/512/1024개, 32 iterations
- iteration 0은 빈 풀에서 생성. warm 요약에서는 iteration 1~3도 제외
- 본문 대표값은 프로세스별 warm 중앙값 5개의 중앙값. 케이스별 유효 warm 표본은 actor pools 90개, Niagara 140개
- p95는 모든 유효 warm 표본을 합친 기술 통계이며 신뢰구간이 아님
- Niagara는 빈 UNiagaraSystem 8종을 번갈아 사용. 실제 이펙트의 emitter/GPU 비용은 측정하지 않음
- 월드 tick, 렌더링, CSV 기록과 world 생성/파괴, GC 회수 시간은 타이밍에서 제외
- Development 진단 inventory의 유지 비용은 포함. Niagara 진단은 이번에 추가되었으므로 순수 검색 알고리즘만의 비교가 아니라 전체 변경의 비교
- 측정 동안 다른 프로젝트의 Unreal Editor가 열려 있었으며 시스템 전체 부하·CPU affinity를 통제하지 않음. 실행 순서도 before 이후 after로 고정되어 작은 차이의 인과 해석에 한계가 있음

## 재사용 배치 결과

감소율 양수는 비용 감소, 음수는 증가. ms는 단일 객체나 전체 프레임 시간이 아니다.

| 대상 | 배치 | 변경 전 ms | 변경 후 ms | 비용 감소율 | 차이 ms | 전 p95 | 후 p95 |
|---|---:|---:|---:|---:|---:|---:|---:|
| Enemy | 32 | 0.4784 | 0.4860 | -1.6% | +0.0076 | 0.8314 | 0.8549 |
| Enemy | 128 | 2.1635 | 2.3074 | -6.6% | +0.1439 | 2.8587 | 3.2544 |
| NiagaraLookup8Systems | 32 | 0.0140 | 0.0260 | -86.4% | +0.0121 | 0.0160 | 0.0408 |
| NiagaraLookup8Systems | 128 | 0.1307 | 0.1086 | +16.9% | -0.0222 | 0.1937 | 0.1479 |
| NiagaraLookup8Systems | 512 | 2.0177 | 1.5688 | +22.2% | -0.4489 | 2.5743 | 1.9374 |
| NiagaraLookup8Systems | 1024 | 8.6775 | 1.1033 | +87.3% | -7.5742 | 9.7569 | 1.7569 |
| Projectile | 32 | 0.2832 | 0.2885 | -1.9% | +0.0053 | 0.4539 | 0.4649 |
| Projectile | 128 | 1.2625 | 1.3312 | -5.4% | +0.0687 | 1.9062 | 2.1380 |
| ProjectileEffect | 32 | 0.4256 | 0.4277 | -0.5% | +0.0021 | 0.4836 | 0.6349 |
| ProjectileEffect | 128 | 1.7671 | 1.7682 | -0.1% | +0.0011 | 2.0789 | 2.2148 |

## 실행 간 편차

| 대상 | 배치 | 전: 5회 중앙값 범위 ms | 후: 5회 중앙값 범위 ms |
|---|---:|---:|---:|
| Enemy | 32 | 0.4756–0.4984 | 0.4685–0.7246 |
| Enemy | 128 | 2.0437–2.6721 | 2.1015–2.4566 |
| NiagaraLookup8Systems | 32 | 0.0095–0.0152 | 0.0229–0.0262 |
| NiagaraLookup8Systems | 128 | 0.1199–0.1495 | 0.0994–0.1130 |
| NiagaraLookup8Systems | 512 | 1.9772–2.0347 | 0.7631–1.6278 |
| NiagaraLookup8Systems | 1024 | 8.5759–9.2569 | 1.0093–1.5055 |
| Projectile | 32 | 0.2812–0.2957 | 0.2832–0.3973 |
| Projectile | 128 | 1.1483–1.2859 | 1.2471–1.4658 |
| ProjectileEffect | 32 | 0.4216–0.4380 | 0.3031–0.4476 |
| ProjectileEffect | 128 | 1.6870–1.8917 | 1.3529–1.9016 |

512개 Niagara의 변경 후 비용은 실행별 편차가 크다. 내부 검색을 버킷으로 바꿨다는 사실과, 전체 Niagara API 비용이 모든 크기에서 선형으로 증가한다는 주장은 구분해야 한다. 이 테스트는 후자를 입증하지 않는다.

## 빈 풀의 생성 배치

아래는 각 프로세스에서 해당 월드의 풀이 비어 있을 때 생성한 배치의 중앙값이다. 디스크·에셋 캐시를 지운 첫 게임 실행 시간이 아니므로 초기 프레임드롭 개선의 증거로 사용할 수 없다.

| 대상 | 배치 | 전 생성 배치 ms | 후 생성 배치 ms |
|---|---:|---:|---:|
| Enemy | 32 | 4.3037 | 4.5704 |
| Enemy | 128 | 17.5226 | 17.0740 |
| NiagaraLookup8Systems | 32 | 0.4342 | 0.5662 |
| NiagaraLookup8Systems | 128 | 1.0377 | 1.4693 |
| NiagaraLookup8Systems | 512 | 5.4033 | 4.6727 |
| NiagaraLookup8Systems | 1024 | 14.9001 | 9.5254 |
| Projectile | 32 | 3.2587 | 2.3262 |
| Projectile | 128 | 8.7778 | 8.7411 |
| ProjectileEffect | 32 | 3.0689 | 2.8175 |
| ProjectileEffect | 128 | 10.5681 | 11.8437 |

## 적용한 구조 변경

1. `RLPoolStorage.h`의 공통 lease 검사와 유효 객체 pop을 전용 풀들이 공유. lease는 비활성화 전에 반납해 중복·재진입 반환을 차단
2. 적·투사체·고리·소멸 효과·잔상·Niagara 반환에 같은 보관 정책 적용. 전용 subsystem과 타입별 활성화/초기화 코드는 유지
3. Niagara를 시스템별 `InactiveBySystem` 버킷으로 분리하여 매 획득 시 전체 보관 배열을 순회하던 경로 제거
4. `rl.Pool.MaxInactivePerBucket` 기본값 256. 0은 무제한. 클래스/시스템별 반환 보관 상한이며 활성 객체 생성은 제한하지 않음
5. 설정한 상한까지 사전 생성. 반환 시 넘치는 객체는 제거. 기존 비활성 목록을 설정 변경 즉시 일괄 축소하는 유휴 trim 기능은 구현하지 않음
6. 맵 배치/직접 생성한 적·탄의 자기 반환은 `AdoptActiveEnemy/Projectile`로 명시적으로 편입해 기존 호출 호환성 유지
7. UObject 진단으로 확장하여 Niagara를 기록하고 고리도 같은 진단에 포함. 제거한 Niagara는 진단 inventory에서도 제외

## 검증과 한계

- 최종 Development Editor 빌드 성공; 일반 자동 테스트 35개 성공, 0개 실패
- `PoolSafetyAndRetention`: 상한 2에서 활성 탄환 3개 유지, 반환 후 2개만 보관, 중복 반환, 미편입 객체 거부, prewarm 상한, 시스템별 재사용, 완료 콜백, 파괴된 빈 슬롯 건너뛰기 검증
- 기존 lifecycle 10-cycle, 소멸 효과, 고리, 충돌·반사·지원 보호막 등 회귀 테스트 통과
- 첫 회귀 검사에서 기존 직접 생성 적의 반환 호환성 실패를 발견해 명시적 편입 경로로 수정. 최종 회귀 검사 통과
- 상한으로 보관 객체 수가 제한되는 것은 검증했지만 RSS/VRAM 감소량은 측정하지 않음. Destroy 이후 실제 메모리 회수에는 GC 등이 관여
- 상한을 넘는 반복 burst에서는 재생성 비용이 생길 수 있음. 이번 warm 비교는 상한 아래에서 재사용하는 조건
- 실제 후반 라운드의 프레임 시간·GPU·패키지 성능·시각 결과는 이번 측정 대상이 아님. FPS 향상이나 초기 이펙트 프레임드롭 해결을 주장하지 않음

## 재실행

각 버전을 먼저 빌드한 뒤 ReflectionLab 에디터를 닫고 다음을 실행한다. 이전 버전으로 되돌리는 작업은 자동화하지 않는다.

```powershell
./Scripts/Tests/RunPoolBenchmark.ps1 -Label before
# 변경 버전을 빌드한 뒤
./Scripts/Tests/RunPoolBenchmark.ps1 -Label after
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/ThirdParty/Python3/Win64/python.exe' -B Scripts/Tests/summarize_pool_benchmarks.py Saved/Profiling/PoolComparison --output Saved/Profiling/PoolComparison/summary.json
```

`before` 실행은 변경 전 소스에 같은 benchmark 파일을 추가한 빌드에서 수행해야 한다. Label만 before로 바꾸면 이전 구현을 측정하는 것이 아니다.

게임에서 기존 `rl.Pool start`, `rl.Pool snapshot`, `rl.Pool stop`을 사용하면 현재 Enemy/Projectile/RollAfterimage/ProjectileEffect 외에 생성된 RingAttack/Niagara도 같은 CSV에 기록된다. start/stop은 게임 사용량 진단이며 위 CPU benchmark와 별도이다.

원본 표본은 `raw/`, 전체 통계는 `summary.json` 및 `summary.csv`. 테스트 경로는 `ReflectionLabPerformance.Pools`; 일상 correctness suite인 `ReflectionLab.`와 구분한다.
