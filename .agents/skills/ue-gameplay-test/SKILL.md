---
name: ue-gameplay-test
description: ReflectionLab의 웨이브·보스·패리·입력·HUD 등의 재현, 회귀 테스트 추가, PIE 실측이 요청될 때 사용한다.
---

# 실행 경로별 검증

저장소 루트를 기준으로 작업한다.

1. Docs/HARNESS.md에서 가장 가까운 실행 경로를 선택한다. 맵, 웨이브, 설정, 입력과 관찰 가능한 성공·실패 조건을 지정한다.
2. Source/ReflectionLab/Private/Tests에서 실제 테스트 이름을 확인한다. 예를 들어 전이 검증에는 Scripts/Tests/RunLab.ps1 -Mode All -Filter ReflectionLab.Campaign.ChamberPractice 를 사용한다. 새 로직은 재시작 또는 풀 재사용까지 검사한다.
3. PIE에서 F5는 현재 웨이브 재시작, F6은 강제 클리어, F7은 가능할 때 보스 그로기다. 강제 전환과 실제 처치, 직접 함수 호출과 물리 입력을 구분한다. 원본 설정은 보존한다.
4. 선택한 테스트가 실제 실행됐는지 확인한다. 가시성은 렌더된 화면, 소리는 실제 재생으로 검증한다. 재현 절차, 통과 수, 로그나 캡처, 생략한 경로를 남긴다.
