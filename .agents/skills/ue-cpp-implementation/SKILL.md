---
name: ue-cpp-implementation
description: ReflectionLab에서 UE C++ 게임 기능을 추가하거나 기존 동작 오류를 수정할 때 사용한다.
---

# 게임 규칙 변경

저장소 루트를 기준으로 작업한다.

1. Docs/ARCHITECTURE.md에서 소유자를 찾고 Source/ReflectionLab의 Public 선언부터 Private 실행 경로와 기존 Tests까지 추적한다. 버그면 먼저 실패 조건을 재현한다.
2. 플레이어 입력, 서버 판정, 연출 중 바뀌는 경계만 고친다. 예를 들어 패리탄은 ARLProjectile::Reflect가 매번 소유권과 이동 충돌 예외를 다시 설정한다. 첫 반격과 후속 반격을 나눠 확인한다.
3. C++이 상태와 판정을 소유하고 BP가 에셋을 연결하도록 유지한다. 수치 변경 전 BP 기본값과 DataAsset이 실제로 덮어쓰는지 확인한다.
4. Scripts/Tests/RunLab.ps1 -Mode All 로 빌드 및 자동화를 확인한다. 바뀐 동작과 기존 예외 경로를 각각 검증하고 필요한 PIE 결과, 변경한 규칙 및 미확인 범위를 남긴다.
