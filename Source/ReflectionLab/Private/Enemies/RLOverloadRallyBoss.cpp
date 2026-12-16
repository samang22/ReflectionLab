#include "Enemies/RLOverloadRallyBoss.h"

#include "Combat/RLExpandingRingAttack.h"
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
#include "Kismet/GameplayStatics.h"

ARLOverloadRallyBoss::ARLOverloadRallyBoss()
{
	Evasion = CreateDefaultSubobject<URLProjectileEvasionComponent>(TEXT("ProjectileEvasion"));
	StaggerPresentation = CreateDefaultSubobject<URLExplosiveBossPresentationComponent>(TEXT("RallyStaggerPresentation"));
}

void ARLOverloadRallyBoss::StartRallyEncounter(URLProjectileDefinitionDataAsset* Definition)
{
	StopRallyEncounter();
	RallyDefinition = Definition;
	SetTutorialCombatControlled(true);
	SetTutorialMovementLocked(true);
	ShieldComponent->SetFadeInSeconds(StaggerPresentation->GetShieldFadeInSeconds());
	BeginOrdinaryCombat(0.65f);
}

void ARLOverloadRallyBoss::StopRallyEncounter()
{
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
	SetShieldEmitter(false);
	SetRequiresBatHit(false);
	OverloadCount = 0;
	ShieldTintProgress = 0.0f;
	ShieldComponent->SetPersonalColor(ShieldColor);
	PendingSpeed = 0.0f;
	PendingDirection = FVector::ZeroVector;
}

void ARLOverloadRallyBoss::BeginOrdinaryCombat(float Delay)
{
	Phase = EPhase::Combat;
	OrdinaryAttackIndex = 0;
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
	Phase = EPhase::Exposed;
	SetShieldEmitter(false);
	StaggerPresentation->StartStagger();
	NextActionTime = GetWorld()->GetTimeSeconds() + ExposedSeconds;
}

void ARLOverloadRallyBoss::FadeOrdinaryRing()
{
	if (auto* Ring = OrdinaryRing.Get(); Ring && Ring->IsPoolActive() && Ring->GetOwner() == this)
	{
		Ring->BeginFadeOut();
	}
	OrdinaryRing.Reset();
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
	ShieldComponent->SetPersonalColor(FLinearColor::LerpUsingHSV(ShieldColor, FLinearColor(1, 0.24f, 0.02f), ShieldTintProgress));
}

FVector ARLOverloadRallyBoss::ChooseReturnDirection(const APawn& Player, const FVector& ShotLocation) const
{
	const FVector Target(Player.GetActorLocation().X, Player.GetActorLocation().Y, ShotLocation.Z);
	const FVector Direct = (Target - ShotLocation).GetSafeNormal2D();
	const float Distance = FVector::Dist2D(ShotLocation, Target);
	const float Offset = ReturnLateralOffset * FMath::Clamp((Distance - 350.0f) / 500.0f, 0.0f, 1.0f);
	if (Direct.IsNearlyZero() || Offset <= 0.0f) { return Direct; }

	const FVector Side = FVector::CrossProduct(FVector::UpVector, Direct) * (OverloadCount % 2 ? 1.0f : -1.0f);
	const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RallyReturnLane), false, this);
	for (const float Sign : {1.0f, -1.0f})
	{
		const FVector Candidate = Target + Side * (Offset * Sign);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, Target, Candidate, Walls, Query) &&
			!GetWorld()->LineTraceSingleByObjectType(Hit, ShotLocation, Candidate, Walls, Query))
		{
			return (Candidate - ShotLocation).GetSafeNormal2D();
		}
	}
	return Direct;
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
	PendingDirection = Direction;
	RallyShot = Shot;
	RallyShotSerial = Shot->GetLaunchSerial();
	if (RallyChargeSound) { ChargeAudio = UGameplayStatics::SpawnSoundAtLocation(this, RallyChargeSound, Spawn); }
	return true;
}

