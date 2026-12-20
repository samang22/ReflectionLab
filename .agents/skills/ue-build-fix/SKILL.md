---
name: ue-build-fix
description: ReflectionLab의 UBT, UHT, C++ 컴파일, 링크 또는 Live Coding 빌드 실패를 진단하고 복구할 때 사용한다.
---

# 최초 실패 지점 찾기

저장소 루트를 기준으로 작업한다.

1. ReflectionLab.uproject의 EngineAssociation과 사용 중인 엔진, 대상, 구성을 맞춘다. 에디터 대상은 Scripts/Tests/RunLab.ps1 -Mode Build 로 확인한다. 원래 실패 대상이 다르면 원래 명령도 재현한다.
2. 터미널 및 $env:LOCALAPPDATA/UnrealBuildTool/Log.txt의 첫 원인부터 본다. UHT는 generated.h와 반사 선언, 컴파일은 실제 포함 헤더, 링크는 정의와 ReflectionLab.Build.cs를 확인한다.
3. UnrealEd는 에디터 전용 의존성이다. Live Coding 잠금과 소스 오류를 구분한다. 저장되지 않은 내용이나 PIE가 있는 에디터를 강제 종료하지 않는다. 생성 헤더를 직접 고치지 않는다.
4. 같은 대상과 구성의 종료 코드 및 최신 로그를 대조한다. 연결된 기능 테스트 결과, 남은 경고와 잠금 때문에 실행하지 못한 단계까지 구분한다.
