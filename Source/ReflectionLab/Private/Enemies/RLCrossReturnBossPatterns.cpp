#include "Enemies/RLCrossReturnBoss.h"

#include "Combat/RLExpandingRingAttack.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLTwinReactorComponent.h"
#include "Framework/RLPlaytest.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/RLHealthComponent.h"

bool ARLCrossReturnBoss::AtOrBelow(float Ratio) const
{
	return HealthComponent->GetCurrentHealth() <= Ratio * HealthComponent->GetMaxHealth() + KINDA_SMALL_NUMBER;
}

bool ARLCrossReturnBoss::HasTwinGuard() const
{
	if (!bFirstBrokenLastStagger || !BarrierHits || !AtOrBelow(.5f)) { return false; }
	const auto* Partner = GetLinkedTwin();
	return Partner && Partner->BarrierHits > 0;
}

URLProjectileDefinitionDataAsset* ARLCrossReturnBoss::GetGuardCounterShot() const
{
	// Scripted bosses receive the chamber shot, independently of the regular wave loadout.
	const auto* Runner = bPrimaryTwin ? this : GetLinkedTwin();
	return Runner ? Runner->TwinShot.Get() : nullptr;
}

bool ARLCrossReturnBoss::CanCounterGuardHit() const
{
	return HasTwinGuard() && !IsSpawning() && (!Dash || !Dash->IsActive());
}

bool ARLCrossReturnBoss::IsRescueDash() const
{
	return bRescueDash && Dash && (Dash->IsPreparingCharge() || Dash->IsCharging());
}

bool ARLCrossReturnBoss::IsRescuePrimed() const
{
	const auto* Partner = GetLinkedTwin();
	return Partner && BarrierHits && Partner->BarrierHits == 1 && AtOrBelow(.75f) && !Partner->HasTwinGuard();
}

void ARLCrossReturnBoss::CancelCrossfire()
{
	FormationLeft = CrossfireWarning = RepositionLeft = ArrivalLeft = ReturnWindow = ReprisalDelay = 0.f;
	CrossfireReturns = MissedShots = 0;
	bSecondVolley = false;
	RunnerFireIn = GunFireIn = -1.f;
}

void ARLCrossReturnBoss::StopRescueRing()
{
	if (auto* Ring = RescueRing.Get(); Ring && Ring->IsPoolActive() && Ring->GetOwner() == this)
	{
		Ring->ReturnToPool();
	}
	RescueRing.Reset();
	RingDelay = RingWarningDuration = 0.f;
}

void ARLCrossReturnBoss::ClearPatterns()
{
	if (bRescueDash && Dash) { Dash->Cancel(); }
	bRescueDash = bBackflowSpent = false;
	CoverVolleys = RescueRounds = 0;
	SecondFanWait = 0.f;
	CoverDelay = RescueDelay = GuardFlash = UnlockFlash = FlankLeft = 0.f;
	StopRescueRing();
	CancelCrossfire();
	HideTwinGuides();
}

