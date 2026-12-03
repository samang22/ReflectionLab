#include "Framework/RLLinearChamberComponent.h"

#include "Components/DecalComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLFixedTurret.h"
#include "Engine/DecalActor.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float MaxLaneLength = 3600.0f;
	constexpr float BossLaneHalfWidth = 145.0f;
	constexpr float BossBurstSpread = 110.0f;
	constexpr float BossMuzzleOffset = 105.0f;

	void ShowLane(ADecalActor* Warning, const AActor* Shooter, const FVector& Start,
		const FVector& Direction, float HalfWidth, double FloorZ)
	{
		if (!Warning || !Shooter) { return; }
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(CrossfireWarning), false, Shooter);
		FHitResult Surface;
		const FVector End = Start + Direction * MaxLaneLength;
		const bool bObstructed = Shooter->GetWorld()->LineTraceSingleByObjectType(Surface, Start, End,
			FCollisionObjectQueryParams(ECC_WorldStatic), Query);
		const float Length = bObstructed ? Surface.Distance : MaxLaneLength;
		const FVector Middle = Start + Direction * (Length * 0.5f);
		Warning->SetActorLocationAndRotation(FVector(Middle.X, Middle.Y, FloorZ + 4.0),
			FRotationMatrix::MakeFromXZ(FVector::DownVector, Direction).Rotator());
		UDecalComponent* Decal = Warning->GetDecal();
		Decal->DecalSize = FVector(45.0f, HalfWidth, Length * 0.5f);
		Decal->MarkRenderStateDirty();
		Warning->SetActorHiddenInGame(Length <= 0.0f);
	}

	FVector GetBossMuzzle(const ARLEnemyCharacter& Boss, const FVector& Direction)
	{
		return Boss.GetActorLocation() + Direction * BossMuzzleOffset;
	}
}

void URLLinearChamberComponent::BeginCrossfire(const FRLCoverCrossfireSettings& Settings, bool bApproach)
{
	StopCrossfire();
	Crossfire.Settings = Settings;
	Crossfire.Settings.WarningSeconds = FMath::Max(0.1f, Settings.WarningSeconds);
	Crossfire.Settings.RecoverySeconds = FMath::Max(0.1f, Settings.RecoverySeconds);
	Crossfire.Settings.BurstShotInterval = FMath::Max(0.05f, Settings.BurstShotInterval);
	Crossfire.Settings.BurstShotCount = FMath::Clamp(Settings.BurstShotCount, 1, 8);
	Crossfire.bApproach = bApproach;
	for (FName Tag : {FName(bApproach ? TEXT("CrossfireApproachTurretLeft") : TEXT("CrossfireBossTurretLeft")),
		FName(bApproach ? TEXT("CrossfireApproachTurretRight") : TEXT("CrossfireBossTurretRight"))})
	{
		Crossfire.Turrets.Add(Cast<ARLWallTurret>(FindMutableRoomMarker(Tag)));
	}
	if (bApproach)
	{
		Crossfire.Warnings.Add(Cast<ADecalActor>(FindMutableRoomMarker(TEXT("CrossfireApproachWarningLeft"))));
		Crossfire.Warnings.Add(Cast<ADecalActor>(FindMutableRoomMarker(TEXT("CrossfireApproachWarningRight"))));
	}
	else
	{
		Crossfire.Warnings.Add(Cast<ADecalActor>(FindMutableRoomMarker(TEXT("CrossfireBossWarning"))));
		if (auto* Boss = ActiveBoss.Get())
		{
			Boss->SetTutorialCombatControlled(true);
			Boss->SetTutorialMovementLocked(true);
		}
	}
	Crossfire.bActive = true;
	Crossfire.NextActionTime = GetWorld()->GetTimeSeconds() + (bApproach ? 0.65f : 0.9f);
	SetComponentTickEnabled(true);
}

void URLLinearChamberComponent::StopCrossfire()
{
	HideCrossfireWarnings();
	if (Crossfire.bActive && !Crossfire.bApproach)
	{
		auto* Boss = ActiveBoss.Get();
		if (auto* Movement = Boss ? Boss->FindComponentByClass<URLEnemyMovementComponent>() : nullptr)
		{
			Movement->SetFacingLocked(false);
		}
	}
	Crossfire = FCrossfireState();
}

