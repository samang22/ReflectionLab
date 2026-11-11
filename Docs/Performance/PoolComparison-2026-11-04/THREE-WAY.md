# 풀 미사용·기존 풀·개선 풀 3군 비교

2026-11-04 추가 측정. 기존 `README.md`의 2군 비교와 원본 CSV는 보존하고, 풀 미사용군 5회 독립 실행을 추가했다. 전체 15회 프로세스 실행, 10가지 배치 조건을 비교한다.

## 핵심 결과

- 적·투사체·소멸 효과는 두 풀 구현 모두 매번 생성·파괴하는 방법보다 호출 비용이 작았다. 기존 풀 대비 개선 풀의 안전성 검사 비용 증가는 앞선 측정 그대로다.
- Niagara 1,024개에서는 기존 풀의 호출 비용이 풀 미사용의 생성·제거 호출 비용보다 컸다. 전체 배열 검색이 항상 풀의 이점을 보장하지 않는 사례다. 개선 풀에서는 비용이 크게 줄었다.
- GC는 풀 미사용군에서 별도로 측정했으며 아래 API 비교 표에 더하지 않았다. 풀을 쓴 두 경우의 GC는 이번에 측정하지 않았다.

## 3군 CPU 호출 비용

단위는 ms / 전체 배치. 각 실행의 warm 중앙값 5개의 중앙값이며, 렌더링·월드 tick·GC를 제외한다. 풀 미사용의 warm은 메모리/에셋 초기 실행 이후를 뜻할 뿐, 객체를 재사용한다는 뜻이 아니다.

| 대상 | 배치 | 풀 미사용 | 기존 풀 | 개선 풀 | 미사용 / 개선 비용비 |
|---|---:|---:|---:|---:|---:|
| Enemy | 32 | 6.1661 | 0.4784 | 0.4860 | 12.69배 |
| Enemy | 128 | 22.5400 | 2.1635 | 2.3074 | 9.77배 |
| NiagaraLookup8Systems | 32 | 0.3022 | 0.0140 | 0.0260 | 11.62배 |
| NiagaraLookup8Systems | 128 | 0.8806 | 0.1307 | 0.1086 | 8.11배 |
| NiagaraLookup8Systems | 512 | 3.0227 | 2.0177 | 1.5688 | 1.93배 |
| NiagaraLookup8Systems | 1024 | 5.9428 | 8.6775 | 1.1033 | 5.39배 |
| Projectile | 32 | 3.2722 | 0.2832 | 0.2885 | 11.34배 |
| Projectile | 128 | 11.9814 | 1.2625 | 1.3312 | 9.00배 |
| ProjectileEffect | 32 | 3.8319 | 0.4256 | 0.4277 | 8.96배 |
| ProjectileEffect | 128 | 14.1781 | 1.7671 | 1.7682 | 8.02배 |

## 풀 미사용군의 강제 GC 보조 측정

각 배치의 참조 배열을 비운 다음 `CollectGarbage(RF_NoFlags, true)`로 동기 전체 GC를 실행했다. 이 시간에는 해당 배치뿐 아니라 엔진 전체의 GC housekeeping도 들어간다. 실제 게임은 매 배치마다 전체 GC를 하지 않으므로 이를 프레임드롭의 크기나 풀링으로 절약한 GC 시간으로 해석하면 안 된다. pooled GC를 0으로 놓고 비교하지 않는다.

| 대상 | 배치 | 강제 GC 중앙값 ms | 5회 중앙값 범위 ms |
|---|---:|---:|---:|
| Enemy | 32 | 23.2910 | 22.9140–24.4956 |
| Enemy | 128 | 25.4077 | 25.0901–25.6025 |
| NiagaraLookup8Systems | 32 | 21.9903 | 21.6973–25.2349 |
| NiagaraLookup8Systems | 128 | 22.6962 | 21.7999–29.2373 |
| NiagaraLookup8Systems | 512 | 23.0128 | 22.3663–29.3463 |
| NiagaraLookup8Systems | 1024 | 24.1857 | 23.0066–24.7123 |
| Projectile | 32 | 22.8913 | 22.5080–23.5693 |
| Projectile | 128 | 24.0371 | 23.8847–24.3934 |
| ProjectileEffect | 32 | 23.3280 | 22.8262–23.9267 |
| ProjectileEffect | 128 | 25.7187 | 25.2619–26.2742 |

## 작업량과 비교 조건

