#include "Enemies/RLOverloadRallyBoss.h"
#include "Framework/RLPlaytest.h"
#include "Framework/PlayerController/RLLabTuning.h"

#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectileVisualComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLHealthComponent.h"
#include "Enemies/Components/RLProjectileEvasionComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/ScopeExit.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float RallyPressureGap = 650.f;
	constexpr float RallyRecoilDuration = .14f;
}

ARLOverloadRallyBoss::ARLOverloadRallyBoss()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	LaneMesh = Cube.Object;
	CreateImpactRig();
	Evasion = CreateDefaultSubobject<URLProjectileEvasionComponent>(TEXT("ProjectileEvasion"));
	StaggerPresentation = CreateDefaultSubobject<URLExplosiveBossPresentationComponent>(TEXT("RallyStaggerPresentation"));
}

void ARLOverloadRallyBoss::StartRallyEncounter(URLProjectileDefinitionDataAsset* Definition)
{
	StopRallyEncounter();
	StrikeAge = 1.f;
	StrikeSide = -1.f;
	Fall = Flinch = Gait = 0.f;
	RallyDefinition = Definition;
	SetTutorialCombatControlled(true);
	SetTutorialMovementLocked(true);
	ShieldComponent->SetFadeInSeconds(StaggerPresentation->GetShieldFadeInSeconds());
	BeginOrdinaryCombat(0.65f);
	PoseImpactRig(0.f, GetWorld()->GetTimeSeconds());
}

