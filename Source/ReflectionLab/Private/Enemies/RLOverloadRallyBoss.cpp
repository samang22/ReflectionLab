#include "Enemies/RLOverloadRallyBoss.h"
#include "Framework/RLPlaytest.h"
#include "Framework/RLCampaignVera.h"
#include "Framework/PlayerController/RLLabTuning.h"

#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectileVisualComponent.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Enemies/Components/RLRallyLane.h"
#include "GameFramework/CharacterMovementComponent.h"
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
	constexpr float RallyRecoilDuration = .14f;
	constexpr float EscapePause = .2f;
	constexpr float EscapeDuration = .45f;
	constexpr float BacklashLockSeconds = .45f;
}

ARLOverloadRallyBoss::ARLOverloadRallyBoss()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	LaneMesh = Cube.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	SweepPlane = Plane.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	OrbMesh = Sphere.Object;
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
	if (Focus.IsValid()) { Focus->ParryBeat(NextOverload(bPerfect)); }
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
	ClearSpecial();
	CompletedPatterns = 0;
	bRetry = false;
	OverchargeEnd = GuidedBurstTime = 0.f;
	Backlash = EBacklash::None;
	Attack = EAttack::Strafe;
	ChainIndex = 0;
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
	StopGravityView();
	EndSweep();
	Phase = EPhase::Inactive;
	EnemyMovementComponent->SetFacingLocked(false);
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
	bLastReturnHitWall = false;
	Phase = EPhase::Combat;
	PerfectStreak = NormalStreak = 0;
	LastCourseSide = 0;
	bWeakenHeavy = false;
	ChainStep = 0;
	SelectPattern();
	RecoilSeconds = 0.f;
	PatternStep = 0;
	bUsedCombo = false;
	bDashCombo = false;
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
	StopGravityView();
	EndSweep();
	Phase = EPhase::Exposed;
	EnemyMovementComponent->SetFacingLocked(true);
	RecoilSeconds = 0.f;
	if (Focus.IsValid()) { Focus->ReleaseAfter(0.4f, true); }
	StaggerEndHealth = FMath::Max(0.f, HealthComponent->GetCurrentHealth() - HealthComponent->GetMaxHealth() * 0.25f);
	ShieldComponent->BreakBarrier(GetActorForwardVector());
	ClearSpecial();
	CompletedPatterns = 0;
	bRetry = false;
	OverchargeEnd = GuidedBurstTime = 0.f;
	Backlash = EBacklash::None;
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
	return FMath::Max(1, RequiredReturns) + 2 * (HealthPhase() - 1);
}

int32 ARLOverloadRallyBoss::NextOverload(bool bPerfect) const
{
	const int32 Goal = GetRequiredReturns();
	const int32 Next = FMath::Min(Goal, OverloadCount + (bPerfect ? 2 : 1));
	const int32 Beat = OverloadCount + 1;
	// A perfect can skip a plain return, never a course, pulse, heavy or finisher.
	if (Beat < Next && (Beat == 2 || Beat == Goal - 1 || IsCourseBeat(Beat) || IsHeavyBeat(Beat))) { return Beat; }
	return Next;
}

bool ARLOverloadRallyBoss::IsCourseBeat(int32 Beat) const
{
	switch (HealthPhase())
	{
	case 1: return Beat == 4;
	case 4: return Beat == 5 || Beat == 9 || Beat == 10;
	default: return Beat == 2 || Beat == 5;
	}
}

bool ARLOverloadRallyBoss::IsHeavyBeat(int32 Beat) const
{
	return Beat == 3 || (HealthPhase() >= 3 && Beat == 6);
}

float ARLOverloadRallyBoss::PressureGap() const
{
	constexpr float Gaps[] = {650.f, 550.f, 475.f, 425.f};
	return Gaps[HealthPhase() - 1];
}

bool ARLOverloadRallyBoss::IsPlayerPinned(const APawn& Player, const FVector& Away) const
{
	const FVector Start = Player.GetActorLocation();
	const auto Shape = FCollisionShape::MakeCapsule(Player.GetSimpleCollisionRadius(), Player.GetSimpleCollisionHalfHeight() - 2.f);
	return GetWorld()->SweepTestByObjectType(Start, Start + Away * 180., FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldStatic), Shape, FCollisionQueryParams(SCENE_QUERY_STAT(RallyPin), false, &Player));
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
	EnemyMovementComponent->SetFacingLocked(false);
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
	if (ReturnGuide) { ReturnGuide->SetVisibility(false); }
	if (ReturnTarget) { EnemyMovementComponent->SetFacingLocked(false); }
	ReturnTarget.Reset();
	bCoursePending = false;
	bPulsePending = false;
	bEscapeWarning = false;
	bWeakenedShot = false;
	EscapeTravel = FVector::ZeroVector;
	RetreatAxis = FVector::ZeroVector;
	WallTime = PerfectTime = -1.;
	WallStrength = 0.f;
	if (WallBurst) { WallBurst->SetVisibility(false); }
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
			It->ReturnForCleanup();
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
	const bool bChargingBarrier = Phase == EPhase::Combat;
	const float TargetProgress = bChargingBarrier ? FMath::Min(1.f, RallyDamage / GetRallyDamageThreshold()) :
		static_cast<float>(OverloadCount) / FullWarningCount;
	if (ShieldTintProgress == TargetProgress) { return; }
	constexpr float SecondsPerReturn = 0.15f;
	ShieldTintProgress = FMath::FInterpConstantTo(ShieldTintProgress, TargetProgress, DeltaSeconds,
		1.0f / (FullWarningCount * SecondsPerReturn));
	const float Glow = Phase == EPhase::Rally && HealthPhase() == 4 ? 1.f + ShieldTintProgress * 1.8f : 1.f;
	ShieldComponent->SetPersonalColor(FLinearColor::LerpUsingHSV(ShieldColor, bChargingBarrier ? FLinearColor(2.f, 1.6f, 2.f) : FLinearColor(1, 0.24f, 0.02f), ShieldTintProgress) * Glow);
}

