---
name: ue-performance-review
description: ReflectionLab의 풀 사용량, 프레임 병목, CPU 비용 또는 최적화 전후 비교를 분석할 때 사용한다.
---

# 재현 가능한 측정

저장소 루트를 기준으로 작업한다.

1. 비교할 빌드 구성, 맵, 적 수, 입력, 시간, 워밍업, 반복 수를 통일한다. 기존 기준선은 Docs/Performance에서 측정 범위를 먼저 확인한다.
2. 풀 사용량은 Docs/PoolDiagnostics.md에 따라 rl.Pool start 후 같은 구간에서 rl.Pool stop 을 실행한다. Saved/Profiling/PoolDiagnostics의 최신 CSV를 확인한다. snapshot은 중간 기록용이다.
3. Scripts/Tests/RunPoolBenchmark.ps1의 before와 after는 기록용 라벨이다. 실제 구현이 다른 실행본인지 확인한다. none은 별도 NoPool 테스트다. 측정 때문에 작업 트리를 되돌리지 않는다.
4. created, reused, peak_active와 구간 종료 후 잔존 객체를 보고한다. 배치 비용, 프레임 시간, 메모리를 구분하고 반복 편차와 진단 오버헤드를 명시한다. 성능 향상 주장은 측정한 지표로 한정한다.