void ARLOverloadRallyBoss::OnRallyParry(ARLProjectile& Shot, APawn& Player)
{
	if ((Phase != EPhase::OpeningShot && Phase != EPhase::Rally) || RallyShot.Get() != &Shot || !HasLiveRallyShot() || !Player.IsPlayerControlled()) { return; }
	// Final duel focus starts during the opening windup.
	if (!Focus.IsValid()) { StartDuelFocus(Player, HealthPhase() == 4); }
	const bool bPerfect = Shot.WasPerfectParried();
	if (Focus.IsValid()) { Focus->ParryBeat(FMath::Min(GetRequiredReturns(), OverloadCount + (bPerfect ? 2 : 1))); }
	RecoilSeconds = bPerfect ? 0.f : RallyRecoilDuration;
	PlayerRecoil = (Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * PlayerRecoilDistance;
}

void ARLOverloadRallyBoss::StartDuelFocus(APawn& Player, bool bFinalDuel)
{
	if (Focus.IsValid()) { Focus->DestroyComponent(); }
	auto* Effect = NewObject<URLRallyFocusComponent>(&Player);
	Focus = Effect;
	Effect->RegisterComponent();
	Effect->Start(*this, {}, nullptr, bFinalDuel);
}

void ARLOverloadRallyBoss::StopRallyEncounter()
{
	if (Focus.IsValid()) { Focus->DestroyComponent(); }
	Focus.Reset();
	ClearCues();
	Attack = EAttack::Strafe;
	bStrafeLeft = false;
	Evasion->Reset(*this);
	if (HasLiveRallyShot()) { RallyShot->ReturnToPool(); }
	RallyShot.Reset();
	RallyShotSerial = 0;
	RallyDefinition = nullptr;
	StaggerPresentation->StopStagger();
	if (auto* Audio = ChargeAudio.Get()) { Audio->Stop(); }
	ChargeAudio.Reset();
	FadeOrdinaryRing();
	Phase = EPhase::Inactive;
	RecoilSeconds = 0.f;
	SetShieldEmitter(false);
	SetRequiresBatHit(false);
	OverloadCount = 0;
	RallyDamage = 0.f;
	ShieldTintProgress = 0.0f;
	ShieldComponent->SetPersonalColor(ShieldColor);
	PendingSpeed = 0.0f;
	PendingDirection = FVector::ZeroVector;
}

void ARLOverloadRallyBoss::BeginOrdinaryCombat(float Delay)
{
	Phase = EPhase::Combat;
	PerfectStreak = 0;
	bCancelHeavy = false;
	RecoilSeconds = 0.f;
	PatternStep = 0;
	bUsedCombo = false;
	SetRequiresBatHit(true);
	SetShieldEmitter(true);
	NextActionTime = GetWorld()->GetTimeSeconds() + Delay;
}

#if WITH_EDITOR
void ARLOverloadRallyBoss::DebugExpose()
{
	if (Phase == EPhase::Inactive || IsExposed()) { return; }
	Evasion->StopDodge(*this);
	if (auto* Audio = ChargeAudio.Get()) { Audio->Stop(); }
	FadeOrdinaryRing();
	ClearHostileOrdinaryShots();
	PendingSpeed = 0.f;
	OverloadCount = GetRequiredReturns();
	EnterExposed();
}
#endif

void ARLOverloadRallyBoss::EnterExposed()
{
	if (HasLiveRallyShot()) { RallyShot->ReturnToPool(); }
	RallyShot.Reset();
	RallyShotSerial = 0;
	ClearCues();
	FRLPlaytest::Event(this, TEXT("stagger"));
	Phase = EPhase::Exposed;
	RecoilSeconds = 0.f;
	if (Focus.IsValid()) { Focus->ReleaseAfter(0.4f, true); }
	StaggerEndHealth = FMath::Max(0.f, HealthComponent->GetCurrentHealth() - HealthComponent->GetMaxHealth() * 0.25f);
	ShieldComponent->BreakBarrier(GetActorForwardVector());
	StaggerPresentation->StartStagger();
	double Duration = ExposedSeconds;
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	Duration *= FRLLabTuning::Scale(GetWorld(), FRLLabTuning::Exposure);
#endif
	NextActionTime = GetWorld()->GetTimeSeconds() + Duration;
}

void ARLOverloadRallyBoss::FadeOrdinaryRing()
{
	for (const auto& Weak : OrdinaryRings)
	{
		if (auto* Ring = Weak.Get(); Ring && Ring->IsPoolActive() && Ring->GetOwner() == this) { Ring->BeginFadeOut(); }
	}
	OrdinaryRings.Reset();
}

int32 ARLOverloadRallyBoss::HealthPhase() const
{
	const float Ratio = HealthComponent->GetCurrentHealth() / FMath::Max(1.f, HealthComponent->GetMaxHealth());
	return Ratio <= .25f ? 4 : Ratio <= .5f ? 3 : Ratio <= .75f ? 2 : 1;
}

int32 ARLOverloadRallyBoss::GetRequiredReturns() const
{
	return FMath::Max(1, RequiredReturns) + HealthPhase() - 1;
}

float ARLOverloadRallyBoss::TakeBatHit(float DamageAmount, APawn* Attacker)
{
	if (!IsExposed() || !FMath::IsFinite(DamageAmount)) { return 0.f; }
	const float Remaining = HealthComponent->GetCurrentHealth() - StaggerEndHealth;
	const float Before = HealthComponent->GetCurrentHealth();
	const float Applied = Super::TakeBatHit(FMath::Min(Remaining, DamageAmount), Attacker);
	if (Applied > 0.f)
	{
		FRLPlaytest::Event(this, TEXT("stagger_damage"), FMath::Min(Before, Applied));
		Flinch = 1.f;
	}
	if (Applied > 0.f && IsExposed() && IsPoolActive() && HealthComponent->GetCurrentHealth() <= StaggerEndHealth + KINDA_SMALL_NUMBER)
	{
		BeginRecovery();
	}
	return Applied;
}

void ARLOverloadRallyBoss::BeginRecovery()
{
	Phase = EPhase::Recovery;
	RallyDamage = 0.f;
	OverloadCount = 0;
	StaggerPresentation->StopStagger();
	ShieldTintProgress = 0.f;
	ShieldComponent->SetPersonalColor(ShieldColor);
	ShieldComponent->ShowFormingShield(0.f);
	NextActionTime = GetWorld()->GetTimeSeconds() + 0.8f;
}

void ARLOverloadRallyBoss::ClearCues()
{
	TravelSeconds = 0.f;
	PendingSpeed = 0.f;
	if (Lane) { Lane->SetVisibility(false); }
	if (Arcs) { Arcs->SetVisibility(false); }
	if (auto* Audio = ChargeAudio.Get()) { Audio->Stop(); }
	ChargeAudio.Reset();
}

void ARLOverloadRallyBoss::ClearHostileOrdinaryShots()
{
	for (TActorIterator<ARLProjectile> It(GetWorld()); It; ++It)
	{
		if (It->IsPoolActive() && !It->IsBossRallyShot() && !It->IsReflected() && It->GetOwner() == this)
		{
			It->ReturnToPool();
		}
	}
}

bool ARLOverloadRallyBoss::CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const
{
	return MeleeAttacker && IsExposed();
}

bool ARLOverloadRallyBoss::HasLiveRallyShot() const
{
	const auto* Shot = RallyShot.Get();
	return Shot && Shot->GetLaunchSerial() == RallyShotSerial && Shot->IsPoolActive() &&
		!Shot->IsFadingOut() && Shot->WasLaunchedBy(this);
}

void ARLOverloadRallyBoss::UpdateShieldTint(float DeltaSeconds)
{
	const float FullWarningCount = static_cast<float>(FMath::Max(1, GetRequiredReturns() - 1));
	const float TargetProgress = static_cast<float>(OverloadCount) / FullWarningCount;
	if (ShieldTintProgress == TargetProgress) { return; }
	constexpr float SecondsPerReturn = 0.15f;
	ShieldTintProgress = FMath::FInterpConstantTo(ShieldTintProgress, TargetProgress, DeltaSeconds,
		1.0f / (FullWarningCount * SecondsPerReturn));
	const float Glow = Phase == EPhase::Rally && HealthPhase() == 4 ? 1.f + ShieldTintProgress * 1.8f : 1.f;
	ShieldComponent->SetPersonalColor(FLinearColor::LerpUsingHSV(ShieldColor, FLinearColor(1, 0.24f, 0.02f), ShieldTintProgress) * Glow);
}

FVector ARLOverloadRallyBoss::AimRallyShot(ARLProjectile& Shot, const APawn& Player) const
{
	const FVector Offset = Player.GetActorLocation() - GetActorLocation();
	const FVector Direction = Offset.GetSafeNormal2D();
	const double Reach = FMath::Min(GetSimpleCollisionRadius() + 28.0, Offset.Size2D() * 0.9);
	Shot.SetActorLocation(GetActorLocation() + Direction * Reach);
	return Direction;
}

bool ARLOverloadRallyBoss::PrepareRallyShot(APawn& Player)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool || !RallyDefinition || !ProjectileClass) { return false; }
	const FVector Direction = (Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return false; }
	const FVector Spawn = GetActorLocation() + Direction * (GetSimpleCollisionRadius() + 28.0f);
	auto* Shot = Pool->AcquireProjectile(ProjectileClass, FTransform(Direction.Rotation(), Spawn), this, this);
	if (!Shot) { return false; }
	Shot->InitializeFromDefinition(RallyDefinition, &Player, false);
	Shot->MarkBossRallyShot();
	Shot->HoldForBossReturn();
	Shot->SetParryEnabled(false);
	RallyShot = Shot;
	RallyShotSerial = Shot->GetLaunchSerial();
	if (RallyChargeSound) { ChargeAudio = UGameplayStatics::SpawnSoundAtLocation(this, RallyChargeSound, Spawn); }
	return true;
}

