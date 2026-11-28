#include "Framework/RLLinearChamberComponent.h"

#include "Combat/RLBreakableWall.h"
#include "Components/StaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLFixedTurret.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float FirstBombDelay = 0.2f;
	constexpr float BombInterval = 1.8f;
	constexpr float BombLaneSpeed = 820.0f;
	constexpr float PartShotInterval = 0.85f;
	constexpr float WarningDuration = 0.22f;
}

void URLLinearChamberComponent::SetupExplosiveBoss()
{
	NextExplosiveVolley = FirstBombDelay;
	NextPartVolley = 1.1f;
	NextPartIndex = 0;

	if (const AActor* Source = FindRoomMarker(TEXT("TurretSpawnPoint")))
	{
		const FTransform Transform(Source->GetActorRotation(), Source->GetActorLocation());
		EncounterTurret = GetWorld()->SpawnActor<ARLWallTurret>(ARLWallTurret::StaticClass(), Transform);
		if (EncounterTurret) { EncounterTurret->SetTurretEnabled(false); }
	}

	const ULevel* Room = GetActiveLevel();
	if (!Room || !EncounterTurret || !ExplosiveShot) { return; }
	auto* Material = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/ReflectionLab/Art/Materials/World/M_LabFrame.M_LabFrame"));
	for (const AActor* Marker : Room->Actors)
	{
		if (!IsValid(Marker) || !Marker->ActorHasTag(TEXT("ExplosiveBossPart"))) { continue; }
		auto* Part = GetWorld()->SpawnActor<ARLBreakableWall>(ARLBreakableWall::StaticClass(),
			Marker->GetActorTransform());
		if (!Part) { continue; }
		Part->SetRequiresExplosion(true);
		Part->OnBroken.AddUObject(this, &ThisClass::HandleExplosivePartBroken);
		ExplosiveParts.Add(Part);
		if (Material)
		{
			if (auto* Tint = Part->GetWallMesh()->CreateDynamicMaterialInstance(0, Material))
			{
				Tint->SetVectorParameterValue(TEXT("SurfaceColor"), FLinearColor(0.62f, 0.035f, 0.025f));
			}
		}
	}
	ExplosiveParts.Sort([](const ARLBreakableWall& First, const ARLBreakableWall& Second)
	{
		return First.GetActorLocation().Y < Second.GetActorLocation().Y;
	});
	if (!ExplosiveParts.IsEmpty())
	{
		ActiveBoss->SetTutorialInvulnerable(true);
		ActiveBoss->SetShieldEmitter(true);
	}
}

void URLLinearChamberComponent::HandleExplosivePartBroken()
{
	for (const auto& Part : ExplosiveParts)
	{
		if (IsValid(Part) && Part->GetRemainingHealth() > 0) { return; }
	}
	if (auto* Boss = ActiveBoss.Get())
	{
		Boss->SetShieldEmitter(false);
		Boss->SetTutorialInvulnerable(false);
	}
}

void URLLinearChamberComponent::ClearExplosiveBoss()
{
	if (!ExplosiveParts.IsEmpty())
	{
		if (auto* Boss = ActiveBoss.Get())
		{
			Boss->SetShieldEmitter(false);
			Boss->SetTutorialInvulnerable(false);
		}
	}
	for (ARLBreakableWall* Part : ExplosiveParts)
	{
		if (IsValid(Part)) { Part->Destroy(); }
	}
	ExplosiveParts.Reset();
	WarningPart.Reset();
}

void URLLinearChamberComponent::UpdateExplosiveBoss()
{
	auto* Boss = ActiveBoss.Get();
	const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Boss || !Player) { return; }

	if (Elapsed >= NextExplosiveVolley)
	{
		if (EncounterTurret) { EncounterTurret->FireManualVolley(ExplosiveShot, BombLaneSpeed); }
		NextExplosiveVolley = Elapsed + BombInterval;
	}
	if (WarningPart.IsValid() && WarningPart->GetRemainingHealth() <= 0)
	{
		WarningPart.Reset();
		if (Cue) { Cue->SetActorHiddenInGame(true); }
	}
	if (!WarningPart.IsValid() && Elapsed >= NextPartVolley - WarningDuration)
	{
		const int32 Count = ExplosiveParts.Num();
		if (Count > 0)
		{
			const int32 Order = NextPartIndex;
			auto* Part = ExplosiveParts[Order % 2 == 0 ? Order / 2 : Count - 1 - Order / 2].Get();
			if (IsValid(Part) && Part->GetRemainingHealth() > 0)
			{
				WarningPart = Part;
				const FVector CueLocation = Part->GetActorLocation() + FVector(0, 0, 210);
				if (!Cue)
				{
					auto* Material = LoadObject<UMaterialInterface>(nullptr,
						TEXT("/Game/ReflectionLab/Art/Materials/Projectiles/MI_Projectile_Hostile.MI_Projectile_Hostile"));
					Cue = AddPanel(CueLocation - Origin, FVector(30, 90, 6), false, Material);
					if (Cue) { EncounterPanels.Add(Cue); }
				}
				if (Cue)
				{
					Cue->SetActorLocation(CueLocation);
					Cue->SetActorHiddenInGame(false);
				}
				NextPartVolley = FMath::Max(NextPartVolley, Elapsed + WarningDuration);
			}
		}
	}
	if (Elapsed < NextPartVolley) { return; }
	if (auto* Part = WarningPart.Get())
	{
		const FVector Center = Part->GetActorLocation() + FVector(0, 0, 105);
		const FVector Direction = (Player->GetActorLocation() - Center).GetSafeNormal2D();
		if (!Direction.IsNearlyZero())
		{
			FireShot(Center + Direction * 150.0f - Origin, Direction, true);
		}
		WarningPart.Reset();
		if (Cue) { Cue->SetActorHiddenInGame(true); }
	}
	else if (!ExplosiveParts.ContainsByPredicate([](const ARLBreakableWall* Part)
	{
		return IsValid(Part) && Part->GetRemainingHealth() > 0;
	}))
	{
		Boss->SetActorRotation((Player->GetActorLocation() - Boss->GetActorLocation()).GetSafeNormal2D().Rotation());
		Boss->FireTutorialProjectile(NormalShot);
	}
	if (!ExplosiveParts.IsEmpty()) { NextPartIndex = (NextPartIndex + 1) % ExplosiveParts.Num(); }
	NextPartVolley = Elapsed + PartShotInterval;
}