void ARLCrossReturnBoss::StartRescue(ARLCrossReturnBoss& Exposed)
{
	auto* Donor = Exposed.GetLinkedTwin();
	if (!Donor) { return; }
	// Let a committed pair finish. Do not overlap a new volley or penalties with a rescue.
	FormationLeft = CrossfireWarning = RepositionLeft = ArrivalLeft = 0.f;
	MissedShots = 0;
	FlankLeft = 0.f;
	Donor->StopFiring();
	Donor->VolleyLeft = 0;
	if (Exposed.IsRunner())
	{
		CoverTarget = Exposed.GetActorLocation();
		CoverVolleys = 3;
		CoverDelay = .35f;
		Donor->ShotDelay = CoverDelay;
		RescueRing = PrepareScriptedRingAttack();
		// Estimate contact once at the break. Never chase the player with the fan or
		// reschedule the warning when the player steps off its line.
		const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		const FVector Target = Player ? Player->GetActorLocation() : CoverTarget;
		const float Radius = Player ? Player->GetSimpleCollisionRadius() : 0.f;
		const auto FlightTime = [&](const ARLCrossReturnBoss& Unit)
		{
			return FMath::Max(0.f, float(FVector::Dist2D(Unit.MuzzlePoint->GetComponentLocation(), Target)) - Radius) / 1050.f;
		};
		const float FanFlight = FlightTime(*Donor);
		float RingFlight = 0.f;
		if (auto* Ring = RescueRing.Get())
		{
			const auto Settings = Ring->AttackData ? Ring->AttackData->Settings : FRLRingAttackSettings();
			const float Gap = float(FVector::Dist2D(Ring->GetActorLocation(), Target)) - Radius -
				Settings.StartRadius - .5f * Settings.RingThickness;
			RingFlight = FMath::Max(0.f, Gap) / FMath::Max(1.f, Settings.ExpansionSpeed);
			RingDelay = RingWarningDuration = .8f + FMath::Max(0.f, FanFlight - RingFlight);
			Ring->ShowWarning(0.f);
		}
		// Nominal beats: fan .35, ring .80, fan 1.20, aimed shot 1.55, fan 1.90.
		// Cap extra wait for a distant ring so all three bursts fit inside the repair.
		const float WaitForRing = FMath::Clamp(RingFlight - FanFlight, 0.f, 1.5f);
		SecondFanWait = .85f + WaitForRing;
		// Use the runner's ordinary, interruptible shot. Do not stack its old .7 s opener.
		ShotDelay = FMath::Max(.8f, 1.55f + WaitForRing + FanFlight - FlightTime(*this));
		FRLPlaytest::Event(this, TEXT("twin_cover"));
	}
	else
	{
		RescueRounds = 3;
		RescueDelay = .25f;
		Exposed.ShotDelay = RescueDelay;
		if (Dash)
		{
			Dash->Cancel();
			bRescueDash = Dash->StartTwinCharge(0., true);
			if (bRescueDash) { FRLPlaytest::Event(this, TEXT("twin_rescue_dash")); }
		}
	}
}

void ARLCrossReturnBoss::UpdateRescue(float Dt, ARLCrossReturnBoss& Gun, URLProjectileDefinitionDataAsset* Shot)
{
	if (RingDelay > 0.f)
	{
		if (auto* Ring = RescueRing.Get(); Ring && Ring->IsPoolActive() && Ring->GetOwner() == this)
		{
			RingDelay -= Dt;
			if (RingDelay > 0.f) { Ring->ShowWarning(1.f - RingDelay / RingWarningDuration); }
			else if (Ring->StartRescuePulse()) { FRLPlaytest::Event(this, TEXT("twin_rescue_ring")); }
			else { StopRescueRing(); }
		}
		else { RescueRing.Reset(); RingDelay = 0.f; }
	}
	// Both rescue attacks have their own cadence. Backflow only interrupts ordinary fire.
	if (CoverVolleys && (CoverDelay -= Dt) <= 0.f)
	{
		if (Gun.AttackComponent->FireControlledShot(1050.f, Shot, 8.f, CoverTarget, 2))
		{
			Gun.Reactor->OnDischarge();
			FRLPlaytest::Event(this, TEXT("twin_cover_burst"));
		}
		CoverDelay += CoverVolleys == 3 ? SecondFanWait : .70f;
		Gun.ShotDelay = --CoverVolleys ? CoverDelay : 1.35f;
	}
	if (RescueRounds && (RescueDelay -= Dt) <= 0.f)
	{
		if (Gun.AttackComponent->FireControlledShot(1050.f, Shot))
		{
			Gun.Reactor->OnDischarge();
			FRLPlaytest::Event(this, TEXT("twin_rescue_round"));
		}
		RescueDelay += .22f;
		Gun.ShotDelay = --RescueRounds ? RescueDelay : .85f;
	}
}

void ARLCrossReturnBoss::MoveSwept(const FVector& Step, float Dt)
{
	const FVector Start = GetActorLocation();
	AddActorWorldOffset(FVector(Step.X,Step.Y,0.), true);
	GetCharacterMovement()->Velocity = (GetActorLocation() - Start) / Dt;
}

void ARLCrossReturnBoss::UpdateFlank(float Dt, const ARLCrossReturnBoss& Gun, const FVector& Center)
{
	const FVector Offset = GetActorLocation() - Center;
	const FVector Radial = Offset.GetSafeNormal2D();
	const FVector ToGun = (Gun.GetActorLocation() - Center).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Radial);
	FlankCooldown = FMath::Max(0.f, FlankCooldown - Dt);
	// Plant the feet before the shot, even if the two opponents are still lined up.
	if (ShotDelay <= .32f || IsRescuePrimed())
	{
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	const double Alignment = FVector::DotProduct(Radial, ToGun);
	if (FlankLeft <= 0.f && FlankCooldown <= 0.f && Alignment < -.82)
	{
		FlankSign = FVector::DotProduct(Side,ToGun) < 0. ? -1.f : 1.f;
		FlankLeft = .9f;
		FRLPlaytest::Event(this, TEXT("twin_flank"));
	}
	FVector Velocity = Radial * FMath::Clamp((455. - Offset.Size2D()) * 2., -335., 335.);
	if (FlankLeft > 0.f)
	{
		Velocity += Side * FlankSign * 420.;
		FlankLeft -= Dt;
		if (FlankLeft <= 0.f || Alignment > -.56)
		{
			FlankLeft = 0.f;
			FlankCooldown = AtOrBelow(.25f) ? .45f : AtOrBelow(.5f) ? .8f : AtOrBelow(.75f) ? 1.25f : 1.8f;
		}
	}
	MoveSwept(Velocity * Dt, Dt);
}