bool ARLOverloadRallyBoss::TryHandleReflectedProjectile(ARLProjectile& Projectile)
{
	if (IsShieldEmitterActive() && Projectile.IsGuardProjectile())
	{
		Projectile.ReturnToPool();
		return true;
	}
	if (Phase == EPhase::Combat && IsPoolActive() && !IsSpawning() && IsShieldEmitterActive() &&
		Projectile.IsReflected() && Projectile.IsPoolActive() && !Projectile.IsFadingOut() &&
		!Projectile.IsBossRallyShot() && Projectile.GetInstigator() && Projectile.GetInstigator()->IsPlayerControlled())
	{
		const float Damage = Projectile.GetDamageAmount();
		if (Damage > 0.f && RallyDamage < RallyDamageThreshold)
		{
			RallyDamage = FMath::Min(RallyDamage + Damage, RallyDamageThreshold);
			PlayOverloadShieldHit(Projectile.GetInstigator(), Projectile.GetActorLocation(),
				.8f + .4f * RallyDamage / RallyDamageThreshold);
			if (RallyDamage >= RallyDamageThreshold)
			{
				Evasion->StopDodge(*this);
				ClearCues();
				NextActionTime = GetWorld()->GetTimeSeconds();
				if (PatternStep != 0) { FinishPattern(NextActionTime, 0.f); }
			}
		}
		Projectile.ReturnToPool();
		return true;
	}
	if ((Phase != EPhase::Rally && Phase != EPhase::OpeningShot) || !IsPoolActive() || IsSpawning() ||
		&Projectile != RallyShot.Get() || !HasLiveRallyShot()) { return false; }
	if (PendingSpeed > 0.0f) { return true; }
	if (Phase == EPhase::OpeningShot)
	{
		Evasion->StopDodge(*this);
		Phase = EPhase::Rally;
		ClearHostileOrdinaryShots();
	}
	const int32 PreviousCount = OverloadCount;
	const bool bPerfect = Projectile.WasPerfectParried();
	OverloadCount = FMath::Min(GetRequiredReturns(), OverloadCount + (bPerfect ? 2 : 1));
	PerfectStreak = bPerfect ? PerfectStreak + 1 : 0;
	if (PerfectStreak == 2)
	{
		bCancelHeavy = true;
		PerfectStreak = 0;
	}
	if (OverloadCount >= GetRequiredReturns())
	{
		FRLPlaytest::Event(this, TEXT("rally_win"));
		EnterExposed();
		return true;
	}
	if (auto* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		StartCounter(Projectile, *Player, GetWorld()->GetTimeSeconds(), PreviousCount);
	}
	else { Projectile.ReturnToPool(); }
	return true;
}

void ARLOverloadRallyBoss::FireVolley(const FVector& Direction, int32 Count, float Spacing)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool || !RallyDefinition || !ProjectileClass || Direction.IsNearlyZero()) { return; }
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Ray = Direction.RotateAngleAxis((Index - (Count - 1) * 0.5f) * Spacing, FVector::UpVector);
		const FVector Origin = GetActorLocation() + Ray * (GetSimpleCollisionRadius() + 28.f);
		if (auto* Shot = Pool->AcquireProjectile(ProjectileClass, FTransform(Ray.Rotation(), Origin), this, this))
		{
			Shot->InitializeFromDefinition(RallyDefinition, nullptr, false);
		}
	}
	Punch(0.55f);
	AttackComponent->PlayLaunchSound(RallyDefinition, GetActorLocation());
}