FVector ARLOverloadRallyBoss::AimRallyShot(ARLProjectile& Shot, const APawn& Player) const
{
	const FVector Offset = ReturnTarget.Get(Player.GetActorLocation()) - GetActorLocation();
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
		AddCharge(*Projectile.GetInstigator(), Projectile.GetActorLocation(), Projectile.GetDamageAmount());
		if (Attack == EAttack::Gravity && PatternStep > 0 && Projectile.WasPerfectParried() && ++GravityHits == 2)
		{
			FinishPattern(GetWorld()->GetTimeSeconds(), .65f);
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
	ReturnTarget.Reset();
	const bool bPerfect = Projectile.WasPerfectParried();
	OverloadCount = NextOverload(bPerfect);
	PerfectStreak = bPerfect ? PerfectStreak + 1 : 0;
	if (PerfectStreak == 2)
	{
		bWeakenHeavy = true;
		PerfectStreak = 0;
	}
	if (OverloadCount >= GetRequiredReturns())
	{
		FRLPlaytest::Event(this, TEXT("rally_win"));
		EnterExposed();
		URLCampaignVera::Cue(this, TEXT("R03Stagger"));
		return true;
	}
	if (auto* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		StartCounter(Projectile, *Player, GetWorld()->GetTimeSeconds());
	}
	else { Projectile.ReturnToPool(); }
	return true;
}

void ARLOverloadRallyBoss::FireVolley(const FVector& Direction, int32 Count, float Spacing, APawn* HomingTarget, float FixedSpeed)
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
			if (FixedSpeed > 0.f) { Shot->SetProjectileSpeed(FixedSpeed, Ray); }
			else if (IsOvercharged()) { Shot->SetProjectileSpeed(Shot->GetBaseSpeed() * 1.2f, Ray); }
			if (HomingTarget) { Shot->GetSpecialComponent()->ConfigureOrbitShot(*HomingTarget); }
			else if (GravityCamera.IsValid() && Attack == EAttack::Gravity && Count == 1 &&
				PatternStep >= 1 && PatternStep <= UE_ARRAY_COUNT(GravityBalls))
			{
				GravityBalls[PatternStep - 1] = {Shot, Shot->GetLaunchSerial()};
			}
		}
	}
	Punch(0.55f);
	AttackComponent->PlayLaunchSound(RallyDefinition, GetActorLocation());
}