1. 기존 풀과 개선 풀은 앞선 원본 측정 그대로다. 새 테스트가 당시 결과를 다시 측정한 것처럼 표시하지 않는다.
2. 새 풀 미사용군도 같은 UE 5.8 Development Editor/NullRHI, 네이티브 클래스, 32/128 actor 배치, Niagara 32/128/512/1024 배치와 빈 시스템 8종을 사용했다.
3. actor 22회, Niagara 32회 반복하고 iteration 0~3을 제외했다. 케이스별 5회 실행의 유효 표본은 actor 90개, Niagara 140개다.
4. 풀 미사용은 매 반복마다 `SpawnActor`/`NewObject`로 생성하고 기존과 같은 activation/deactivation 작업 뒤 `Destroy`/`DestroyComponent`로 제거한다. typed pool의 Acquire/Release, lease, bucket, 재사용을 호출하지 않는다.
5. 이름에 Pool이 들어간 `DeactivateForPool` 및 효과 activation 함수는 동일한 상태 정리·파편 생성 작업을 맞추기 위해 직접 호출한다. 이 함수명만으로 객체가 풀에 반환되는 것은 아니다. 테스트에서는 효과가 자연 만료하는 Tick/Return 경로를 실행하지 않는다.
6. 적의 lifecycle 함수는 private이므로 기존 friend인 enemy subsystem에 `WITH_DEV_AUTOMATION_TESTS` 전용 static lifecycle helper를 추가했다. helper는 subsystem 인스턴스를 얻거나 저장소를 사용하지 않고 직접 생성·활성화·비활성화·파괴만 한다. 새 friend 선언은 추가하지 않았다.
7. 강제 GC로 임시 객체가 무한히 쌓이지 않게 했으며, 사용하는 mesh/material/system은 strong reference로 GC 사이에 유지했다. 원래 pooled 측정에는 이 강제 GC가 없다. allocator/cache 상태까지 완전히 동일한 실험은 아니다.
8. 일반 적/탄환 BP의 전체 gameplay, AI, BeginPlay, 실제 Niagara emitter/GPU, 프레임 시간 및 RSS/VRAM 비교가 아니다. 같은 native pool lifecycle 비용을 비교하는 microbenchmark다.
9. 기존 before/after와 no-pool은 시간 순서대로 실행했고, OS 부하·CPU affinity·다른 프로젝트 에디터를 완전히 통제하지 않았다. 작은 차이는 통계적 유의성 주장 없이 참고값으로 다룬다.

## p95와 실행 간 편차

| 대상 | 배치 | 미사용 p95 | 기존 p95 | 개선 p95 | 미사용 5회 중앙값 범위 |
|---|---:|---:|---:|---:|---:|
| Enemy | 32 | 7.8782 | 0.8314 | 0.8549 | 5.9450–6.5157 |
| Enemy | 128 | 27.3669 | 2.8587 | 3.2544 | 22.3915–24.9715 |
| NiagaraLookup8Systems | 32 | 0.4598 | 0.0160 | 0.0408 | 0.2984–0.3684 |
| NiagaraLookup8Systems | 128 | 1.3759 | 0.1937 | 0.1479 | 0.8117–1.0688 |
| NiagaraLookup8Systems | 512 | 4.2711 | 2.5743 | 1.9374 | 2.7780–4.0375 |
| NiagaraLookup8Systems | 1024 | 7.4131 | 9.7569 | 1.7569 | 5.6184–6.0603 |
| Projectile | 32 | 4.2481 | 0.4539 | 0.4649 | 3.0033–3.3298 |
| Projectile | 128 | 14.9948 | 1.9062 | 2.1380 | 11.7984–13.4101 |
| ProjectileEffect | 32 | 4.6271 | 0.4836 | 0.6349 | 3.6678–3.9164 |
| ProjectileEffect | 128 | 15.9727 | 2.0789 | 2.2148 | 14.1222–15.0162 |

## 재실행 및 근거

현재 버전에서 풀 미사용군만 실행하려면:

```powershell
./Scripts/Tests/RunPoolBenchmark.ps1 -Label none -Runs 5
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/ThirdParty/Python3/Win64/python.exe' -B Scripts/Tests/summarize_pool_benchmarks.py Saved/Profiling/PoolComparison --three-way --output Saved/Profiling/PoolComparison/summary-three-way.json
```

- 새 테스트: `ReflectionLabPerformance.NoPool` / `RLUnpooledBenchmarkTests.cpp`
- 새 소스 추가 후 빌드 캐시가 테스트를 누락한 것을 실행 로그로 확인해 `-NoUBTMakefiles`로 다시 빌드했다. 컴파일 실패(private 접근)는 editor-test-only helper로 해결했다.
- 최종 빌드 성공 및 풀 미사용 benchmark 5/5 통과. `verification-no-pool.txt`에 성공과 종료 기록 보관
- 전체 결과: `summary-three-way.csv`, 상세 통계: `summary-three-way.json`, 원본: `raw/none_1.csv`~`none_5.csv`
- 기존 2군 원본 및 `summary.json`, `summary.csv`, `source-hashes.json`, 기존 35-test 검증 기록은 그대로 유지
- 추가 테스트 소스 해시: `source-hashes-three-way.json`