namespace RLTwinFire
{
	constexpr float GunSpeed = 1050.f;
	constexpr float RunnerSpeed = 820.f;
	constexpr float Spacing = .4f;
	constexpr uint8 AllReturns = 0x0f;
}

void ARLCrossReturnBoss::BeginVolley(const ARLCrossReturnBoss& Gun)
{
	using namespace RLTwinFire;
	const float GunFlight = FVector::Dist2D(Gun.MuzzlePoint->GetComponentLocation(), CrossfireTarget) / GunSpeed;
	const float RunnerFlight = FVector::Dist2D(MuzzlePoint->GetComponentLocation(), CrossfireTarget) / RunnerSpeed;
	// Schedule by arrival at the locked point. The farther shooter may need to fire first.
	const float FirstArrival = bSecondVolley ? FMath::Max(RunnerFlight, GunFlight - Spacing) :
		FMath::Max(GunFlight, RunnerFlight - Spacing);
	GunFireIn = FMath::Max(0.f, FirstArrival + (bSecondVolley ? Spacing : 0.f) - GunFlight);
	RunnerFireIn = FMath::Max(0.f, FirstArrival + (bSecondVolley ? 0.f : Spacing) - RunnerFlight);
	ArrivalLeft = FirstArrival + Spacing;
	ReturnWindow = ArrivalLeft + (bSecondVolley ? FMath::Max(1.15f, FMath::Max(GunFlight, RunnerFlight) + .45f) : 2.f);
	FRLPlaytest::Event(this, bSecondVolley ? TEXT("twin_volley_reverse") : TEXT("twin_volley_forward"));
}

