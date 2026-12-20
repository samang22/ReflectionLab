# 문제와 회귀 검증

발생을 확인한 문제, 재현하지 못한 의심, 수정 후 남은 검증을 구분한다. 기록이 없다고 전체 게임이 정상임을 의미하지 않는다.

## R03 전이 후 랠리탄 소멸 — 작업본에서 수정 및 재검증

- 재현 조건은 둘째 일반전에서 과부하병을 처치하고 후계자와 플레이어 사이에 일반 사수가 겹치는 구도다.
- 패리 반환탄이 중간 사수의 배리어에서 소멸했다. 랠리 시작 시 주변 적 탄도 정리되므로 발사가 멈춘 것처럼 보일 수 있다.
- [OnRallyParry](../Source/ReflectionLab/Private/Enemies/Components/RLChamberPracticeComponent.cpp)에서 소유권 변경 후 매번 호위병 이동 충돌을 제외한다. [접촉 처리](../Source/ReflectionLab/Private/Combat/RLProjectileContactComponent.cpp)에서도 역방향 겹침을 검사한다.
- 직전 개발 세션에서 [ChamberPractice](../Source/ReflectionLab/Private/Tests/RLChamberPracticeTests.cpp) 포함 자동화 46개 통과 및 별도 PIE에서 사수를 사이에 두고 동일 탄 6회 반환 후 후계자 배리어 해제 확인. 스크립트가 반사 방향과 배치를 제어한 결과다. 수동 조준 난이도와 다른 원인의 시인성은 별도로 확인한다.

## 확인 범위에 주의할 사항

- [기존 이동 문서](ChamberTravel.md)는 작성 당시 범위를 설명한다. 현재 라운드 구성은 DA_LinearRun, 실제 방 진입과 대조한다. 구형 방 파일이 남아 있다는 이유만으로 삭제하지 않는다.
- 과거 [풀 비교](Performance/PoolComparison-2026-11-04/THREE-WAY.md)의 수치는 해당 조건에 한정한다. 현재 렌더링과 실사용 프레임 시간은 다시 측정해야 한다.

새 이슈에는 빌드·맵·진입 방식, 입력 순서, 기대와 관찰, 로그나 캡처 경로, 수정 위치, 재검증 결과 및 잔여 범위를 기록한다.
