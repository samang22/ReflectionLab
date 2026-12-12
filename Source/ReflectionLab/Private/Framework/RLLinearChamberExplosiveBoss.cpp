#include "Framework/RLLinearChamberComponent.h"

#include "Combat/RLExpandingRingAttack.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/RLFixedTurret.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/RLHealthComponent.h"

namespace
{
	constexpr float FirstBombDelay = 0.2f;
	constexpr float BombInterval = 1.8f;
	constexpr float BombLaneSpeed = 820.0f;
	constexpr float FirstBossRingDelay = 4.0f;
	constexpr float BossRingInterval = 8.0f;
	constexpr float PartShotInterval = 0.85f;
	constexpr float WarningDuration = 0.22f;
	constexpr float CoreExposureDuration = 6.0f;
	constexpr float PartRestoreDelay = 9.0f;
	constexpr float BatStrikeDamage = 2.0f;
	constexpr float CoreExposureDamageFraction = 0.25f;
}

void URLLinearChamberComponent::SetupExplosiveBoss()
{
	auto* Boss = ActiveBoss.Get();
	if (!Boss) { return; }
	if (auto* Movement = Boss->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetFacingLocked(true);
	}
	// Pool activation can turn the enemy toward the player before the encounter is configured.
	Boss->SetActorRotation(GetSpawnTransform(TEXT("BossSpawnPoint")).GetRotation());

	NextExplosiveVolley = FirstBombDelay;
	NextExplosiveBossRing = FirstBossRingDelay;
	NextPartVolley = 1.1f;
	NextPartIndex = 0;

	if (const AActor* Source = FindRoomMarker(TEXT("TurretSpawnPoint")))
	{
		const FTransform Transform(Source->GetActorRotation(), Source->GetActorLocation());
		EncounterTurret = GetWorld()->SpawnActor<ARLWallTurret>(
			WallTurretClass ? WallTurretClass.Get() : ARLWallTurret::StaticClass(), Transform);
		if (EncounterTurret) { EncounterTurret->SetTurretEnabled(false); }
	}

	if (!EncounterTurret || !ExplosiveShot) { return; }
	const auto* Presentation = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>();
	TInlineComponentArray<UChildActorComponent*> PartMounts(Boss);
	PartMounts.Sort([](const UChildActorComponent& A, const UChildActorComponent& B)
	{
		return A.GetFName().LexicalLess(B.GetFName());
	});
	for (const UChildActorComponent* Mount : PartMounts)
	{
		auto* Part = Cast<ARLExplosiveBossPart>(Mount->GetChildActor());
		if (!Part) { continue; }
		Part->SetOwner(Boss);
		Part->SetEncounterActive(true);
		Part->OnBroken.AddUObject(this, &ThisClass::HandleExplosivePartBroken, Part);
		ExplosiveParts.Add(Part);
	}
	if (!ExplosiveParts.IsEmpty())
	{
		if (auto* Shield = Boss->FindComponentByClass<URLEnemyShieldComponent>())
		{
			Shield->SetFadeInSeconds(Presentation ? Presentation->GetShieldFadeInSeconds() : 0.0f);
		}
		Boss->SetTutorialInvulnerable(true);
		Boss->SetShieldEmitter(true);
		Boss->SetRequiresBatHit(true);
	}
}

void URLLinearChamberComponent::HandleExplosivePartBroken(ARLExplosiveBossPart* Part)
{
	DestroyedParts.Add({Part, Elapsed + PartRestoreDelay});
	ExplosiveBossExposedUntil = Elapsed + CoreExposureDuration;
	SetExplosiveBossExposed(true);
	WarningPart.Reset();
	if (Cue) { Cue->SetActorHiddenInGame(true); }
}

void URLLinearChamberComponent::SetExplosiveBossExposed(bool bExposed)
{
	if (bExplosiveBossExposed == bExposed) { return; }
	bExplosiveBossExposed = bExposed;
	if (EncounterTurret) { EncounterTurret->SetManualWarning(false); }
	ExplosiveBossDamageRemaining = 0.0f;
	if (auto* Boss = ActiveBoss.Get())
	{
		Boss->SetShieldEmitter(!bExposed);
		Boss->SetTutorialInvulnerable(!bExposed);
		if (bExposed)
		{
			const auto* Health = Boss->FindComponentByClass<URLHealthComponent>();
			check(Health);
			ExplosiveBossDamageRemaining = Health->GetMaxHealth() * CoreExposureDamageFraction;
		}
		if (auto* Presentation = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>())
		{
			if (bExposed) { Presentation->StartStagger(); }
			else { Presentation->StopStagger(); }
		}
	}
	if (!bExposed)
	{
		ExplosiveBossExposedUntil = 0.0f;
		NextExplosiveVolley = Elapsed + FirstBombDelay;
		NextExplosiveBossRing = Elapsed + FirstBossRingDelay;
		NextPartVolley = Elapsed + PartShotInterval;
	}
}