void ARLOverloadRallyBoss::UpdateBacklash(APawn& Player, float Now)
{
	if (Backlash == EBacklash::Windup)
	{
		const float Charge = 1.f - FMath::Clamp((NextActionTime - Now) / .6f, 0.f, 1.f);
		ShowArcs(GetActorLocation(), Charge);
		ShieldComponent->SetPersonalColor(FLinearColor(1.f, .01f, .38f) * (1.f + Charge * 2.f));
		if (Now < NextActionTime) { return; }
		ClearCues();
		OverchargeEnd = Now + 8.f;
		FireVolley(PendingDirection, BacklashTier == 4 ? 11 : 7, 10.f, nullptr, 960.f);
		GuidedBurstTime = Now + 4.f;
		// Keep the eight-second retry clock running while the player escapes the fan.
		Backlash = EBacklash::Retarget;
		NextActionTime = Now + .45f;
		return;
	}
	else if (Backlash == EBacklash::Retarget)
	{
		if (Now < NextActionTime) { return; }
		const FVector Escape = (Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (!Escape.IsNearlyZero()) { PendingDirection = Escape; }
		ShowLane(GetActorLocation(), GetActorLocation() + PendingDirection * 2400.f, 15.f);
		NextActionTime = Now + BacklashLockSeconds;
		Backlash = EBacklash::Locked;
		return;
	}
	else if (Backlash == EBacklash::Locked)
	{
		ShowArcs(GetActorLocation(), 1.f - FMath::Clamp((NextActionTime - Now) / BacklashLockSeconds, 0.f, 1.f));
		if (Now < NextActionTime) { return; }
		ClearCues();
		FireVolley(PendingDirection, 3, 8.f, nullptr, 1250.f);
		FRLPlaytest::Event(this, TEXT("rally_backlash_followup"), BacklashTier);
		Backlash = BacklashTier >= 2 ? EBacklash::Pulse : EBacklash::None;
	}
	else if (Backlash == EBacklash::Pulse)
	{
		if (Now < NextActionTime) { return; }
		if (auto* Ring = PrepareScriptedRingAttack())
		{
			if (Ring->StartRallyPulse(FVector::Dist2D(Player.GetActorLocation(), GetActorLocation()), true))
			{
				OrdinaryRings.Add(Ring);
			}
			else { Ring->ReturnToPool(); }
		}
		Backlash = BacklashTier >= 3 ? EBacklash::Guided : EBacklash::None;
	}
	else
	{
		if (Now < NextActionTime) { return; }
		FireVolley((Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), BacklashTier == 4 ? 4 : 2, 24.f, &Player);
		Backlash = EBacklash::None;
	}
	NextActionTime = Now + (Backlash == EBacklash::Pulse ? .55f : .85f);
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
		if (Charge >= 0.f)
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

float ARLOverloadRallyBoss::MeasureTravel(const FVector& Ray, float Distance, FHitResult* OutWall) const
{
	const FVector Start = GetActorLocation();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RallyTravel), false, this);
	const auto Shape = FCollisionShape::MakeCapsule(GetSimpleCollisionRadius(), GetSimpleCollisionHalfHeight() - 2.f);
	FHitResult Hit;
	if (!GetWorld()->SweepSingleByObjectType(Hit, Start, Start + Ray * Distance,
		FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), Shape, Query)) { return Distance; }
	if (OutWall) { *OutWall = Hit; }
	return FMath::Max(0.f, Hit.Distance - 4.f);
}

void ARLOverloadRallyBoss::FinishRetreat(const FHitResult& Wall)
{
	const FVector Axis = RetreatAxis;
	RetreatAxis = FVector::ZeroVector;
	const bool bConsecutive = bLastReturnHitWall;
	bLastReturnHitWall = false;
	if (!Wall.bBlockingHit || !Wall.GetComponent() || Wall.GetComponent()->GetCollisionObjectType() != ECC_WorldStatic ||
		FMath::Abs(Wall.ImpactNormal.Z) > .65 || Axis.Dot(Wall.ImpactNormal) >= 0.) { return; }

	// Lateral travel during Shift is not part of the knockback distance.
	const float Distance = (GetActorLocation() - RetreatStart).Dot(Axis);
	WallStrength = FMath::Clamp(1.f - Distance / PerfectRetreatDistance, 0.f, 1.f);
	if (WallStrength <= 0.f) { return; }
	ShowWallImpact(Wall);
	bLastReturnHitWall = !bConsecutive;
	if (bConsecutive) { QueueWallEscape(Wall.ImpactNormal.GetSafeNormal2D()); }
}

void ARLOverloadRallyBoss::QueueWallEscape(const FVector& Normal)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) { return; }
	const FVector Gap = Player->GetActorLocation() - GetActorLocation();
	const FVector Tangent = FVector::CrossProduct(FVector::UpVector, Normal);
	FVector Best = FVector::ZeroVector;
	float BestDistance = 0.f;
	auto Consider = [&](const FVector& Ray)
	{
		// Discard routes that would immediately be clipped by the rally spacing rule.
		const double Approach = Ray.Dot(Gap.GetSafeNormal2D());
		const float Limit = Approach > 0. ? FMath::Clamp((Gap.Size2D() - PressureGap()) / Approach, 0., 1200.) : 1200.;
		if (Limit <= BestDistance) { return; }
		const float Available = MeasureTravel(Ray, Limit);
		if (Available > BestDistance)
		{
			BestDistance = Available;
			Best = Ray;
		}
	};
	Consider(Tangent);
	Consider(-Tangent);
	if (BestDistance < 600.f)
	{
		Consider((Normal + Tangent).GetSafeNormal());
		Consider((Normal - Tangent).GetSafeNormal());
	}
	if (BestDistance < 60.f) { return; }
	// Compare beyond the landing point so the boss favours open space without overshooting the frame.
	EscapeTravel = Best * FMath::Min(BestDistance, 650.f);
	EscapeAt = GetWorld()->GetTimeSeconds() + EscapePause;
	const int32 Stage = HealthPhase();
	const bool bDelayed = Stage == 4 && FMath::RandBool();
	EscapeAimTime = Stage == 1 ? .25f : Stage == 2 ? .16f : bDelayed ? .34f : .06f;
	bEscapeWarning = true;
	// Never shorten a ring telegraph or the last counter. A fast heavy still has to be returned.
	const float Release = float(EscapeAt) + EscapeDuration + EscapeAimTime;
	NextActionTime = Stage == 1 || Counter == ECounter::Final || bPulsePending
		? FMath::Max(NextActionTime, Release) : Release;
}

