# Reflection Lab · VERA 본편 대사와 이벤트

영어는 방송 원문, 한국어는 게임 자막이다. 50개 중 첫 플레이에서 권하는 분량은 라운드마다 5~7개다. 실제 개수는 플레이와 방송 중복 여부에 따라 달라진다. 이벤트는 [캠페인 방송 컴포넌트](../Source/ReflectionLab/Private/Framework/RLCampaignVera.cpp)와 개별 전투 코드에서 발생한다.

## 첫 플레이에서 들려주고 싶은 흐름

이 문서의 R01·R02·R03은 대사 키와 맵 식별자다. HUD의 실험 번호는 각각 1·4·2다. 재도전과 공통 사망 반응은 진행 순서를 따르고, 기믹 안내와 보스별 승리 대사는 전투 종류를 따른다.

- **실험 1**　충격을 기록한다 → 비상 연락처를 임시로 채운다 → 부품을 겨냥하게 한다 → 부상 건수나 대여품을 확인한다. 아직은 친절한 시설 직원이다.
- **실험 2**　랠리와 고리의 차이를 짚는다 → 재경기를 알린다 → 보스의 배리어를 공략하게 한다 → 마지막 승부 직전 한마디만 한다 → 출구에서 다시 연락처를 묻는다. 앞에서 임의로 적은 번호를 이번에는 남겨도 되냐고 묻는다.
- **실험 4**　방패를 설명한다 → 의도적인 도탄에 놀란다 → 내일 날짜의 통지서를 받는다 → 벽의 색을 경고한다 → 유리 파손 책임을 맡는다. 이상한 기록은 딱 한 번 읽고 더 설명하지 않는다.

기록이 미래를 예측했는지, 단순한 행정 오류인지, 실험실이 결과를 미리 정했는지는 열어 둔다. 비상 연락처는 서사상의 소재다. 실제 개인정보나 연락처는 수집하지 않는다.

## 재생 기준

- 기본 방송은 첫 경험 위주다. 재도전 시 도입과 공략에 성공한 단계의 설명은 반복하지 않는다. 재도전 한 번에 반응은 한 줄만 고른다.
- 같은 사건의 기본·대체·숙련 반응은 하나만 고른다. 방마다 농담은 최대 한 번. 보스 첫 시도는 해당 라운드에서의 보스 사망 횟수로 판단한다.
- 비상 연락처 ①이 재생되기 시작한 경우에만 ②와 ③을 쓴다. ①을 못 들었으면 각각 대체 행을 쓴다. ②를 못 들었어도 ③은 이해할 수 있다. 출구 방송은 채널이 비기를 최대 7초간 기다린다. 그 전에 다음 라운드로 넘어가면 대기를 취소한다.
- 집중 랠리 중에는 일반 방송을 새로 시작하지 않는다. 레이저와 돌진은 경고음과 겹치지 않게 발화 시점을 잡되, 이미 시작한 방송은 이어진다. 힌트가 이미 늦었다면 다음 안전한 시점으로 넘기거나 버린다. 보스 랠리 실패 직후의 응징 경고는 예고 시작과 동시에 요청한다. 콜백 타이밍과 진행 속도에 따라 말이 끝나기 전에 사격이 시작될 수 있다.
- 음성 연기는 기존 구내방송 톤을 유지한다. 1라운드의 보고체가 과부하전에서 해요체로 바뀐다. 당황은 끊긴 질문과 짧은 문장으로 표현한다.

[영문·한국어 행 데이터](VERA_R01_R03.json) · [현행 전투 규칙](GAMEPLAY_SYSTEMS.md) · [기존 음성 작업 절차](AssetAutomation.md)