void ARLOverloadRallyBoss::ShowLane(const FVector& From, const FVector& To, float Width)
{
	if (!LaneMesh || !RallyDefinition || !RallyDefinition->HostileMaterial) { return; }
	if (!Lane)
	{
		Lane = NewObject<UStaticMeshComponent>(this);
		Lane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Lane->SetGenerateOverlapEvents(false);
		Lane->SetCanEverAffectNavigation(false);
		Lane->SetCastShadow(false);
		Lane->SetStaticMesh(LaneMesh);
		Lane->RegisterComponent();
		if (auto* Glow = Lane->CreateDynamicMaterialInstance(0, RallyDefinition->HostileMaterial))
		{
			Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(0.65f, 0.025f, 1.f));
			Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 3.f);
			Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 0.65f);
		}
	}
	Lane->SetVisibility(true);
	Lane->SetWorldLocationAndRotation((From + To) * 0.5, (To - From).Rotation());
	Lane->SetWorldScale3D(FVector(FVector::Dist(From, To), Width, 3.) / 100.);
}

void ARLOverloadRallyBoss::ShowArcs(const FVector& End, float Charge)
{
	if (!Lane) { return; }
	constexpr int32 Segments = 12;
	if (!Arcs)
	{
		Arcs = NewObject<UInstancedStaticMeshComponent>(this);
		Arcs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Arcs->SetGenerateOverlapEvents(false);
		Arcs->SetCanEverAffectNavigation(false);
		Arcs->SetCastShadow(false);
		Arcs->SetStaticMesh(LaneMesh);
		Arcs->SetMaterial(0, Lane->GetMaterial(0));
		Arcs->RegisterComponent();
		for (int32 Index = 0; Index < Segments; ++Index) { Arcs->AddInstance(FTransform::Identity); }
	}
	Arcs->SetVisibility(true);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, (End - DashStart).GetSafeNormal2D());
	FVector Point = DashStart;
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		FVector Next;
		if (Phase == EPhase::Combat && Attack == EAttack::Combo)
		{
			const FVector Center = GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight() - 8.);
			Point = Center + PendingDirection.RotateAngleAxis(-60.f + Index * 10.f, FVector::UpVector) * 320.;
			Next = Center + PendingDirection.RotateAngleAxis(-50.f + Index * 10.f, FVector::UpVector) * 320.;
		}
		else if (Charge >= 0.f)
		{
			const FVector Ray = FVector::ForwardVector.RotateAngleAxis(Index * 30.f + Charge * 55.f, FVector::UpVector);
			Point = End + Ray * ((1.f - Charge) * (170.f + (Index % 3) * 40.f) + 38.f);
			Next = Point + Ray * (34.f - 24.f * Charge);
		}
		else
		{
			Next = FMath::Lerp(DashStart, End, (Index + 1.f) / Segments);
			if (Index + 1 < Segments) { Next += Side * (Index % 2 ? -24.f : 24.f); }
		}
		const FTransform Segment((Next - Point).Rotation(), (Point + Next) * 0.5,
			FVector(FVector::Dist(Point, Next), 6., 5.) / 100.);
		Arcs->UpdateInstanceTransform(Index, Segment, true, Index == Segments - 1, true);
		Point = Next;
	}
}

void ARLOverloadRallyBoss::StartTravel(const FVector& Direction, float Distance, float Duration, bool bSide)
{
	TravelSeconds = 0.f;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction);
	const FVector Start = GetActorLocation();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RallyTravel), false, this);
	const auto Shape = FCollisionShape::MakeCapsule(GetSimpleCollisionRadius(), GetSimpleCollisionHalfHeight() - 2.f);
	for (int32 Attempt = 0; Attempt < (bSide ? 2 : 1); ++Attempt)
	{
		const FVector Ray = bSide ? Side * (bStrafeLeft ? -1. : 1.) : Direction;
		if (bSide) { bStrafeLeft = !bStrafeLeft; }
		FHitResult Hit;
		const bool bBlocked = GetWorld()->SweepSingleByObjectType(Hit, Start, Start + Ray * Distance,
			FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), Shape, Query);
		const float Available = bBlocked ? FMath::Max(0.f, Hit.Distance - 4.f) : Distance;
		if (Available < 60.f) { continue; }
		TravelVelocity = Ray * (Available / Duration);
		TravelSeconds = Duration;
		return;
	}
}