void ARLOverloadRallyBoss::StartTravel(const FVector& Direction, float Distance, float Duration, bool bSide, FHitResult* OutWall)
{
	TravelSeconds = 0.f;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction);
	for (int32 Attempt = 0; Attempt < (bSide ? 2 : 1); ++Attempt)
	{
		const FVector Ray = bSide ? Side * (bStrafeLeft ? -1. : 1.) : Direction;
		if (bSide) { bStrafeLeft = !bStrafeLeft; }
		const float Available = MeasureTravel(Ray, Distance, OutWall);
		if (Available < 60.f) { continue; }
		TravelVelocity = Ray * (Available / Duration);
		TravelSeconds = Duration;
		return;
	}
}

void ARLOverloadRallyBoss::AdvanceTravel(float Dt, APawn& Player)
{
	if (!EscapeTravel.IsNearlyZero() && GetWorld()->GetTimeSeconds() >= EscapeAt)
	{
		TravelVelocity = EscapeTravel / EscapeDuration;
		TravelSeconds = EscapeDuration;
		EscapeTravel = FVector::ZeroVector;
		NextActionTime = FMath::Max(NextActionTime, float(GetWorld()->GetTimeSeconds()) + EscapeDuration + EscapeAimTime);
	}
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
		const double Excess = Delta.Dot(Axis) - FMath::Max(0., Gap.Size2D() - PressureGap());
		if (Excess > 0.) { Delta -= Axis * Excess; }
	}
	AddActorWorldOffset(Delta, true, &Hit);
	if (Hit.bBlockingHit) { TravelSeconds = 0.f; }
	if (!RetreatAxis.IsNearlyZero() && TravelSeconds <= 0.f)
	{
		FinishRetreat(Hit.bBlockingHit ? Hit : RetreatWall);
	}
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

void ARLOverloadRallyBoss::SelectChainAttack()
{
	static constexpr EAttack Chains[][3] = {
		{EAttack::Strafe, EAttack::Dash, EAttack::Combo},
		{EAttack::Slam, EAttack::Rings, EAttack::Fan},
		{EAttack::Fan, EAttack::Strafe, EAttack::Dash},
		{EAttack::Dash, EAttack::Combo, EAttack::Slam}
	};
	ChainIndex %= UE_ARRAY_COUNT(Chains);
	Attack = Chains[ChainIndex][ChainStep];
}

void ARLOverloadRallyBoss::SelectPattern()
{
	// Each cycle opens with a signature move. A regular chain counts as one pattern.
	const int32 Stage = HealthPhase();
	const int32 Slot = CompletedPatterns % PatternGoal();
	if (Slot == 0) { Attack = Stage == 1 ? EAttack::Orbit : Stage == 3 ? EAttack::Dash : EAttack::Gravity; }
	else if (Slot == 2) { Attack = Stage == 3 ? EAttack::Gravity : EAttack::Orbit; }
	else if (Stage == 1) { Attack = static_cast<EAttack>(ChainIndex % 5); }
	else { SelectChainAttack(); }
}

void ARLOverloadRallyBoss::FinishCombo(float Now)
{
	if (bDashCombo)
	{
		// Resume the dash finisher after the sweep has faded.
		Attack = EAttack::Dash;
		PatternStep = 2;
		NextActionTime = Now + .45f;
		return;
	}
	FinishPattern(Now, .95f);
}

void ARLOverloadRallyBoss::FinishPattern(float Now, float Delay)
{
	if (Attack == EAttack::Gravity && PatternStep > 0)
	{
		const auto* Hero = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (Hero && PlayerHealthAtGravityStart > 0.f && Hero->GetCurrentHealth() >= PlayerHealthAtGravityStart)
		{
			URLCampaignVera::Cue(this, TEXT("R03Pull"));
		}
	}
	TravelSeconds = 0.f;
	PatternStep = 0;
	const int32 Stage = HealthPhase();
	const bool bRegular = CompletedPatterns % PatternGoal() == 1;
	if (Attack == EAttack::Orbit || Attack == EAttack::Gravity) { ClearSpecial(); }
	const bool bSweptAfterDash = bDashCombo;
	bDashCombo = false;
	const int32 ChainLength = Stage == 4 ? 3 : 2;
	if (bRegular && Stage > 1 && ++ChainStep < ChainLength)
	{
		NextActionTime = Now + AttackInterval(Attack == EAttack::Rings ? 1.25f : Stage == 2 ? .48f : .32f);
		SelectChainAttack();
		if (!bSweptAfterDash || Attack != EAttack::Combo) { return; }
		// The close-range follow-up already consumed the chain's melee slot.
		if (++ChainStep < ChainLength)
		{
			SelectChainAttack();
			return;
		}
	}
	if (bRegular) { ++ChainIndex; }
	ChainStep = 0;
	++CompletedPatterns;
	// Leave one complete attack before the final serve so the charge remains audible.
	if (Stage == 4 && !bRetry && CompletedPatterns == PatternGoal() - 1)
	{
		URLCampaignVera::Cue(this, TEXT("R03Final"));
	}
	SelectPattern();
	NextActionTime = Now + AttackInterval(Delay);
}