void URLLinearChamberComponent::UpdateDestroyedParts(const APawn* Player)
{
	FBox PlayerBounds(ForceInit);
	if (Player)
	{
		float Radius;
		float HalfHeight;
		Player->GetSimpleCollisionCylinder(Radius, HalfHeight);
		PlayerBounds = FBox::BuildAABB(Player->GetActorLocation(), FVector(Radius, Radius, HalfHeight));
	}

	for (int32 Index = DestroyedParts.Num() - 1; Index >= 0; --Index)
	{
		FDestroyedPart& State = DestroyedParts[Index];
		auto* Part = State.Part.Get();
		if (!Part)
		{
			DestroyedParts.RemoveAtSwap(Index);
			continue;
		}
		if (Elapsed >= State.RestoreTime && (!Player || !PlayerBounds.Intersect(Part->GetCollisionComponent()->Bounds.GetBox())))
		{
			Part->RestoreHealth();
			DestroyedParts.RemoveAtSwap(Index);
		}
	}
}

bool URLLinearChamberComponent::TryStrikeExplosiveBoss(APawn* Player, FHitResult* OutHit)
{
	auto* Boss = ActiveBoss.Get();
	if (!bExplosiveBossExposed || ExplosiveBossDamageRemaining <= 0.0f ||
		!Boss || !IsValid(Player) || !Player->IsPlayerControlled()) { return false; }

	FHitResult Hit;
	if (!Boss->TryGetBatHit(*Player, Hit)) { return false; }
	const float AppliedDamage = Boss->TakeBatHit(FMath::Min(BatStrikeDamage, ExplosiveBossDamageRemaining), Player);
	if (AppliedDamage <= 0.0f) { return false; }
	if (OutHit) { *OutHit = Hit; }
	if (bExplosiveBossExposed && ActiveBoss.Get() == Boss)
	{
		ExplosiveBossDamageRemaining = FMath::Max(0.0f, ExplosiveBossDamageRemaining - AppliedDamage);
		if (ExplosiveBossDamageRemaining <= 0.0f)
		{
			SetExplosiveBossExposed(false);
		}
	}
	return true;
}

void URLLinearChamberComponent::ClearExplosiveBoss()
{
	if (auto* Boss = ActiveBoss.Get())
	{
		if (auto* Presentation = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>())
		{
			Presentation->StopStagger();
		}
		if (!ExplosiveParts.IsEmpty())
		{
			Boss->SetShieldEmitter(false);
			Boss->SetTutorialInvulnerable(false);
			Boss->SetRequiresBatHit(false);
		}
	}
	for (ARLExplosiveBossPart* Part : ExplosiveParts)
	{
		if (IsValid(Part))
		{
			Part->OnBroken.RemoveAll(this);
			Part->SetEncounterActive(false);
		}
	}
	ExplosiveParts.Reset();
	DestroyedParts.Reset();
	bExplosiveBossExposed = false;
	ExplosiveBossExposedUntil = 0.0f;
	ExplosiveBossDamageRemaining = 0.0f;
	WarningPart.Reset();
}

void URLLinearChamberComponent::UpdateExplosiveBoss()
{
	const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	UpdateDestroyedParts(Player);
	if (bExplosiveBossExposed)
	{
		const bool bHasRestoredOrIntactPart = ExplosiveParts.ContainsByPredicate([](const ARLExplosiveBossPart* Part)
		{
			return IsValid(Part) && Part->GetRemainingHealth() > 0;
		});
		if (Elapsed < ExplosiveBossExposedUntil || !bHasRestoredOrIntactPart) { return; }
		SetExplosiveBossExposed(false);
	}
	if (!Player) { return; }

	if (Elapsed >= NextExplosiveBossRing)
	{
		if (auto* Ring = ActiveBoss->PrepareScriptedRingAttack()) { Ring->StartAttack(); }
		NextExplosiveBossRing = Elapsed + BossRingInterval;
	}
	if (EncounterTurret && Elapsed >= NextExplosiveVolley - 0.2f) { EncounterTurret->SetManualWarning(true); }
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
					const auto* Presentation = ActiveBoss->FindComponentByClass<URLExplosiveBossPresentationComponent>();
					if (auto* Material = Presentation ? Presentation->GetPartWarningMaterial() : nullptr)
					{
						Cue = AddPanel(CueLocation - Origin, FVector(30, 90, 6), false, Material);
					}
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
	if (!ExplosiveParts.IsEmpty()) { NextPartIndex = (NextPartIndex + 1) % ExplosiveParts.Num(); }
	NextPartVolley = Elapsed + PartShotInterval;
}