아래 R01~03 Clean/Clear 6행은 보관용이다. 현재 보스 처치 방송은 [승리 조건](GAMEPLAY_SYSTEMS.md#본편-vera-방송)과 [별도 27행](VERA_Clear.json)을 사용한다.

JSON은 본편 50행의 스냅샷이다. 게임은 BP_RLGameMode의 Campaign Dialogue에 연결된 DT_Vera를 사용한다. 기존 대사와 Voice가 빠진 JSON으로 표 전체를 교체하지 않는다. Priority는 도움 30, 기본 20, 재도전 15, 반응 10이다. 같은 게임 모드에서 재생에 성공한 행은 다시 요청하지 않는다. 새 월드에서도 게임 인스턴스의 RepeatCooldown이 적용된다. 연락처 분기는 ① 재생 시작 여부를 사용한다. 대사를 모두 들었는지나 영구 저장 여부를 검사하지 않는다.

## R01 · 폭발탄과 부위 파괴

| 행 키 | 구분 | 주요 조건 | 한국어 자막 | 영어 방송 |
| --- | --- | --- | --- | --- |
| R01Intake | 기본 | 첫 진입 · 사격 시작 전 | 실험 1. 모든 충격을 기록합니다. 당신이 받는 충격도 포함됩니다. | Experiment one. All impacts will be recorded. Including yours. |
| R01Knock | 도움 | 일반 사수만 남고 한동안 탄이 없을 때 | 사수의 배리어를 두드려 보세요. 응답은 의무입니다. | Tap a shooter's barrier. They're required to respond. |
| R01Reply | 반응 | 도움 없이 처음 배리어 반격을 유도하고 패리 성공 | 좋습니다. 보통은 서면으로 요청해야 하거든요. | Good. That usually takes a written request. |
| R01Contact | 기본 | 첫 전투 후 복도 · 비상 연락처 ① | 비상 연락처가 비어 있어요. 일단 제 내선을 적어 뒀습니다. | Your emergency contact was blank. I've put down my extension for now. |
| R01Rush | 반응 | 돌진병을 피해서 벽에 충돌시켰을 때 | 벽은 충격 시험을 통과했습니다. | The wall passed its impact test. |
| R01Floor | 반응 | 첫 폭발 그을음이 바닥에 남고 전투가 끝났을 때 | 바닥에 저 자국, 제 예산으로 지워야 합니다. | That mark on the floor will be coming out of my budget. |
| R01Wall | 도움 | 가벽이 남은 채 폭발탄을 거듭 놓친 경우 | 금이 간 곳이 보이시죠? 폭발탄은 거기로 보내세요. | See the cracks? That's where the bomb goes. |
| R01WallClean | 반응 | 첫 폭발탄으로 가벽 파괴 | 문을 하나 내셨다고 시설팀에 전하겠습니다. | I'll let maintenance know you've installed a door. |
| R01Boss | 기본 | 보스 진입 복도 | 폭발탄은 본체 양옆의 네 부품으로 돌려보내세요. 순서는 자유입니다. | Return its bombs to the four units on either side. Start with any one. |
| R01Stagger | 도움 | 첫 부위 파괴 직후 | 배리어 해제. 방망이 차례입니다. | Barrier down. Use the bat. |
| R01Laser | 도움 | 파괴된 부위의 첫 레이저 예고 전에 여유가 있을 때 | 부서진 부품에도 전원이 들어옵니다. 바닥을 보세요. | The broken parts still have power. Watch the floor. |
| R01Repair | 도움 | 첫 그로기에 직접 공격을 못 하고 부품이 복구됐을 때 | 자동으로 수리됩니다. 다시 칠 기회가 올 거예요. | It repairs itself. You'll get another swing. |
| R01Retry | 재도전 | 보스 재도전 · 같은 폭발에 두 번 이상 사망 | 폭발탄 성능은 확인했습니다. 이번엔 방망이를 시험해 보죠. | We've established that the bombs work. Let's test the bat. |
| R01Clean | 반응 | 보스 첫 시도 무피격 처치 · 일반 완료 대체 | 부상 건수 0건이요? 잠시만요. 여긴 0이 안 들어가는데. | No injuries? Wait, this field won't accept zero. |
| R01Clear | 기본 | 보스 처치 후 출구 개방 | 실험 종료. 방망이는 챙겨 가세요. 대여품입니다. | Experiment complete. Please take the bat. It's on loan. |

## R02 · 반사벽과 방패

| 행 키 | 구분 | 재생 후보 | 한국어 자막 | 영어 방송 |
| --- | --- | --- | --- | --- |
| R02Entry | 기본 | 첫 진입 · 방패병이 보이는 시점 | 실험 4. 방패는 당신을 따라 돌아갑니다. 벽은 그대로고요. | Experiment four. The shields will follow you. The walls won't. |
| R02Front | 도움 | 같은 방패 정면에 두 번 연속 막힘 | 시선은 잘 끌었어요. 이제 뒤쪽 벽을 노려 보세요. | You've got its attention, now try the wall behind it. |
| R02Bank | 반응 | 첫 유효 도탄으로 방패병 후방 명중 | 아. 벽을 노리신 거였군요. | Oh. You were aiming at the wall. |
| R02Sniper | 도움 | 두 번째 방 진입 전 · 저격병이 배치된 경우 | 저격병의 시선을 보세요. 그쪽 벽에서 탄이 튕겨 나옵니다. | Watch where the sniper looks. That's where the shot will bounce. |
| R02Precision | 도움 | 도탄을 연속으로 빗맞히고 정밀 조준 미사용 | 패리할 때 좌클릭을 유지하세요. 각도를 한번 보시죠. | Hold the left mouse button as you parry. Take a look at the angle. |
| R02Notice | 기본 | 두 번째 방 클리어 후 복도 · 비상 연락처 ③ | 방금 당신의 사망 통지서가 왔습니다. 날짜가 내일이네요. | Your death notice just came through. It's dated tomorrow. |
| R02NoticeAlt | 기본 | ①을 듣지 않은 경우 복도 대체 | 다음 방은 관찰 중입니다. 빈 의자들은 신경 쓰지 마세요. | The next room is under observation. Please ignore the empty chairs. |
| R02Possession | 기본 | 보스가 반사벽을 처음 점유할 때 | 빨간 벽에서 튕겨 나온 탄은 전부 적탄입니다. | Red wall. Anything that comes off it is hostile. |
| R02Reclaim | 반응 | 첫 탈환 후 보스가 다른 벽을 점유할 때 | 되찾았어요. 저쪽도 다른 벽을 가져갔군요. | You got it back. It's taken another one. |
| R02Shield | 도움 | 첫 투척 방패를 놓친 뒤 다음 투척 전 | 다음에 방패를 던지면 그대로 돌려주세요. | Next time it throws the shield, send it right back. |
| R02Return | 반응 | 패리한 투척 방패로 그로기 유발 | 저건 그냥 들고 있는 편이 나았겠네요. | It really should have held on to that. |
| R02Double | 반응 | 두 번 튕긴 탄으로 그로기 유발 | 두 번이나요? 방금 그거 다시 봐야겠는데요. | Twice? I need to see that again. |
| R02Retry | 재도전 | 보스 재도전 · 점유된 벽에서 돌아온 탄에 사망 | 당신이 친 탄이 맞습니다. 잠깐은요. | That was your shot, briefly. |
| R02Clean | 반응 | 보스 첫 시도 처치 · 일반 완료 대체 | 끈기에 관한 연설을 준비해 뒀는데요. | I had a whole speech about perseverance. |
| R02Clear | 기본 | 보스 처치 후 출구 개방 | 먼저 가세요. 유리 얘기는 제가 알아서 할게요. | You may proceed. I'll stay here and explain the glass. |

## R03 · 과부하와 랠리

| 행 키 | 구분 | 재생 후보 | 한국어 자막 | 영어 방송 |
| --- | --- | --- | --- | --- |
| R03Entry | 기본 | 첫 과부하병 등장 전 | 실험 2. 이번 상대는 받아칩니다. 같은 탄을 계속 돌려보내세요. | Experiment two. This one hits back. Keep sending the same ball back to it. |
| R03Hold | 도움 | 과부하탄을 오래 잡아 반동을 겪은 직후 | 짧게 누르세요. 그 탄은 붙잡고 있으면 밀려나요. | Just tap. Hold that one and it'll knock you back. |
| R03Miss | 도움 | 첫 랠리탄이 연속으로 빗나가 집중 진입에 실패 | 처음에 탄을 보낸 상대에게 돌려주세요. | Send it back to the one who served it. |
| R03FirstWin | 반응 | 첫 과부하병 폭사 후 탄막이 잦아들었을 때 | 쟤가 지는 건 저도 처음 봐요. | That was my first time seeing one lose. |
| R03Ring | 기본 | 첫 방에서 다음 방으로 이동 중 | 분홍 고리는 굴러서 넘으세요. 바로 다음 탄이 옵니다. | Roll through the pink ring and be ready for the return. |
| R03Feint | 도움 | 지연 강타에 두 번 실패한 뒤 다음 시도 전 | 탄을 보세요. 먼저 휘두르게 하려는 거예요. | Watch the ball. It's trying to get you to swing early. |
| R03Transfer | 반응 | 전이 파동이 살아 있는 사수에게 도달 | 보셨어요? 전하가 옮겨 갈 곳을 찾았네요. | See that? The charge found somewhere else to go. |
| R03Succession | 기본 | 같은 방에서 3웨이브 증원 시작 | 잠깐만요. 저쪽에서 한 판 더 하재요. | Stay here. They want a rematch. |
| R03Heir | 반응 | 두 번째 후계자 등장 · 첫 서브 전 여유가 있을 때 | 쟤는 안 뽑히려고 바쁜 척까지 했는데. | That one was trying very hard to look busy. |
| R03Boss | 기본 | 보스방 진입 직전 | 반사탄으로 배리어를 계속 맞히세요. 그래야 랠리가 시작돼요. | Hit the barrier with reflected shots to start a rally. |
| R03Pull | 반응 | 인력장 종료 후 피격 없이 이탈 | 제 마이크까지 끌려갔어요. | Even my microphone moved. |
| R03Punish | 도움 | 보스 랠리 실패 직후 응징 사격 예고 | 움직여요. 아직 안 끝났어요. | Move. It's not finished. |
| R03Stagger | 도움 | 첫 보스 랠리 승리 · 배리어가 사라지는 순간 | 지금이에요. 붙으세요. | Now. Get in close. |
| R03Retry | 재도전 | 두 번째 사망부터 직전까지의 최저 보스 잔여 체력 기록 경신 | 녹화본을 봤어요. 매번 조금씩 가까워지고 있어요. | I checked the footage. You get a little closer every time. |
| R03RetryLate | 재도전 | 최종 랠리 실패 후 6초 이내 사망한 다음 재진입 · 일반 재도전 대체 | 마지막 고리를 넘고 나면 빛날 때까지 기다려요. 그때 쳐요. | After the last ring, wait for the flash. Then swing. |
| R03Final | 기본 | 최종 랠리 준비 전 · 첫 충전음이 나면 침묵 | 저 여기 있어요. | I'm still here. |
| R03Clean | 반응 | 보스 무피격 처치 · 일반 완료 대체 | 기록하는 걸 깜빡했어요. | I forgot to take notes. |
| R03Clear | 기본 | 보스 처치 후 · 후속 방송과 간격이 짧으면 생략 | 해냈네요. 혹시 제 마이크 계속 켜져 있었어요? | You did it. Was my microphone on the whole time? |
| R03Contact | 기본 | 출구 복도 · 비상 연락처 ② | 그 비상 연락처 말인데요. 제 번호, 그냥 둬도 될까요? | About your emergency contact. Can I leave my number there? |
| R03ContactAlt | 기본 | ① 미청취 또는 2라운드 직접 시작 · 출구 대체 | 누가 물으면 시간 재고 있었다고 해 주세요. 응원한 거 아니에요. | If anyone asks, I was timing you. I wasn't cheering. |