void ARLOverloadRallyBoss::UpdateOrdinaryCombat(APawn& Player, float Now)
{
	const FVector Offset = Player.GetActorLocation() - GetActorLocation();
	const FVector Aim = Offset.GetSafeNormal2D();
	if (CompletedPatterns >= (bRetry ? 2 : PatternGoal()) && ChainStep == 0 && PatternStep == 0 && RallyDamage >= GetRallyDamageThreshold())
	{
		if (IsOvercharged())
		{
			NextActionTime = OverchargeEnd;
			return;
		}
		if (PrepareRallyShot(Player))
		{
			const int32 Bonus = !bRetry && RallyDamage >= GetRallyDamageThreshold() + 4.f ? 1 : 0;
			OverloadCount = FMath::Min(GetRequiredReturns() - 1, OverloadCount + Bonus);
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
	const bool bInReach = Offset.SizeSquared2D() <= FMath::Square(SweepRadius) && !Aim.IsNearlyZero();
	if (Attack == EAttack::Dash && PatternStep == 2 && !bDashCombo && bInReach)
	{
		ClearCues();
		bDashCombo = true;
		Attack = EAttack::Combo;
		PatternStep = 0;
	}
	if (HealthPhase() == 1 && Attack != EAttack::Orbit && !bUsedCombo && PatternStep == 0 && bInReach)
	{
		Attack = EAttack::Combo;
		bUsedCombo = true;
	}
	switch (Attack)
	{
	case EAttack::Orbit:
	case EAttack::Gravity:
		StepSpecial(Player, Now);
		break;
	case EAttack::Combo:
		if (PatternStep % 2 == 0)
		{
			if (!bInReach)
			{
				FinishCombo(Now);
				return;
			}
			PendingDirection = Aim;
			SetActorRotation(PendingDirection.Rotation());
			CounterStart = Now;
			NextActionTime = Now + (PatternStep == 0 ? .6f : .42f);
			BeginSweep(Now);
			++PatternStep;
			break;
		}
		ClearCues();
		SweepImpact = Now;
		if (SweepSound) { UGameplayStatics::PlaySoundAtLocation(this, SweepSound, GetActorLocation(), 1.1f, PatternStep == 1 ? .82f : .96f); }
		else { AttackComponent->PlayLaunchSound(RallyDefinition, GetActorLocation()); }
		if (bInReach && Aim.Dot(PendingDirection) >= FMath::Cos(FMath::DegreesToRadians(double(SweepHalfAngle))))
		{
			auto* Character = Cast<ARLPlayerCharacter>(&Player);
			if (Character && Character->IsRolling()) { Character->TryRewardPerfectDodge(1.f); }
			else if (UGameplayStatics::ApplyDamage(&Player, 1.f, GetController(), this, nullptr) > 0.f && Character)
			{
				Character->LaunchCharacter(Aim * 680., true, false);
			}
		}
		if (PatternStep == 3) { FinishCombo(Now); }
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
		else { NextActionTime = Now + AttackInterval(0.23f); }
		break;
	case EAttack::Rings:
		if (auto* Ring = PrepareScriptedRingAttack())
		{
			if (Ring->StartAttackAtSpeed(PatternStep == 0 ? 1.15f : 0.92f)) { OrdinaryRings.Add(Ring); }
			else { Ring->ReturnToPool(); }
		}
		if (++PatternStep == 2) { FinishPattern(Now, 2.75f); }
		else { NextActionTime = Now + AttackInterval(1.9f); }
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
			if (HealthPhase() >= 2 && PatternStep == 2)
			{
				Punch(1.f);
				if (auto* Ring = PrepareScriptedRingAttack())
				{
					if (Ring->StartAttackAtSpeed(1.1f)) { OrdinaryRings.Add(Ring); }
					else { Ring->ReturnToPool(); }
				}
				PatternStep = 3;
				NextActionTime = Now + .68f;
				break;
			}
			FireVolley(Aim, 12, 30.f);
			FinishPattern(Now, 1.5f);
		}
		break;
	case EAttack::Fan:
		if (PatternStep == 0) { PendingDirection = Aim; }
		FireVolley(PendingDirection.RotateAngleAxis(PatternStep == 1 ? 7.f : 0.f, FVector::UpVector), 7, 14.f);
		if (++PatternStep == 3) { FinishPattern(Now, 2.f); }
		else { NextActionTime = Now + AttackInterval(0.52f); }
		break;
	}
}

ARLOverloadRallyBoss::ECounter ARLOverloadRallyBoss::ChooseCounter() const
{
	if (OverloadCount == GetRequiredReturns() - 1) { return ECounter::Final; }
	if (IsHeavyBeat(OverloadCount) || NormalStreak >= 2) { return ECounter::Heavy; }
	if (HealthPhase() >= 3 && OverloadCount == 4) { return ECounter::Shift; }
	return ECounter::Quick;
}

float ARLOverloadRallyBoss::LimitRallySpeed(const ARLProjectile& Shot, const APawn& Player, float Speed) const
{
	const auto* Character = Cast<ARLPlayerCharacter>(&Player);
	const auto* Parry = Character ? Character->GetParryComponent() : nullptr;
	const float Range = Parry ? Parry->GetReflectionRange() : Player.GetSimpleCollisionRadius();
	float Runway = FVector::Dist2D(Shot.GetActorLocation(), Player.GetActorLocation()) - Range;
	if (ReturnTarget) { Runway = FMath::Min(Runway, float(FVector::Dist2D(Shot.GetActorLocation(), *ReturnTarget) - Range)); }
	return FMath::Min(Speed, FMath::Max(OpeningSpeed * .5f, Runway / MinimumFlightTime));
}

void ARLOverloadRallyBoss::StartCounter(ARLProjectile& Shot, APawn& Player, float Now)
{
	NormalStreak = Shot.WasPerfectParried() ? 0 : NormalStreak + 1;
	const bool bPress = NormalStreak == 2;
	Counter = ChooseCounter();
	if (bPress) { NormalStreak = 0; }
	bCoursePending = IsCourseBeat(OverloadCount) && Counter != ECounter::Final;
	bFinishFlash = false;
	bReleaseCue = false;
	bFeint = HealthPhase() >= 3 && Counter == ECounter::Heavy && FMath::RandBool();
	const bool bPower = Counter == ECounter::Heavy || Counter == ECounter::Final;
	constexpr float PhaseBonus[] = {0.f, 195.f, 390.f, 520.f};
	bWeakenedShot = bPower && bWeakenHeavy;
	if (bWeakenedShot) { bWeakenHeavy = false; }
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
	case ECounter::Heavy: Delay = FMath::FRandRange(0.6f, 1.0f) + (bFeint ? URLRallyFocusComponent::FeintDelay : 0.f); break;
	case ECounter::Shift: Delay = FMath::FRandRange(0.56f, 0.8f); break;
	case ECounter::Quick: break;
	}
	const bool bFinisher = bFinal && HealthPhase() == 4;
	bPulsePending = OverloadCount == 2 || (HealthPhase() == 4 && (OverloadCount == 5 || OverloadCount == 10)) || bFinisher;
	NextActionTime = Now + AttackInterval(Delay);
	// A moving boss locks the course only at the end of travel. Start its ring at that point too.
	if (!bCoursePending && bPulsePending && !BeginCounterPulse(Now)) { Shot.ReturnToPool(); return; }
	Shot.RestartLifetime(5.f + NextActionTime - Now);
	Shot.GetVisualComponent()->ApplySpecialColor(FLinearColor(0.62f, 0.07f, 1.f), bPower ? 12.f : 7.f);
	const FVector Gap = Player.GetActorLocation() - GetActorLocation();
	const FVector Aim = Gap.GetSafeNormal2D();
	constexpr float AdvanceBonus[] = {0.f, 60.f, 110.f, 160.f};
	const float Advance = FMath::Min(AdvanceDistance + AdvanceBonus[HealthPhase() - 1] + (bPress ? 120.f : 0.f),
		FMath::Max(0.f, float(Gap.Size2D()) - PressureGap()));
	const float Travel = Shot.WasPerfectParried() ? -PerfectRetreatDistance : Advance;
	const bool bRetreat = Shot.WasPerfectParried() && PerfectRetreatDistance > 0.f;
	if (!bRetreat) { bLastReturnHitWall = false; }
	RetreatAxis = bRetreat ? -Aim : FVector::ZeroVector;
	RetreatStart = GetActorLocation();
	RetreatWall = FHitResult();
	if (bRetreat) { PerfectTime = Now; }
	const bool bPinned = !bRetreat && IsPlayerPinned(Player, Aim);
	if ((HealthPhase() >= 3 && OverloadCount == 4) || bPinned || (bCoursePending && HealthPhase() >= 3 && OverloadCount == 5))
	{
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Aim);
		const float Distance = FMath::FRandRange(500.f, 750.f);
		const float Left = MeasureTravel(-Side, Distance);
		const float Right = MeasureTravel(Side, Distance);
		if (FMath::Abs(Left - Right) > 140.f) { bStrafeLeft = Left > Right; }
		StartTravel(Aim, Distance, .4f, true);
		if (TravelSeconds > 0.f)
		{
			if (!bPinned) { TravelVelocity += Aim * (Travel / TravelSeconds); }
			NextActionTime = FMath::Max(NextActionTime, Now + TravelSeconds + .22f);
		}
	}
	if (!bPinned && TravelSeconds <= 0.f && !FMath::IsNearlyZero(Travel))
	{
		StartTravel(Travel < 0.f ? -Aim : Aim, FMath::Abs(Travel), FMath::Min(.32f, Delay * .8f), false,
			bRetreat ? &RetreatWall : nullptr);
	}
	if (bRetreat && TravelSeconds <= 0.f) { FinishRetreat(RetreatWall); }
	if (bPower && RallyChargeSound)
	{
		ChargeAudio = UGameplayStatics::SpawnSoundAtLocation(this, RallyChargeSound, GetActorLocation(),
			FRotator::ZeroRotator, bFinisher ? 1.3f : 1.f, bFinisher ? .58f : bFinal ? .75f : 1.f);
	}
}

