---
name: ue-asset-workflow
description: ReflectionLab에서 DataAsset, BP, 레벨, 머티리얼, Niagara 등 에디터 자산을 생성·수정하거나 연결 상태를 검증할 때 사용한다.
---

# 에셋 변경과 재로드 검증

저장소 루트를 기준으로 작업한다.

1. 현재 맵·PIE 상태, 더티 패키지, 대상 경로, 실제 참조하는 BP와 인스턴스를 확인한다. 일반 편집은 UE MCP 전용 도구를 우선한다.
2. 지원되는 DataAsset 변경은 Docs/AssetAutomation.md에 따라 RLAssetToolset의 read_property → preview → 변경 경로와 값 검토 → apply → verify 순으로 처리한다. 충돌 시 계획을 다시 만든다.
3. Map·Set·번역 Text와 BP 기본 객체에는 위 공통 도구를 사용하지 않는다. 필요한 경우 Scripts/Editor의 기존 스크립트를 검토한다. 대상 외 저장과 강제 재로드를 피한다.
4. 대상만 저장하고 컴파일, 안전한 재로드 후 값과 참조, PIE 표시 결과를 나눈다. 복구 시 해당 계획의 rollback 후 원래 값과 참조를 확인한다.