void URLLinearChamberComponent::HideCrossfireWarnings()
{
	for (const auto& Warning : Crossfire.Warnings)
	{
		if (auto* Actor = Warning.Get()) { Actor->SetActorHiddenInGame(true); }
	}
}

void URLLinearChamberComponent::ShowCrossfireWarnings()
{
	if (Crossfire.bApproach)
	{
		for (int32 Index = 0; Index < Crossfire.Turrets.Num(); ++Index)
		{
			auto* Turret = Crossfire.Turrets[Index].Get();
			FTransform Muzzle;
			if (Turret && Turret->TryGetMuzzleTransform(Muzzle))
			{
				ShowLane(Crossfire.Warnings[Index].Get(), Turret, Muzzle.GetLocation(),
					Muzzle.GetRotation().GetForwardVector(), 48.0f, Origin.Z);
			}
		}
		return;
	}

	auto* Boss = ActiveBoss.Get();
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bAimRight = Player && Player->GetActorLocation().Y >= Origin.Y;
	const FVector Target = GetSpawnTransform(bAimRight ? TEXT("CrossfireAimRight") : TEXT("CrossfireAimLeft")).GetLocation();
	Crossfire.Aim = (Target - Boss->GetActorLocation()).GetSafeNormal2D();
	Boss->SetActorRotation(Crossfire.Aim.Rotation());
	if (auto* Movement = Boss->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetFacingLocked(true);
	}
	ShowLane(Crossfire.Warnings[0].Get(), Boss, GetBossMuzzle(*Boss, Crossfire.Aim),
		Crossfire.Aim, BossLaneHalfWidth, Origin.Z);
}

void URLLinearChamberComponent::FireCrossfireBurstShot()
{
	auto* Boss = ActiveBoss.Get();
	const int32 ShotCount = Crossfire.Settings.BurstShotCount;
	const float Alpha = ShotCount > 1 ? static_cast<float>(Crossfire.ShotsFired) / (ShotCount - 1) : 0.5f;
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Crossfire.Aim);
	const FVector Spawn = GetBossMuzzle(*Boss, Crossfire.Aim) + Across * FMath::Lerp(-BossBurstSpread, BossBurstSpread, Alpha);
	FireShot(Spawn - Origin, Crossfire.Aim, true);
	if (NormalShot && NormalShot->LaunchSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, NormalShot->LaunchSound, Spawn,
			NormalShot->LaunchSoundVolume, NormalShot->LaunchSoundPitch);
	}
	++Crossfire.ShotsFired;
}

void URLLinearChamberComponent::UpdateCrossfire()
{
	if (!Crossfire.bActive) { return; }
	if (!Crossfire.bApproach)
	{
		const auto* Boss = ActiveBoss.Get();
		if (!Boss || !Boss->IsPoolActive()) { StopCrossfire(); return; }
		if (Boss->IsSpawning()) { return; }
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < Crossfire.NextActionTime) { return; }
	if (!Crossfire.bWarning && Crossfire.ShotsFired == 0)
	{
		ShowCrossfireWarnings();
		Crossfire.bWarning = true;
		Crossfire.NextActionTime = Now + Crossfire.Settings.WarningSeconds;
		return;
	}
	if (Crossfire.bWarning)
	{
		HideCrossfireWarnings();
		Crossfire.bWarning = false;
		if (Crossfire.bApproach)
		{
			for (const auto& Turret : Crossfire.Turrets)
			{
				if (auto* Actor = Turret.Get()) { Actor->FireManualVolley(NormalShot); }
			}
			Crossfire.NextActionTime = Now + Crossfire.Settings.RecoverySeconds;
			return;
		}
		// Supply a return on the opposite flank during the boss's locked burst.
		if (auto* Turret = Crossfire.Turrets[Crossfire.Aim.Y >= 0.0f ? 0 : 1].Get())
		{
			Turret->FireManualVolley(NormalShot);
		}
	}
	FireCrossfireBurstShot();
	if (Crossfire.ShotsFired < Crossfire.Settings.BurstShotCount)
	{
		Crossfire.NextActionTime = Now + Crossfire.Settings.BurstShotInterval;
		return;
	}
	if (auto* Movement = ActiveBoss->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetFacingLocked(false);
	}
	Crossfire.ShotsFired = 0;
	Crossfire.NextActionTime = Now + Crossfire.Settings.RecoverySeconds;
}