bool ARLOverloadRallyBoss::BeginCounterPulse(float Now)
{
	const float Duration = Focus.IsValid() ? Focus->BeginDodgeBeat() : 0.f;
	if (Duration <= 0.f) { return false; }
	NextActionTime = FMath::Max(NextActionTime, Now + Duration);
	return true;
}

void ARLOverloadRallyBoss::LockCourse(ARLProjectile& Shot, APawn& Player, float Now)
{
	bCoursePending = false;
	CounterStart = Now;
	auto* Hero = Cast<ARLPlayerCharacter>(&Player);
	if (Hero && Hero->GetParryComponent() && LaneMesh && RallyDefinition && RallyDefinition->HostileMaterial)
	{
		constexpr double Offsets[] = {350., 380., 410., 450.};
		const double Offset = FMath::Max(Offsets[HealthPhase() - 1], Hero->GetParryComponent()->GetReflectionRange() + 100.);
		const double Speed = Hero->GetCharacterMovement()->MaxWalkSpeed;
		const double FirstSide = LastCourseSide ? -LastCourseSide : (FMath::RandBool() ? 1. : -1.);
		if (Speed > 0. && Offset <= 450. && Offset / Speed <= 1.5)
		{
			ReturnTarget = RLRallyLane::FindTarget(*Hero, Shot, GetActorLocation(), Offset, FirstSide);
			if (ReturnTarget)
			{
				const FVector Direction = AimRallyShot(Shot, Player);
				LastCourseSide = FVector::CrossProduct(Player.GetActorLocation() - GetActorLocation(), Direction).Z > 0. ? 1 : -1;
				EnemyMovementComponent->SetFacingLocked(true);
				SetActorRotation(Direction.Rotation());
				RLRallyLane::Show(*this, *LaneMesh, *RallyDefinition->HostileMaterial, Shot.GetActorLocation(), *ReturnTarget, ReturnGuide);
				NextActionTime = FMath::Max(NextActionTime, Now + float(Offset / Speed) + .25f);
				FRLPlaytest::Event(this, bPulsePending ? TEXT("rally_course_roll") : TEXT("rally_course"), OverloadCount);
			}
		}
	}
	if (!ReturnTarget)
	{
		NextActionTime = FMath::Max(NextActionTime, Now + .45f);
		FRLPlaytest::Event(this, TEXT("rally_course_blocked"), OverloadCount);
	}
	if (bPulsePending && !BeginCounterPulse(Now)) { Shot.ReturnToPool(); }
}

