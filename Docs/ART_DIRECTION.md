# 실험실의 화면과 소리

냉정하게 실험을 반복하는 가상 시험 시설이다. 밝은 외장 패널, 어두운 설비 틈, 실험체 식별 번호와 관절형 충돌 시험 더미가 기계적인 질서를 만든다. 전투를 읽는 순서는 다가오는 탄과 공격 경계, 플레이어와 목표, 장식 순으로 둔다.

| 대상 | 유지할 단서 | 검토 장면 |
|---|---|---|
| 환경 | [바닥](../Content/ReflectionLab/Art/Materials/World/M_LabFloorPanels.uasset)과 [벽](../Content/ReflectionLab/Art/Materials/World/M_LabWallPanels.uasset)의 패널 구획, 절제된 금속 반사 | 실제 게임 카메라에서 밝은 반사광 위로 탄이 지나갈 때와 복도 진입 시 벽 겹침 |
| 일반 적 | [ImpactDummy](../Content/ReflectionLab/Art/Enemies/ImpactDummy)의 관절과 파편, 배리어 충전·파열 | 스폰 첫 프레임과 사망 직후 배경에 묻히는지, 동시 파괴 시 위험탄을 가리는지 |
| 공격과 패리 | 유색 테두리와 발광 코어, 매끈한 고리, 콤보에 따라 강해지는 방망이와 궤적 | 퍼펙트 패리 분산 중 정면탄과 적 탄의 진행 방향이 구분되는지 |
| 반사와 랠리 | 반투명 반사벽의 점유색, 보랏빛 랠리, [결투 조명](../Source/ReflectionLab/Private/Enemies/Components/RLRallyFocusComponent.cpp) | 벽 소유자가 바뀌는 순간, 전이가 도달한 사수와 후계자, 결투 종료 뒤 조명 복구 |
| 보스와 음향 | 그로기 별, 배리어 해제와 회복 구분, 전자식 파열음과 무거운 기계음 | 별이 사라지는 시점이 근접 피해 종료와 맞는지, 충전과 발사 및 점유와 탈환을 소리로 구별하는지 |

측정 장면은 같은 해상도·카메라·조명·게임 단계로 맞춘다. 정지는 실루엣과 대비를, 영상은 떨림·지연·타격 리듬을 검토한다. 참고 자료와 채택 범위는 [기록 양식](References/README.md)에 남긴다.