void ARLOverloadRallyBoss::UpdateOrdinaryCombat(APawn& Player, float Now)
{
	if (OrdinaryAttackIndex < 2)
	{
		FireTutorialProjectile(RallyDefinition);
		++OrdinaryAttackIndex;
		NextActionTime = Now + 1.1f;
		return;
	}
	if (OrdinaryAttackIndex == 2)
	{
		if (auto* Ring = PrepareScriptedRingAttack(); Ring && Ring->StartAttack()) { OrdinaryRing = Ring; }
		++OrdinaryAttackIndex;
		NextActionTime = Now + 2.75f;
		return;
	}
	if (PrepareRallyShot(Player))
	{
		FadeOrdinaryRing();
		Phase = EPhase::Charging;
		NextActionTime = Now + 0.65f;
		return;
	}
	NextActionTime = Now + 0.25f;
}

bool ARLOverloadRallyBoss::TryHandleReflectedProjectile(ARLProjectile& Projectile)
{
	if (IsShieldEmitterActive() && Projectile.IsGuardProjectile())
	{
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
	++OverloadCount;
	if (OverloadCount >= GetRequiredReturns())
	{
		EnterExposed();
		return true;
	}
	PendingSpeed = FMath::Min(static_cast<float>(Projectile.GetTravelSpeed()) * FMath::Max(1.0f, ReturnSpeedMultiplier),
		FMath::Max(OpeningSpeed, MaximumReturnSpeed));
	const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	PendingDirection = Player ? ChooseReturnDirection(*Player, Projectile.GetActorLocation()) : FVector::ZeroVector;
	Projectile.HoldForBossReturn();
	if (!PendingDirection.IsNearlyZero()) { Projectile.SetActorRotation(PendingDirection.Rotation()); }
	NextActionTime = GetWorld()->GetTimeSeconds() + 0.2f;
	return true;
}

void ARLOverloadRallyBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Phase == EPhase::Inactive || !IsPoolActive() || IsSpawning()) { return; }
	if (!IsExposed()) { UpdateShieldTint(DeltaSeconds); }
	const float Now = GetWorld()->GetTimeSeconds();
	Evasion->UpdateDodge(*this, DeltaSeconds, Now, Phase == EPhase::Combat || Phase == EPhase::OpeningShot,
		DodgeDistance, DodgeDuration);
	if (Now < NextActionTime) { return; }
	if (IsExposed())
	{
		OverloadCount = 0;
		StaggerPresentation->StopStagger();
		ShieldTintProgress = 0.0f;
		ShieldComponent->SetPersonalColor(ShieldColor);
		BeginOrdinaryCombat(0.55f);
		return;
	}
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) { return; }
	if (Phase == EPhase::Combat)
	{
		if (!Evasion->IsDodging()) { UpdateOrdinaryCombat(*Player, Now); }
		return;
	}
	if (HasLiveRallyShot())
	{
		if (Phase == EPhase::Charging)
		{
			Phase = EPhase::OpeningShot;
			if (auto* Audio = ChargeAudio.Get()) { Audio->FadeOut(0.08f, 0.0f); }
			ChargeAudio.Reset();
			RallyShot->ReleaseBossRallyShot(PendingDirection, OpeningSpeed);
			if (RallyDefinition && RallyDefinition->LaunchSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, RallyDefinition->LaunchSound, GetActorLocation(),
					RallyDefinition->LaunchSoundVolume, RallyDefinition->LaunchSoundPitch);
			}
		}
		else if (PendingSpeed > 0.0f)
		{
			if (!RallyShot->ReturnFromBossRally(*this, PendingDirection, PendingSpeed)) { RallyShot->ReturnToPool(); }
			PendingSpeed = 0.0f;
			PendingDirection = FVector::ZeroVector;
		}
		return;
	}
	RallyShot.Reset();
	if (auto* Audio = ChargeAudio.Get()) { Audio->Stop(); }
	ChargeAudio.Reset();
	RallyShotSerial = 0;
	PendingSpeed = 0.0f;
	PendingDirection = FVector::ZeroVector;
	OverloadCount = FMath::Max(0, OverloadCount - 1);
	BeginOrdinaryCombat(0.75f);
}

void ARLOverloadRallyBoss::Die()
{
	StopRallyEncounter();
	Super::Die();
}
