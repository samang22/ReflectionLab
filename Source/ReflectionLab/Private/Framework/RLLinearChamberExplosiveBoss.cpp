#include "Framework/RLLinearChamberComponent.h"
#include "Framework/RLPlaytest.h"
#include "Framework/RLCampaignVera.h"

#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Enemies/RLExplosiveLaserLanes.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/RLHealthComponent.h"

namespace
{
	constexpr float FirstBombDelay = 0.2f;
	constexpr float BombInterval = 1.8f;
	constexpr float CoreBombSpeed = 820.0f;
	constexpr float FirstBossRingDelay = 4.0f;
	constexpr float BossRingInterval = 8.0f;
	constexpr float PartShotInterval = 0.85f;
	constexpr float WarningDuration = 0.22f;
	constexpr float CoreExposureDuration = 6.0f;
	constexpr float CoreRecoveryDuration = 0.8f;
	constexpr float PartRepairDelay = 30.f;
	constexpr float EmptyRackDelay = 5.f;
	constexpr float BatStrikeDamage = 2.0f;
	constexpr float CoreExposureDamageFraction = 0.25f;
}

void URLLinearChamberComponent::SetupExplosiveBoss()
{
	if (ReactorBreakup.IsValid()) { ReactorBreakup->Destroy(); }
	ReactorBreakup.Reset();
	auto* Boss = ActiveBoss.Get();
	if (!Boss) { return; }
	if (auto* Movement = Boss->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetFacingLocked(true);
	}
	// Pool activation can turn the enemy toward the player before the encounter is configured.
	Boss->SetActorRotation(GetSpawnTransform(TEXT("BossSpawnPoint")).GetRotation());

	bFirstPartBroken = false;
	MissedRepairIndex = INDEX_NONE;
	NextExplosiveVolley = FirstBombDelay;
	SpecialIndex = 0;
	LastSpecialPhase = 0;
	bReverseSweep = false;
	NextSpecial = FirstBossRingDelay - 0.65f;
	NextPartVolley = 1.1f;
	NextPartIndex = 0;

	if (!ExplosiveShot) { return; }
	LaserLanes = Cast<ARLExplosiveLaserLanes>(FindMutableRoomMarker(TEXT("BossLaserLanes")));
	auto* Presentation = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>();
	TInlineComponentArray<UChildActorComponent*> PartMounts(Boss);
	const FVector Across = Boss->GetActorRightVector();
	PartMounts.Sort([Across](const UChildActorComponent& A, const UChildActorComponent& B)
	{
		return FVector::DotProduct(A.GetComponentLocation() - B.GetComponentLocation(), Across) < 0;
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
	PartRepairTimes.Init(0.f, ExplosiveParts.Num());
	if (!ExplosiveParts.IsEmpty())
	{
		if (Presentation) { Presentation->BeginMachinery(ExplosiveParts); }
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
	if (Part) { FRLPlaytest::Event(this, TEXT("part_broken")); }
	PendingLaserIndex = ExplosiveParts.IndexOfByKey(Part);
	CancelSpecial();
	CoreStateEndTime = Elapsed + CoreExposureDuration;
	SetExplosiveBossExposed(true);
	if (Part && !bFirstPartBroken)
	{
		bFirstPartBroken = true;
		MissedRepairIndex = PendingLaserIndex;
		URLCampaignVera::Cue(this, TEXT("R01Stagger"));
	}
	WarningPart.Reset();
	if (Cue) { Cue->SetActorHiddenInGame(true); }
}

bool URLLinearChamberComponent::HasIntactExplosivePart() const
{
	return ExplosiveParts.ContainsByPredicate([](const ARLExplosiveBossPart* Part)
	{
		return IsValid(Part) && Part->GetRemainingHealth() > 0;
	});
}

void URLLinearChamberComponent::BeginCoreRecovery(float StartTime)
{
	if (!IsExplosiveBossExposed()) { return; }
	CoreState = ECoreState::Recovering;
	if (LaserLanes.IsValid() && PendingLaserIndex != INDEX_NONE &&
		!PartRepairTimes.ContainsByPredicate([](float Deadline) { return Deadline > 0.f; }))
	{
		URLCampaignVera::Cue(this, TEXT("R01Laser"));
	}
	ExplosiveBossDamageRemaining = 0.f;
	CoreStateEndTime = StartTime + CoreRecoveryDuration;
	if (auto* Boss = ActiveBoss.Get())
	{
		Boss->SetTutorialInvulnerable(true);
		if (auto* FX = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>()) { FX->StopStagger(); }
		if (HasIntactExplosivePart())
		{
			if (auto* Shield = Boss->FindComponentByClass<URLEnemyShieldComponent>()) { Shield->ShowFormingShield(0.f); }
		}
	}
}

void URLLinearChamberComponent::SetExplosiveBossExposed(bool bExposed)
{
	if ((CoreState != ECoreState::Active) == bExposed) { return; }
	CoreState = bExposed ? ECoreState::Exposed : ECoreState::Active;
	ExplosiveBossDamageRemaining = 0.0f;
	if (auto* Boss = ActiveBoss.Get())
	{
		if (!bExposed && ExplosiveParts.IsValidIndex(PendingLaserIndex))
		{
			if (LaserLanes.IsValid())
			{
				LaserLanes->Convert(PendingLaserIndex, *ExplosiveParts[PendingLaserIndex], Elapsed);
			}
			PartRepairTimes[PendingLaserIndex] = Elapsed + PartRepairDelay;
			PendingLaserIndex = INDEX_NONE;
			bExplosiveFinal = !HasIntactExplosivePart();
			if (bExplosiveFinal)
			{
				// Keep the last-chance damage window, then bring the oldest emitter back first.
				int32 Oldest = 0;
				for (int32 I = 1; I < PartRepairTimes.Num(); ++I)
				{
					if (PartRepairTimes[I] < PartRepairTimes[Oldest]) { Oldest = I; }
				}
				PartRepairTimes[Oldest] = FMath::Min(PartRepairTimes[Oldest], Elapsed + EmptyRackDelay);
			}
			Boss->SetRequiresBatHit(!bExplosiveFinal);
		}
		Boss->SetShieldEmitter(!bExposed && !bExplosiveFinal);
		Boss->SetTutorialInvulnerable(!bExposed && !bExplosiveFinal);
		if (bExposed)
		{
			const auto* Health = Boss->FindComponentByClass<URLHealthComponent>();
			check(Health);
			FRLPlaytest::Event(this, TEXT("stagger"));
			ExplosiveBossDamageRemaining = Health->GetMaxHealth() * CoreExposureDamageFraction;
			if (auto* FX = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>()) { FX->StartStagger(); }
		}
	}
	if (!bExposed)
	{
		CoreStateEndTime = 0.0f;
		NextExplosiveVolley = Elapsed + FirstBombDelay;
		NextSpecial = Elapsed + FirstBossRingDelay - 0.65f;
		if (BossPhase() == 3 && ActiveBoss.IsValid())
		{
			if (auto* Player = UGameplayStatics::GetPlayerPawn(this, 0)) { BeginSpecial(ESpecial::Pulse, *Player); }
		}
		NextPartVolley = Elapsed + PartShotInterval;
	}
}

void URLLinearChamberComponent::UpdatePartRepairs(const APawn& Player)
{
	auto* Boss = ActiveBoss.Get();
	if (!Boss || CoreState != ECoreState::Active) { return; }
	for (int32 Index = 0; Index < PartRepairTimes.Num(); ++Index)
	{
		float& Deadline = PartRepairTimes[Index];
		if (Deadline <= 0.f || Elapsed < Deadline) { continue; }
		auto* Part = ExplosiveParts[Index].Get();
		if (!IsValid(Part)) { Deadline = 0.f; continue; }
		float Radius, HalfHeight;
		Player.GetSimpleCollisionCylinder(Radius, HalfHeight);
		const FBox PlayerBounds = FBox::BuildAABB(Player.GetActorLocation(), FVector(Radius, Radius, HalfHeight));
		if (PlayerBounds.Intersect(Part->GetCollisionComponent()->Bounds.GetBox())) { continue; }

		if (LaserLanes.IsValid()) { LaserLanes->RemoveEmitter(Index); }
		Part->RestoreHealth();
		if (Index == MissedRepairIndex)
		{
			MissedRepairIndex = INDEX_NONE;
			URLCampaignVera::Cue(this, TEXT("R01Repair"));
		}
		Deadline = 0.f;
		if (bExplosiveFinal)
		{
			bExplosiveFinal = false;
			Boss->SetRequiresBatHit(true);
			Boss->SetTutorialInvulnerable(true);
			Boss->SetShieldEmitter(true);
			NextPartVolley = Elapsed + PartShotInterval;
		}
	}
}

float URLLinearChamberComponent::GetReactorBreakupTimeLeft() const
{
	return ReactorBreakup.IsValid() ? ReactorBreakup->GetLifeSpan() : 0.f;
}

bool URLLinearChamberComponent::TryStrikeExplosiveBoss(APawn* Player, FHitResult* OutHit)
{
	auto* Boss = ActiveBoss.Get();
	if (!IsExplosiveBossExposed() || ExplosiveBossDamageRemaining <= 0.0f ||
		!Boss || !IsValid(Player) || !Player->IsPlayerControlled()) { return false; }

	FHitResult Hit;
	if (!Boss->TryGetBatHit(*Player, Hit)) { return false; }
	const float Before = Boss->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth();
	const float AppliedDamage = Boss->TakeBatHit(FMath::Min(BatStrikeDamage, ExplosiveBossDamageRemaining), Player);
	if (AppliedDamage <= 0.0f) { return false; }
	if (PendingLaserIndex == MissedRepairIndex) { MissedRepairIndex = INDEX_NONE; }
	FRLPlaytest::Event(this, TEXT("stagger_damage"), FMath::Min(Before, AppliedDamage));
	if (OutHit) { *OutHit = Hit; }
	auto* FX = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>();
	if (AppliedDamage >= Before)
	{
		// Death has already returned the pawn. Only the detached visual survives cleanup.
		if (FX) { ReactorBreakup = FX->BreakReactor(ExplosiveShot); }
		return true;
	}
	if (FX) { FX->KickCore(); }
	if (IsExplosiveBossExposed() && ActiveBoss.Get() == Boss)
	{
		ExplosiveBossDamageRemaining = FMath::Max(0.0f, ExplosiveBossDamageRemaining - AppliedDamage);
		if (ExplosiveBossDamageRemaining <= 0.0f)
		{
			BeginCoreRecovery(Elapsed);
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
			Presentation->EndMachinery();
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
	PartRepairTimes.Reset();
	CancelSpecial();
	if (LaserLanes.IsValid()) { LaserLanes->ResetEncounter(); }
	LaserLanes.Reset();
	PendingLaserIndex = INDEX_NONE;
	bExplosiveFinal = false;
	CoreState = ECoreState::Active;
	CoreStateEndTime = 0.0f;
	ExplosiveBossDamageRemaining = 0.0f;
	WarningPart.Reset();
}

int32 URLLinearChamberComponent::BossPhase() const
{
	const auto* Health = ActiveBoss.IsValid() ? ActiveBoss->FindComponentByClass<URLHealthComponent>() : nullptr;
	if (!Health || Health->GetMaxHealth() <= 0) { return 0; }
	const float Ratio = Health->GetCurrentHealth() / Health->GetMaxHealth();
	return Ratio <= 0.25f ? 3 : Ratio <= 0.5f ? 2 : Ratio <= 0.75f ? 1 : 0;
}

URLLinearChamberComponent::ESpecial URLLinearChamberComponent::SelectSpecial() const
{
	// Keep a damage source available even if every stagger ended without a hit.
	static constexpr ESpecial Mid[] = { ESpecial::Barrage, ESpecial::Focus, ESpecial::Cross, ESpecial::Ring };
	static constexpr ESpecial Late[] = { ESpecial::Sweep, ESpecial::Supply, ESpecial::Rings, ESpecial::Cross, ESpecial::Barrage };
	static constexpr ESpecial Critical[] = { ESpecial::Fan, ESpecial::Cross, ESpecial::Sweep, ESpecial::Rings, ESpecial::Barrage };
	if (bExplosiveFinal || BossPhase() == 3)
	{
		return Critical[SpecialIndex % UE_ARRAY_COUNT(Critical)];
	}
	if (BossPhase() == 2) { return Late[SpecialIndex % UE_ARRAY_COUNT(Late)]; }
	return BossPhase() == 1 ? Mid[SpecialIndex % UE_ARRAY_COUNT(Mid)] : ESpecial::Ring;
}

void URLLinearChamberComponent::CancelSpecial()
{
	if (LaserLanes.IsValid()) { LaserLanes->Interrupt(); }
	for (const auto& WeakRing : ExplosiveRings)
	{
		auto* Ring = WeakRing.Get();
		if (Ring && Ring->IsPoolActive() && Ring->GetOwner() == ActiveBoss.Get()) { Ring->BeginFadeOut(); }
	}
	ExplosiveRings.Reset();
	ActiveSpecial = ESpecial::None;
}

void URLLinearChamberComponent::LaunchBossRing(float Speed)
{
	if (auto* Ring = ActiveBoss->PrepareScriptedRingAttack(); Ring && Ring->StartAttackAtSpeed(Speed))
	{
		ExplosiveRings.Add(Ring);
		if (auto* FX = ActiveBoss->FindComponentByClass<URLExplosiveBossPresentationComponent>()) { FX->KickCore(); }
	}
}

void URLLinearChamberComponent::FireCoreBomb(const APawn& Player)
{
	auto* Boss = ActiveBoss.Get();
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Boss || !Boss->IsPoolActive() || CoreState != ECoreState::Active || !Pool || !ProjectileClass || !ExplosiveShot) { return; }

	// Keep the shot on the parry plane and behind a player hugging the core.
	const FVector Forward = Boss->GetActorForwardVector().GetSafeNormal2D();
	const FVector Target = Player.GetActorLocation();
	const FVector Center = Boss->GetActorLocation();
	const float Depth = (Target - Center).Dot(Forward);
	const FVector Muzzle = Center + Forward * FMath::Clamp(Depth * 0.5f, 0.f, 160.f);
	const FVector Aim = (Target - Muzzle).GetSafeNormal2D();
	if (Aim.IsNearlyZero()) { return; }
	auto* Shot = Pool->AcquireProjectile(ProjectileClass, FTransform(Aim.Rotation(), Muzzle), Boss, Boss);
	if (!Shot) { return; }
	Shot->InitializeFromDefinition(ExplosiveShot, nullptr, true);
	Shot->SetProjectileSpeed(CoreBombSpeed, Aim);
	if (auto* FX = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>()) { FX->KickCore(); }
	if (ExplosiveShot->LaunchSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ExplosiveShot->LaunchSound, Muzzle,
			ExplosiveShot->LaunchSoundVolume, ExplosiveShot->LaunchSoundPitch);
	}
}

void URLLinearChamberComponent::FirePartShot(ARLExplosiveBossPart& Part, const FVector& Target)
{
	const FVector Center = Part.GetActorLocation() + FVector(0, 0, 105);
	const FVector Direction = (Target - Center).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return; }
	FireShot(Center + Direction * 150.0f - Origin, Direction, true);
	if (auto* FX = ActiveBoss->FindComponentByClass<URLExplosiveBossPresentationComponent>()) { FX->KickMount(&Part); }
}

void URLLinearChamberComponent::BeginSpecial(ESpecial Attack, APawn& Player)
{
	ActiveSpecial = Attack;
	SpecialStart = Elapsed;
	SpecialNextShot = Elapsed + 0.65f;
	SpecialShots = 0;
	bSpecialHit = false;
	SpecialTarget = Player.GetActorLocation();
	WarningPart.Reset();
	if (Cue) { Cue->SetActorHiddenInGame(true); }
	if (Attack == ESpecial::Sweep || Attack == ESpecial::Fan)
	{
		bReverseSweep = !bReverseSweep;
		SweepAngle = bReverseSweep ? -66.f : 66.f;
	}
	if (LaserLanes.IsValid() && Attack != ESpecial::Ring && Attack != ESpecial::Rings && Attack != ESpecial::Supply)
	{
		LaserLanes->PlayHazardSound(false);
	}
}

void URLLinearChamberComponent::UpdateSpecial(APawn& Player)
{
	auto* Boss = ActiveBoss.Get();
	auto* Lanes = LaserLanes.Get();
	if (!Boss || ActiveSpecial == ESpecial::None) { return; }
	const float Age = Elapsed - SpecialStart;
	const FVector Core = Boss->GetActorLocation();
	const FVector Forward = Boss->GetActorForwardVector();
	const FVector Across = Boss->GetActorRightVector();
	const auto Finish = [&]()
	{
		if (Lanes) { Lanes->HideHazards(); }
		ActiveSpecial = ESpecial::None;
		NextSpecial = Elapsed + (BossPhase() == 0 ? BossRingInterval - 0.65f : 3.4f);
		NextPartVolley = Elapsed + PartShotInterval;
	};
	if (ActiveSpecial == ESpecial::Ring || ActiveSpecial == ESpecial::Rings)
	{
		const int32 Total = ActiveSpecial == ESpecial::Ring ? 1 : (BossPhase() == 3 ? 3 : 2);
		if (Elapsed >= SpecialNextShot)
		{
			// Later waves are slower so a distant player never receives two rings at once.
			LaunchBossRing(1.16f - SpecialShots * 0.12f);
			SpecialNextShot = Elapsed + (SpecialShots == 0 ? 0.95f : 1.2f);
			if (++SpecialShots >= Total) { Finish(); }
		}
		return;
	}
	if (ActiveSpecial == ESpecial::Supply)
	{
		if (Elapsed >= SpecialNextShot)
		{
			FireCoreBomb(Player);
			SpecialNextShot = Elapsed + 0.48f;
			if (++SpecialShots >= 3)
			{
				NextExplosiveVolley = Elapsed + BombInterval;
				Finish();
			}
		}
		return;
	}
	if (!Lanes) { Finish(); return; }

	const FVector Half = Lanes->GetArenaHalfSize();
	const FVector Arena = Lanes->GetActorLocation();
	const FVector Location = Player.GetActorLocation();
	const float Windup = ActiveSpecial == ESpecial::Focus ? 0.75f : 1.f;
	const float Progress = FMath::Clamp(Age/Windup, 0.f, 1.f);
	const float Live = Age - Windup;
	const bool bFire = Live >= 0 && SpecialShots == 0;
	if (bFire)
	{
		Lanes->PlayHazardSound(true);
		if (auto* FX = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>()) { FX->KickCore(); }
	}
	if (ActiveSpecial == ESpecial::Focus)
	{
		int32 Slot = 0;
		for (ARLExplosiveBossPart* Part : ExplosiveParts)
		{
			if (!IsValid(Part) || Part->GetRemainingHealth() <= 0) { continue; }
			const FVector Ray = (SpecialTarget - Part->GetActorLocation()).GetSafeNormal2D();
			const double Length = FVector::Dist2D(SpecialTarget, Part->GetActorLocation());
			Lanes->ShowHazard(Slot++, Part->GetActorLocation() + Ray*Length*0.5, Ray, Length, 23, Progress, 0);
			if (bFire) { FirePartShot(*Part, SpecialTarget); }
		}
		if (bFire) { Finish(); }
		return;
	}
	if (ActiveSpecial == ESpecial::Fan)
	{
		if (Live < 0)
		{
			for (int32 I = 0; I < 3; ++I)
			{
				const FVector Dir = Forward.RotateAngleAxis((1-I)*SweepAngle, FVector::UpVector);
				Lanes->ShowHazard(I, Core + Dir*395, Dir, 520, 27, Progress, 0);
			}
		}
		else if (Elapsed >= SpecialNextShot)
		{
			Lanes->HideHazards();
			const FVector Dir = Forward.RotateAngleAxis(SweepAngle * (1.f - SpecialShots/6.f), FVector::UpVector);
			FireShot(Core + Dir*225 - Origin, Dir, true);
			SpecialNextShot = Elapsed + 0.115f;
			if (++SpecialShots == 13) { Finish(); }
		}
		return;
	}

	bool bHit = false;
	if (ActiveSpecial == ESpecial::Sweep)
	{
		const float Angle = (bReverseSweep ? -66.f : 66.f) * (1 - 2*FMath::Clamp(Live/2.6f, 0.f, 1.f));
		const FVector Dir = Forward.RotateAngleAxis(Angle, FVector::UpVector);
		const FVector Offset = Core - Arena;
		const double Side = Dir.Dot(Across);
		const double EndX = (Half.X - FMath::Sign(Side)*Offset.Dot(Across)) / FMath::Max(0.001, FMath::Abs(Side));
		const double EndY = (Half.Y - Offset.Dot(Forward)) / FMath::Max(0.001, Dir.Dot(Forward));
		const float Length = FMath::Min(EndX, EndY);
		const bool bVisible = Lanes->ShowHazard(0, Core + Dir*Length*0.5, Dir, Length, 96, Progress, Live >= 0 ? 1 : 0);
		const FVector ToPlayer = Location - Core;
		const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(ToPlayer.Dot(Across), ToPlayer.Dot(Forward)));
		const float Nearest = FMath::Clamp(Bearing, FMath::Min(Angle,SweepAngle), FMath::Max(Angle,SweepAngle));
		const float Delta = FMath::Abs(Nearest - Bearing);
		bHit = bVisible && Live >= 0 && Delta < 90 && ToPlayer.Size2D()*FMath::Sin(FMath::DegreesToRadians(Delta)) <= 48;
		SweepAngle = Angle;
		if (Live >= 2.6f) { Finish(); }
	}
	else
	{
		const float Flash = Live < 0 ? 0.f : 1.f - FMath::Clamp(Live/0.32f, 0.f, 1.f);
		if (ActiveSpecial == ESpecial::Cross)
		{
			const FVector Delta = SpecialTarget - Arena;
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const FVector Axis = Index ? Forward : Across;
				const FVector Normal = Index ? Across : Forward;
				const FVector Center = Arena + Normal*Delta.Dot(Normal);
				const float Length = 2*(Index ? Half.Y : Half.X);
				const bool bVisible = Lanes->ShowHazard(Index, Center, Axis, Length, 170, Progress, Flash);
				bHit |= bVisible && bFire && FMath::Abs((Location-Center).Dot(Normal)) <= 85;
			}
		}
		else
		{
			const bool bPulse = ActiveSpecial == ESpecial::Pulse;
			const float Radius = bPulse ? 410.f : 215.f;
			const FVector Centers[] = { bPulse ? Core : SpecialTarget, SpecialTarget + Across*420,
				SpecialTarget - Across*420, SpecialTarget + Forward*420, SpecialTarget - Forward*420 };
			for (int32 Index = 0; Index < (bPulse ? 1 : 5); ++Index)
			{
				const FVector Center = Centers[Index];
				if (FMath::Abs((Center-Arena).Dot(Across)) > Half.X || FMath::Abs((Center-Arena).Dot(Forward)) > Half.Y) { continue; }
				const bool bVisible = Lanes->ShowHazard(Index, Center, FVector::ZeroVector, 2*Radius, 2*Radius, Progress, Flash);
				bHit |= bVisible && bFire && FVector::Dist2D(Location, Center) <= Radius;
			}
		}
		if (!bFire && Live >= 0.32f) { Finish(); }
	}
	if (bFire) { FRLPlaytest::Event(this, TEXT("hazard_cast")); ++SpecialShots; }
	if (bHit && !bSpecialHit)
	{
		bSpecialHit = true;
		Lanes->ResolveHazardHit(&Player);
	}
}