void ARLOverloadRallyBoss::UpdateCounter(ARLProjectile& Shot, APawn& Player, float Now)
{
	if (bCoursePending)
	{
		if (TravelSeconds > 0.f || !EscapeTravel.IsNearlyZero() || RecoilSeconds > 0.f)
		{
			AimRallyShot(Shot, Player);
			return;
		}
		LockCourse(Shot, Player, Now);
		if (!HasLiveRallyShot()) { return; }
	}
	if (bPulsePending && Focus.IsValid() && Focus->HasDodgedBeat())
	{
		// A successful roll cannot be followed by a shot while its montage still blocks the bat.
		NextActionTime = FMath::Max(NextActionTime, Now + .35f);
		const auto* Hero = Cast<ARLPlayerCharacter>(&Player);
		if (!Hero || !Hero->IsRolling()) { bPulsePending = false; }
	}
	const bool bFinal = Counter == ECounter::Final;
	const bool bPower = bFinal || Counter == ECounter::Heavy;
	const float Alpha = FMath::Clamp((Now - CounterStart) / (NextActionTime - CounterStart), 0.f, 1.f);
	const FVector Direction = AimRallyShot(Shot, Player);
	const FVector Muzzle = Shot.GetActorLocation();
	const bool bFinisher = bFinal && HealthPhase() == 4;
	if (!bReleaseCue && (bPower || ReturnTarget.IsSet() || bEscapeWarning || Counter == ECounter::Shift) && NextActionTime - Now <= .22f)
	{
		bReleaseCue = true;
		bEscapeWarning = false;
		Shot.GetVisualComponent()->ApplySpecialColor(FLinearColor(1.f, .68f, 1.f), 18.f);
		if (RallyChargeSound) { UGameplayStatics::PlaySoundAtLocation(this, RallyChargeSound, Muzzle, .8f, 1.65f); }
	}
	const float Size = bFinisher ? 2.35f : (bFinal ? 1.85f : 1.35f);
	if (bPower)
	{
		const float Scale = !bFeint ? 1.f : URLRallyFocusComponent::FeintScale(NextActionTime - Now);
		Shot.GetVisualMesh()->SetRelativeScale3D(ChargeScale * (FMath::Lerp(1.f, Size, Alpha) * Scale));
		if (!ReturnTarget) { ShowLane(Muzzle, Muzzle + Direction * FVector::Dist2D(Muzzle, Player.GetActorLocation()), 5.f + Alpha * 6.f); }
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
	const float Speed = LimitRallySpeed(Shot, Player, PendingSpeed) * (bWeakenedShot ? .8f : 1.f);
	const TOptional<FVector> Intercept = ReturnTarget;
	ClearCues();
	ReturnTarget = Intercept;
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
	if (!Player) { StopGravityView(); return; }
	if (GravityCamera.IsValid()) { UpdateGravityView(*Player, Now, DeltaSeconds); }
	if (Backlash != EBacklash::None)
	{
		UpdateBacklash(*Player, Now);
		return;
	}
	if (IsOvercharged() && Now >= OverchargeEnd)
	{
		OverchargeEnd = GuidedBurstTime = 0.f;
		ShieldComponent->SetPersonalColor(ShieldColor);
		ShieldTintProgress = 0.f;
	}
	if (IsOvercharged() && GuidedBurstTime > 0.f && Now >= GuidedBurstTime)
	{
		GuidedBurstTime = 0.f;
		FireVolley((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), 2, 24.f, Player);
	}
	if (!IsOvercharged() && (Phase != EPhase::Rally || Counter != ECounter::Final)) { UpdateShieldTint(DeltaSeconds); }
	const bool bCanDodge = Phase == EPhase::Combat && TravelSeconds <= 0.f &&
		PatternStep > 0 && Attack != EAttack::Dash && Attack != EAttack::Combo && Attack != EAttack::Slam &&
		Attack != EAttack::Orbit && Attack != EAttack::Gravity && RallyDamage < GetRallyDamageThreshold();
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
		if (PatternStep > 0) { UpdateSpecial(*Player, Now, DeltaSeconds); }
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
		if (!RallyShot->IsReflected() || RallyShot->GetInstigator() != Player)
		{
			if (!ReturnTarget || FVector::DotProduct(RallyShot->GetActorLocation() - *ReturnTarget,
				RallyShot->GetVelocity().GetSafeNormal2D()) <= 180.) { return; }
		}
		else
		{
			const FVector Origin = Player->GetActorLocation();
			if (FVector::DistSquared2D(Origin, RallyShot->GetActorLocation()) <= FVector::DistSquared2D(Origin, GetActorLocation())) { return; }
		}
		// A missed intercept and a return past the boss use the same failure path.
		RallyShot->ReturnToPool();
	}
	const bool bFailed = Phase == EPhase::Rally || Phase == EPhase::OpeningShot;
	RallyShot.Reset();
	RallyShotSerial = 0;
	ClearCues();
	if (bFailed) { FRLPlaytest::Event(this, TEXT("rally_fail"), static_cast<float>(Phase == EPhase::OpeningShot ? 0 : OverloadCount)); }
	if (Focus.IsValid()) { Focus->ReleaseAfter(0.25f); }
	if (!bFailed)
	{
		BeginOrdinaryCombat(.85f);
		RallyDamage = GetRallyDamageThreshold();
		return;
	}

	// Use progress before the loss. The last health phase always has the full response.
	if (HealthPhase() == 4) { URLCampaignVera::Cue(this, TEXT("R03RetryLate")); }
	URLCampaignVera::Cue(this, TEXT("R03Punish"));
	BacklashTier = HealthPhase() == 4 ? 4 : OverloadCount * 3 >= GetRequiredReturns() * 2 ? 3 :
		OverloadCount * 3 >= GetRequiredReturns() ? 2 : 1;
	OverloadCount = FMath::Max(0, OverloadCount - 3);
	CompletedPatterns = 0;
	bRetry = true;
	BeginOrdinaryCombat(.6f);
	RallyDamage = GetRallyDamageThreshold() * .5f;
	Backlash = EBacklash::Windup;
	PendingDirection = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (PendingDirection.IsNearlyZero()) { PendingDirection = FVector::ForwardVector; }
	ShowLane(GetActorLocation(), GetActorLocation() + PendingDirection * 2400.f, 9.f);
	if (RallyChargeSound) { ChargeAudio = UGameplayStatics::SpawnSoundAtLocation(this, RallyChargeSound, GetActorLocation()); }
}

void ARLOverloadRallyBoss::Die()
{
	StopRallyEncounter();
	Super::Die();
}
