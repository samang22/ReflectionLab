#include "Framework/RLCampaignVera.h"
#include "Combat/RLProjectile.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLLinearChamberComponent.h"

void URLCampaignVera::CheckKnock(ARLGameModeBase& Mode)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextKnockCheck) { return; }
	NextKnockCheck = Now + .4;

	// Only inspect incoming shots in a quiet cleanup with one or two shielded shooters left.
	const auto* Room = Mode.FindComponentByClass<URLLinearChamberComponent>();
	if (!Room)
	{
		QuietSince = -1.;
		return;
	}
	int32 Eligible = 0;
	for (const auto& Entry : Room->GetApproachEnemies())
	{
		const auto* Enemy = Entry.Get();
		if (!Enemy || !Enemy->IsPoolActive()) { continue; }
		const auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
		if (!Attack || !Attack->CanProvokeBatCounter() || ++Eligible > 2)
		{
			QuietSince = -1.;
			return;
		}
	}
	if (Eligible == 0)
	{
		QuietSince = -1.;
		return;
	}
	for (TActorIterator<ARLProjectile> It(GetWorld()); It; ++It)
	{
		if (It->IsPoolActive() && !It->IsReflected() && !It->IsFadingOut())
		{
			QuietSince = -1.;
			return;
		}
	}
	if (QuietSince < 0.) { QuietSince = Now; }
	if (Now - QuietSince >= 1.2)
	{
		QuietSince = -1.;
		Cue(this, TEXT("R01Knock"));
	}
}