void URLLinearChamberComponent::UpdateExplosiveBoss()
{
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Player) { UpdatePartRepairs(*Player); }
	auto* FX = ActiveBoss.IsValid() ? ActiveBoss->FindComponentByClass<URLExplosiveBossPresentationComponent>() : nullptr;
	if (FX && Player)
	{
		const float Charge = ActiveSpecial == ESpecial::None ? 0.f : FMath::SmoothStep(SpecialStart, SpecialStart + 0.65f, Elapsed);
		const float BombCharge = CoreState != ECoreState::Active ? 0.f :
			FMath::SmoothStep(NextExplosiveVolley - FirstBombDelay, NextExplosiveVolley, Elapsed);
		FX->UpdateMachinery(Elapsed, *Player, WarningPart.Get(), FMath::Max(Charge, BombCharge));
	}
	if (IsExplosiveBossExposed() && Elapsed >= CoreStateEndTime)
	{
		BeginCoreRecovery(CoreStateEndTime);
	}
	if (IsExplosiveBossExposed()) { return; }
	if (IsExplosiveBossRecovering())
	{
		if (ActiveBoss.IsValid() && HasIntactExplosivePart())
		{
			if (auto* Shield = ActiveBoss->FindComponentByClass<URLEnemyShieldComponent>())
			{
				Shield->ShowFormingShield(1.f - (CoreStateEndTime - Elapsed) / CoreRecoveryDuration);
			}
		}
		if (Elapsed < CoreStateEndTime) { return; }
		SetExplosiveBossExposed(false);
	}
	if (!Player) { return; }

	ExplosiveRings.RemoveAll([this](const auto& Weak)
	{
		auto* Ring = Weak.Get();
		return !Ring || !Ring->IsPoolActive() || Ring->GetOwner() != ActiveBoss.Get();
	});
	const bool bBusy = ActiveSpecial != ESpecial::None || !ExplosiveRings.IsEmpty();
	const bool bDue = !bBusy && Elapsed >= NextSpecial;
	const bool bReady = LaserLanes.IsValid() ? LaserLanes->Update(Elapsed, Player, bDue, bBusy) : bDue;
	if (!ActiveBoss.IsValid()) { return; }
	if (bReady)
	{
		const int32 Phase = bExplosiveFinal ? 3 : BossPhase();
		if (LastSpecialPhase != Phase) { LastSpecialPhase = Phase; SpecialIndex = 0; }
		BeginSpecial(SelectSpecial(), *Player);
		++SpecialIndex;
	}
	if (ActiveSpecial != ESpecial::None)
	{
		UpdateSpecial(*Player);
		if (!ActiveBoss.IsValid() || ActiveSpecial == ESpecial::Supply || ActiveSpecial == ESpecial::Pulse) { return; }
	}
	if (Elapsed >= NextExplosiveVolley)
	{
		FireCoreBomb(*Player);
		NextExplosiveVolley = Elapsed + BombInterval;
	}
	if (bExplosiveFinal || ActiveSpecial != ESpecial::None) { return; }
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
		FirePartShot(*Part, Player->GetActorLocation());
		WarningPart.Reset();
		if (Cue) { Cue->SetActorHiddenInGame(true); }
	}
	if (!ExplosiveParts.IsEmpty()) { NextPartIndex = (NextPartIndex + 1) % ExplosiveParts.Num(); }
	NextPartVolley = Elapsed + PartShotInterval;
}