bool ARLCrossReturnBoss::UpdateCrossfire(float Dt, ARLCrossReturnBoss& Gun, const APawn& Player,
	URLProjectileDefinitionDataAsset* Shot)
{
	using namespace RLTwinFire;
	if (!AtOrBelow(.25f)) { return false; }
	const bool bPaired = BarrierHits && Gun.BarrierHits;
	const FVector Center = Player.GetActorLocation();
	if (bPaired && !IsCrossfireWarning() && ReturnWindow <= 0.f && !MissedShots && (CrossfireDelay -= Dt) <= 0.f &&
		(!Dash || !Dash->IsActive()) && InterruptedLeft <= 0.f && Gun.InterruptedLeft <= 0.f &&
		!AttackComponent->IsBatCounterPending() && !Gun.AttackComponent->IsBatCounterPending())
	{
		CancelCrossfire();
		// Reserve two consecutive non-zero IDs. Split children keep their parent's ID.
		CrossfireId = CrossfireId >= MAX_uint32 - 2 ? 1 : CrossfireId + 2;
		FormationLeft = .85f;
		FlankLeft = 0.f;
		Gun.VolleyLeft = 0;
		ShotDelay = Gun.ShotDelay = 2.f;
		FRLPlaytest::Event(this, TEXT("twin_crossfire"));
	}
	if (FormationLeft > 0.f)
	{
		const FVector Start = GetActorLocation();
		const FVector Away = (Center - Gun.GetActorLocation()).GetSafeNormal2D();
		const FVector Radial = (Start - Center).GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Away);
		const double Sign = FVector::DotProduct(Side, Radial) < 0. ? -1. : 1.;
		const FVector Goal = Center + (FVector::DotProduct(Away, Radial) < .15 ? Side * Sign : Away) * 490.;
		if (InterruptedLeft <= 0.f) { MoveSwept((Goal - Start).GetClampedToMaxSize2D(980. * Dt), Dt); }
		if ((FormationLeft -= Dt) > 0.f && FVector::Dist2D(Start, Goal) > 40.) { return true; }
		GetCharacterMovement()->StopMovementImmediately();
		FormationLeft = 0.f;
		CrossfireWarning = 1.f;
		CrossfireTarget = Center;
		return true;
	}
	if (RepositionLeft > 0.f)
	{
		for (auto* Unit : {this,&Gun})
		{
			if (Unit->InterruptedLeft <= 0.f)
			{
				Unit->MoveSwept((Unit->RepositionGoal - Unit->GetActorLocation()).GetClampedToMaxSize2D(760. * Dt), Dt);
			}
		}
		if ((RepositionLeft -= Dt) <= 0.f)
		{
			GetCharacterMovement()->StopMovementImmediately();
			Gun.GetCharacterMovement()->StopMovementImmediately();
			CrossfireWarning = .65f;
			CrossfireTarget = Center;
		}
		return true;
	}
	if (CrossfireWarning > 0.f)
	{
		if (CrossfireWarning > .22f) { CrossfireTarget = Center; }
		if ((CrossfireWarning -= Dt) > 0.f) { return true; }
		BeginVolley(Gun);
	}
	auto Fire = [&](ARLCrossReturnBoss& Shooter, float& Delay, float Speed)
	{
		if (Delay < 0.f || (Delay -= Dt) > 0.f) { return; }
		Delay = -1.f;
		if (Shooter.AttackComponent->FireControlledShot(Speed, Shot, 0.f, CrossfireTarget, 1, CrossfireId + int32(bSecondVolley)))
		{
			Shooter.Reactor->OnDischarge();
		}
	};
	Fire(Gun, GunFireIn, GunSpeed);
	Fire(*this, RunnerFireIn, RunnerSpeed);
	if (!bPaired) { return false; }
	if (ArrivalLeft > 0.f && (ArrivalLeft -= Dt) <= 0.f && !bSecondVolley)
	{
		// 0.55 s for a swept formation change, then 0.65 s of readable aim.
		bSecondVolley = true;
		RepositionLeft = .55f;
		const FVector Line = (GetActorLocation() - Gun.GetActorLocation()).GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Line);
		const float Sign = (CrossfireId & 2) ? 1.f : -1.f;
		RepositionGoal = GetActorLocation() + Side * (Sign * 350.f);
		Gun.RepositionGoal = Gun.GetActorLocation() - Side * (Sign * 275.f);
		return true;
	}
	if (ReturnWindow > 0.f)
	{
		ReturnWindow -= Dt;
		if (ReturnWindow > 0.f && CrossfireReturns != AllReturns) { return true; }
		ReturnWindow = 0.f;
		MissedShots = AllReturns & ~CrossfireReturns;
		ReprisalDelay = .22f;
		CrossfireDelay = 3.f;
		ComboDelay = 2.4f;
		ShotDelay = Gun.ShotDelay = 1.f;
	}
	if (!MissedShots) { return false; }
	if ((ReprisalDelay -= Dt) <= 0.f)
	{
		// One aimed reply from the original shooter per miss, in + X X + order.
		for (const uint8 Bit : {1,2,8,4})
		{
			if (!(MissedShots & Bit)) { continue; }
			auto& Shooter = (Bit & 5) ? Gun : *this;
			if (Shooter.AttackComponent->FireControlledShot(Bit & 5 ? GunSpeed : RunnerSpeed, Shot))
			{
				Shooter.Reactor->OnDischarge();
				FRLPlaytest::Event(this, TEXT("twin_crossfire_followup"));
			}
			MissedShots &= ~Bit;
			ReprisalDelay = .26f;
			ShotDelay = Gun.ShotDelay = 1.f;
			break;
		}
	}
	return true;
}

void ARLCrossReturnBoss::AcceptCrossfireReturn(uint8 Bit)
{
	if (ReturnWindow <= 0.f || (CrossfireReturns & Bit)) { return; }
	CrossfireReturns |= Bit;
	FRLPlaytest::Event(this, TEXT("twin_crossfire_return"));
	if (CrossfireReturns != RLTwinFire::AllReturns) { return; }
	auto* Gun = GetLinkedTwin();
	if (!Gun) { return; }
	FRLPlaytest::Event(this, TEXT("twin_crossfire_four"));
	auto* First = HasTwinGuard() ? Gun : this;
	auto* Second = First == this ? Gun : this;
	const FVector TowardFirst = (First->GetActorLocation() - Second->GetActorLocation()).GetSafeNormal2D();
	if (First->BarrierHits) { First->HitBarrier(TowardFirst); }
	if (Second->BarrierHits) { Second->HitBarrier(-TowardFirst); }
}