void ARLOverloadRallyBoss::AdvanceTravel(float Dt, APawn& Player)
{
	if (TravelSeconds <= 0.f) { return; }
	const FVector Start = GetActorLocation();
	const float Step = FMath::Min(Dt, TravelSeconds);
	TravelSeconds -= Step;
	FHitResult Hit;
	FVector Delta = TravelVelocity * Step;
	if (Phase == EPhase::Rally)
	{
		const FVector Gap = Player.GetActorLocation() - Start;
		const FVector Axis = Gap.GetSafeNormal2D();
		const double Excess = Delta.Dot(Axis) - FMath::Max(0., Gap.Size2D() - RallyPressureGap);
		if (Excess > 0.) { Delta -= Axis * Excess; }
	}
	AddActorWorldOffset(Delta, true, &Hit);
	if (Hit.bBlockingHit) { TravelSeconds = 0.f; }
	if (Phase != EPhase::Combat || Attack != EAttack::Dash) { return; }
	ShowArcs(GetActorLocation());
	FVector Target = Player.GetActorLocation();
	Target.Z = Start.Z;
	if (!bDashContact && (Hit.GetActor() == &Player || FMath::PointDistToSegmentSquared(Target, Start, GetActorLocation()) <=
		FMath::Square(GetSimpleCollisionRadius() + Player.GetSimpleCollisionRadius())))
	{
		bDashContact = true;
		auto* Character = Cast<ARLPlayerCharacter>(&Player);
		if (Character && Character->IsRolling()) { Character->TryRewardPerfectDodge(1.f); }
		else { UGameplayStatics::ApplyDamage(&Player, 1.f, GetController(), this, nullptr); }
	}
}

void ARLOverloadRallyBoss::FinishPattern(float Now, float Delay)
{
	TravelSeconds = 0.f;
	PatternStep = 0;
	if (Attack == EAttack::Combo) { Attack = ResumeAttack; }
	else { Attack = Attack == EAttack::Rings ? EAttack::Strafe : static_cast<EAttack>(static_cast<int32>(Attack) + 1); }
	NextActionTime = Now + Delay;
}

void ARLOverloadRallyBoss::UpdateOrdinaryCombat(APawn& Player, float Now)
{
	const FVector Offset = Player.GetActorLocation() - GetActorLocation();
	const FVector Aim = Offset.GetSafeNormal2D();
	if (RallyDamage >= RallyDamageThreshold)
	{
		if (PrepareRallyShot(Player))
		{
			RallyDamage = 0.f;
			FadeOrdinaryRing();
			ClearHostileOrdinaryShots();
			Phase = EPhase::Charging;
			CounterStart = Now;
			const bool bFinalDuel = HealthPhase() == 4;
			NextActionTime = Now + (bFinalDuel ? 1.1f : FMath::FRandRange(0.5f, 0.8f));
			if (bFinalDuel)
			{
				StartDuelFocus(Player, true);
				RallyShot->RestartLifetime(6.f);
				FRLPlaytest::Event(this, TEXT("final_rally"));
			}
			// Reopen the lane after a dash before releasing the first rally ball.
			if (Offset.Size2D() < 900.)
			{
				StartTravel(-Aim, 900.f - float(Offset.Size2D()), .4f, false);
				if (TravelSeconds <= 0.f) { StartTravel(Aim, 900.f, .4f, true); }
			}
		}
		else { NextActionTime = Now + 0.25f; }
		return;
	}
	// Allow one close-range combo per ordinary combat phase.
	if (!bUsedCombo && PatternStep == 0 && Offset.Size2D() <= 320. && !Aim.IsNearlyZero())
	{
		ResumeAttack = Attack;
		Attack = EAttack::Combo;
		bUsedCombo = true;
	}
	switch (Attack)
	{
	case EAttack::Combo:
		if (PatternStep % 2 == 0)
		{
			PendingDirection = Aim.IsNearlyZero() ? GetActorForwardVector() : Aim;
			SetActorRotation(PendingDirection.Rotation());
			ShowLane(GetActorLocation(), GetActorLocation() + PendingDirection * 320., 7.f);
			ShowArcs(GetActorLocation());
			CounterStart = Now;
			NextActionTime = Now + (PatternStep == 0 ? .6f : .42f);
			++PatternStep;
			break;
		}
		ClearCues();
		Punch(1.25f);
		AttackComponent->PlayLaunchSound(RallyDefinition, GetActorLocation());
		if (Offset.Size2D() <= 320. && Aim.Dot(PendingDirection) >= .5)
		{
			auto* Character = Cast<ARLPlayerCharacter>(&Player);
			if (Character && Character->IsRolling()) { Character->TryRewardPerfectDodge(1.f); }
			else if (UGameplayStatics::ApplyDamage(&Player, 1.f, GetController(), this, nullptr) > 0.f && Character)
			{
				Character->LaunchCharacter(Aim * 680., true, false);
			}
		}
		if (PatternStep == 3) { FinishPattern(Now, .95f); }
		else { ++PatternStep; NextActionTime = Now + .22f; }
		break;
	case EAttack::Slam:
		if (PatternStep == 0)
		{
			CounterStart = Now;
			NextActionTime = Now + .75f;
			++PatternStep;
		}
		else if (PatternStep == 1)
		{
			Punch(1.f);
			if (auto* Ring = PrepareScriptedRingAttack())
			{
				if (Ring->StartAttackAtSpeed(1.1f)) { OrdinaryRings.Add(Ring); }
				else { Ring->ReturnToPool(); }
			}
			++PatternStep;
			NextActionTime = Now + .7f;
		}
		else if (PatternStep == 2)
		{
			PendingDirection = Aim;
			ShowLane(GetActorLocation(), GetActorLocation() + Aim * 1100., 6.f);
			CounterStart = Now;
			NextActionTime = Now + .48f;
			++PatternStep;
		}
		else
		{
			ClearCues();
			FireVolley(PendingDirection, 7, 13.f);
			FinishPattern(Now, 1.35f);
		}
		break;
	case EAttack::Strafe:
		if (PatternStep == 0) { StartTravel(Aim, 560.f, 0.92f, true); }
		FireVolley(PatternStep == 4 ? (Offset + Player.GetVelocity() * 0.32).GetSafeNormal2D() : Aim, 1, 0.f);
		if (++PatternStep == 5) { FinishPattern(Now, 1.25f); }
		else { NextActionTime = Now + 0.23f; }
		break;
	case EAttack::Rings:
		if (auto* Ring = PrepareScriptedRingAttack())
		{
			if (Ring->StartAttackAtSpeed(PatternStep == 0 ? 1.15f : 0.92f)) { OrdinaryRings.Add(Ring); }
			else { Ring->ReturnToPool(); }
		}
		if (++PatternStep == 2) { FinishPattern(Now, 2.75f); }
		else { NextActionTime = Now + 1.9f; }
		break;
	case EAttack::Dash:
		if (PatternStep == 0)
		{
			PendingDirection = Aim;
			DashStart = GetActorLocation();
			ShowLane(DashStart, DashStart + Aim * 1150., 10.f);
			PatternStep = 1;
			NextActionTime = Now + 0.8f;
		}
		else if (PatternStep == 1)
		{
			if (Lane) { Lane->SetVisibility(false); }
			bDashContact = false;
			StartTravel(PendingDirection, 1150.f, 0.42f, false);
			PatternStep = 2;
			NextActionTime = Now + 0.55f;
		}
		else
		{
			ClearCues();
			FireVolley(Aim, 12, 30.f);
			FinishPattern(Now, 1.5f);
		}
		break;
	case EAttack::Fan:
		if (PatternStep == 0) { PendingDirection = Aim; }
		FireVolley(PendingDirection.RotateAngleAxis(PatternStep == 1 ? 7.f : 0.f, FVector::UpVector), 7, 14.f);
		if (++PatternStep == 3) { FinishPattern(Now, 2.f); }
		else { NextActionTime = Now + 0.52f; }
		break;
	}
}

ARLOverloadRallyBoss::ECounter ARLOverloadRallyBoss::ChooseCounter() const
{
	if (OverloadCount == GetRequiredReturns() - 1) { return ECounter::Final; }
	if (OverloadCount == 3 || (HealthPhase() == 4 && OverloadCount == 6)) { return ECounter::Heavy; }
	if ((HealthPhase() >= 2 && OverloadCount == 2) || (HealthPhase() >= 3 && OverloadCount == 5))
	{
		return ECounter::Shift;
	}
	return ECounter::Quick;
}

float ARLOverloadRallyBoss::LimitRallySpeed(const ARLProjectile& Shot, const APawn& Player, float Speed) const
{
	const auto* Character = Cast<ARLPlayerCharacter>(&Player);
	const auto* Parry = Character ? Character->GetParryComponent() : nullptr;
	const float Range = Parry ? Parry->GetReflectionRange() : Player.GetSimpleCollisionRadius();
	const float Runway = FVector::Dist2D(Shot.GetActorLocation(), Player.GetActorLocation()) - Range;
	return FMath::Min(Speed, FMath::Max(OpeningSpeed * .5f, Runway / MinimumFlightTime));
}

void ARLOverloadRallyBoss::StartCounter(ARLProjectile& Shot, APawn& Player, float Now, int32 PreviousCount)
{
	Counter = ChooseCounter();
	const bool bInterrupted = bCancelHeavy && (Counter == ECounter::Heavy || Counter == ECounter::Final);
	if (bInterrupted)
	{
		bCancelHeavy = false;
		Counter = ECounter::Quick;
		Punch(1.5f);
	}
	bFinishFlash = false;
	const bool bPower = Counter == ECounter::Heavy || Counter == ECounter::Final;
	constexpr float PhaseBonus[] = {0.f, 195.f, 390.f, 520.f};
	const float Cap = FMath::Max(OpeningSpeed, MaximumReturnSpeed + PhaseBonus[HealthPhase() - 1]);
	PendingSpeed = bPower ? Cap : FMath::Min(Shot.GetTravelSpeed() * FMath::Max(1.f, ReturnSpeedMultiplier), Cap);
	Shot.HoldForBossReturn();
	Shot.SetParryEnabled(false);
	CounterStart = Now;
	PendingDirection = FVector::ZeroVector;
	ChargeScale = Shot.GetVisualMesh()->GetRelativeScale3D();
	const bool bFinal = Counter == ECounter::Final;
	// Sample once per windup so the telegraph and release share the same clock.
	float Delay = 0.2f;
	switch (Counter)
	{
	case ECounter::Final:
		Delay = HealthPhase() == 4 ? FMath::FRandRange(1.55f, 1.9f) : FMath::FRandRange(.85f, 1.35f);
		break;
	case ECounter::Heavy: Delay = FMath::FRandRange(0.6f, 1.0f) + URLRallyFocusComponent::FeintDelay; break;
	case ECounter::Shift: Delay = FMath::FRandRange(0.56f, 0.8f); break;
	case ECounter::Quick: break;
	}
	if (bInterrupted)
	{
		PendingSpeed = OpeningSpeed;
		Delay = .65f;
	}
	// A perfect return can cross a mandatory pulse without landing on its exact count.
	const bool bDodgeBeat = (PreviousCount < 2 && OverloadCount >= 2) ||
		(HealthPhase() == 4 && PreviousCount < 5 && OverloadCount >= 5);
	if (bDodgeBeat && Focus.IsValid()) { Delay = FMath::Max(Delay, Focus->BeginDodgeBeat()); }
	NextActionTime = Now + Delay;
	Shot.RestartLifetime(5.f + Delay);
	Shot.GetVisualComponent()->ApplySpecialColor(FLinearColor(0.62f, 0.07f, 1.f), bPower ? 12.f : 7.f);
	const FVector Gap = Player.GetActorLocation() - GetActorLocation();
	const FVector Aim = Gap.GetSafeNormal2D();
	const float Advance = FMath::Min(AdvanceDistance, float(Gap.Size2D()) - RallyPressureGap);
	const float Travel = Shot.WasPerfectParried() ? -PerfectRetreatDistance : Advance;
	if (Counter == ECounter::Shift)
	{
		StartTravel(Aim, FMath::FRandRange(500.f, 750.f), .4f, true);
		if (TravelSeconds > 0.f) { TravelVelocity += Aim * (Travel / TravelSeconds); }
	}
	if (TravelSeconds <= 0.f && !FMath::IsNearlyZero(Travel))
	{
		StartTravel(Travel < 0.f ? -Aim : Aim, FMath::Abs(Travel), FMath::Min(.32f, Delay * .8f), false);
	}
	if (bPower && RallyChargeSound)
	{
		ChargeAudio = UGameplayStatics::SpawnSoundAtLocation(this, RallyChargeSound, GetActorLocation(),
			FRotator::ZeroRotator, 1.f, bFinal ? 0.75f : 1.f);
	}
}

void ARLOverloadRallyBoss::UpdateCounter(ARLProjectile& Shot, APawn& Player, float Now)
{
	const bool bFinal = Counter == ECounter::Final;
	const bool bPower = bFinal || Counter == ECounter::Heavy;
	const float Alpha = FMath::Clamp((Now - CounterStart) / (NextActionTime - CounterStart), 0.f, 1.f);
	const FVector Direction = AimRallyShot(Shot, Player);
	const FVector Muzzle = Shot.GetActorLocation();
	const bool bFinisher = bFinal && HealthPhase() == 4;
	const float Size = bFinisher ? 2.35f : (bFinal ? 1.85f : 1.35f);
	if (bPower)
	{
		const float Scale = bFinal ? 1.f : URLRallyFocusComponent::FeintScale(NextActionTime - Now);
		Shot.GetVisualMesh()->SetRelativeScale3D(ChargeScale * (FMath::Lerp(1.f, Size, Alpha) * Scale));
		ShowLane(Muzzle, Muzzle + Direction * FVector::Dist2D(Muzzle, Player.GetActorLocation()), 5.f + Alpha * 6.f);
		if (bFinal)
		{
			ShowArcs(Muzzle, Alpha);
			if (bFinisher && NextActionTime - Now < .25f && !bFinishFlash)
			{
				bFinishFlash = true;
				Shot.GetVisualComponent()->ApplySpecialColor(FLinearColor(1.f, .68f, 1.f), 18.f);
			}
			const float Pulse = (0.5f + 0.5f * FMath::Sin(Alpha * 30.f)) * (bFinisher ? 1.8f : 1.f);
			ShieldComponent->SetPersonalColor(FLinearColor(0.35f + Pulse * 1.8f, 0.015f, 0.04f));
		}
	}
	if (Now < NextActionTime) { return; }
	const float Speed = LimitRallySpeed(Shot, Player, PendingSpeed);
	ClearCues();
	if (!Shot.ReturnFromBossRally(*this, Direction, Speed)) { Shot.ReturnToPool(); return; }
	Punch(bFinisher ? 1.65f : (bPower ? 1.25f : 1.f));
	if (bPower && Shot.IsPoolActive() && !Shot.IsReflected())
	{
		auto* BallMesh = Shot.GetVisualMesh();
		BallMesh->SetRelativeScale3D(BallMesh->GetRelativeScale3D() * Size);
		if (RallyDefinition && RallyDefinition->LaunchSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, RallyDefinition->LaunchSound, Muzzle,
				RallyDefinition->LaunchSoundVolume * 2.f, 0.7f);
		}
		auto* Impact = NewObject<URLRallyFocusComponent>(&Player);
		Impact->RegisterComponent();
		Impact->StartImpact();
		Impact->ReleaseAfter(0.42f);
	}
	if (bFinal) { ShieldComponent->SetPersonalColor(FLinearColor(1.f, 0.025f, 0.04f)); }
}

void ARLOverloadRallyBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Phase == EPhase::Inactive || !IsPoolActive() || IsSpawning()) { return; }
	// Sample the pose after movement and any release, including early-return phases.
	ON_SCOPE_EXIT
	{
		if (IsPoolActive() && Phase != EPhase::Inactive) { PoseImpactRig(DeltaSeconds, GetWorld()->GetTimeSeconds()); }
	};
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsExposed())
	{
		if (Now >= NextActionTime) { BeginRecovery(); }
		return;
	}
	if (IsRecovering())
	{
		ShieldComponent->ShowFormingShield(1.f - (NextActionTime - Now) / 0.8f);
		if (Now >= NextActionTime)
		{
			ShieldComponent->SetFadeInSeconds(0.f);
			BeginOrdinaryCombat(0.55f);
			ShieldComponent->SetFadeInSeconds(StaggerPresentation->GetShieldFadeInSeconds());
		}
		return;
	}
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) { return; }
	if (Phase != EPhase::Rally || Counter != ECounter::Final) { UpdateShieldTint(DeltaSeconds); }
	const bool bCanDodge = Phase == EPhase::Combat && TravelSeconds <= 0.f &&
		PatternStep > 0 && Attack != EAttack::Dash && Attack != EAttack::Combo && Attack != EAttack::Slam &&
		RallyDamage < RallyDamageThreshold;
	Evasion->UpdateDodge(*this, DeltaSeconds, Now, bCanDodge, DodgeDistance, DodgeDuration);
	if (RecoilSeconds > 0.f)
	{
		const float Step = FMath::Min(DeltaSeconds, RecoilSeconds);
		RecoilSeconds -= Step;
		FHitResult Hit;
		Player->AddActorWorldOffset(PlayerRecoil * (Step / RallyRecoilDuration), true, &Hit);
		if (Hit.bBlockingHit) { RecoilSeconds = 0.f; }
	}
	AdvanceTravel(DeltaSeconds, *Player);
	if (Phase == EPhase::Inactive || !IsPoolActive()) { return; }
	if (Phase == EPhase::Combat)
	{
		if (Now >= NextActionTime && !Evasion->IsDodging()) { UpdateOrdinaryCombat(*Player, Now); }
		return;
	}
	if (Phase == EPhase::Rally && PendingSpeed > 0.f && Focus.IsValid() &&
		Focus->HasMissedDodgeBeat(Now >= NextActionTime) && HasLiveRallyShot())
	{
		// Retire the held shot before release and run the standard rally failure path below.
		RallyShot->ReturnToPool();
	}
	if (HasLiveRallyShot())
	{
		if (Phase == EPhase::Charging)
		{
			const FVector Direction = AimRallyShot(*RallyShot, *Player);
			if (Now < NextActionTime) { return; }
			FRLPlaytest::Event(this, TEXT("rally_start"));
			Phase = EPhase::OpeningShot;
			ClearCues();
			Punch(1.f);
			RallyShot->ReleaseBossRallyShot(Direction, LimitRallySpeed(*RallyShot, *Player, OpeningSpeed));
			AttackComponent->PlayLaunchSound(RallyDefinition, GetActorLocation());
			return;
		}
		if (PendingSpeed > 0.f)
		{
			UpdateCounter(*RallyShot, *Player, Now);
			return;
		}
		if (!RallyShot->IsReflected() || RallyShot->GetInstigator() != Player) { return; }
		const FVector Origin = Player->GetActorLocation();
		if (FVector::DistSquared2D(Origin, RallyShot->GetActorLocation()) <= FVector::DistSquared2D(Origin, GetActorLocation())) { return; }
		// A player return past the boss resolves through the normal miss path this tick.
		RallyShot->ReturnToPool();
	}
	const bool bFailed = Phase == EPhase::Rally || Phase == EPhase::OpeningShot;
	RallyShot.Reset();
	RallyShotSerial = 0;
	ClearCues();
	if (bFailed) { FRLPlaytest::Event(this, TEXT("rally_fail"), static_cast<float>(Phase == EPhase::OpeningShot ? 0 : OverloadCount)); }
	OverloadCount = FMath::Max(0, OverloadCount - 1);
	BeginOrdinaryCombat(0.85f);
	RallyDamage = FMath::Max(0.f, RallyDamageThreshold - 1.f);
	if (Focus.IsValid()) { Focus->ReleaseAfter(0.25f); }
	if (bFailed) { FireVolley((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), 10, 36.f); }
}

void ARLOverloadRallyBoss::Die()
{
	StopRallyEncounter();
	Super::Die();
}
