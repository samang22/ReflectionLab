#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"
#include "Framework/PlayerController/RLLabTuning.h"
#include "Framework/RLPlaytest.h"

#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLRingAttackPoolSubsystem.h"
#include "Sound/SoundBase.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Components/SphereComponent.h"
#include "Components/TextRenderComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLAssaultEnemyComponent.h"
#include "Enemies/Components/RLMirrorEnemyComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Data/RLEnemyCombatRow.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLBossAimComponent.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

URLEnemyAttackComponent::URLEnemyAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URLEnemyAttackComponent::Configure(const FRLEnemyCombatRow& Config,
	TSubclassOf<ARLProjectile> NewProjectileClass, USceneComponent* NewMuzzlePoint, bool bAutoStart)
{
	StopFiring();
	ProjectileClass = NewProjectileClass;
	MuzzlePoint = NewMuzzlePoint;
	bAutoStartFiring = bAutoStart;
	AttackInterval = FMath::Max(0.1f, Config.AttackInterval);
	ShotsPerBurst = FMath::Max(1, Config.ShotsPerBurst);
	TimeBetweenShots = FMath::Max(0.01f, Config.TimeBetweenShots);
	InitialFireDelay = FMath::Max(0.0f, Config.InitialFireDelay);
	CacheBaseCombatValues();
	if (ProjectileClass && GetWorld())
	{
		if (URLProjectilePoolSubsystem* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>())
		{
			Pool->PrewarmPool(ProjectileClass, FMath::Max(0, Config.ProjectilePoolPrewarmCount));
		}
	}
}

void URLEnemyAttackComponent::ClearOvercharge()
{
	if (auto* Marker = ChargeMarker.Get()) { Marker->DestroyComponent(); }
	ChargeMarker.Reset();
	if (bOvercharged)
	{
		if (auto* Kit = GetOwner()->FindComponentByClass<URLEnemyKitComponent>(); Kit && Kit->GetRole() == ERLEnemyKit::Battery)
		{
			Kit->ResetKit();
		}
	}
	bOvercharged = false;
	bCounterSpent = false;
	TransferOrder = INDEX_NONE;
	EscortCounters.Reset();
}

void URLEnemyAttackComponent::ResetPoolState()
{
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(AutoFirePause); }
	bBatCounterEnabled = false;
	BatCounterShot.Reset();
	NextBatCounterTime = 0.;
	ClearOvercharge();
	CrossfireRoom.Reset();
	BankShotsUntilRing = 0;
	ClearCleanupPressure();
	AimMirror.Reset();
	SupportAttackRate = 1.0f;
	StopFiring();
	bExperimentAttackAllowed = true;
	bTutorialCombatControlled = false;
	ShotsFiredSinceActivation = 0;
	Cadence.ResetOverrides();
	NextRingAttackTime = 0.0;
}

void URLEnemyAttackComponent::ActivateForPool()
{
	ResetPoolState();
	RandomizePatternStart();
	if (bAutoStartFiring) { StartFiring(); }
}

void URLEnemyAttackComponent::DeactivateForPool()
{
	ResetPoolState();
	PatternShotOffset = 0;
	RingAttackRule = FRLRingAttackSpawnRule();
}

void URLEnemyAttackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(AutoFirePause); }
	StopFiring();
	OnFireShot.Unbind();
	OnShotSpawned.Unbind();
	OnShotPoseChanged.Unbind();
	OnAlternateAttack.Unbind();
	Super::EndPlay(EndPlayReason);
}

void URLEnemyAttackComponent::CacheBaseCombatValues()
{
	BaseAttackInterval = FMath::Max(0.1f, AttackInterval);
	BaseShotsPerBurst = FMath::Max(1, ShotsPerBurst);
	BaseTimeBetweenShots = FMath::Max(0.01f, TimeBetweenShots);
}

void URLEnemyAttackComponent::ApplyDifficultyPhase(const FRLDifficultyPhase& DifficultyPhase)
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return; }

	AttackInterval = BaseAttackInterval *
		FMath::Max(0.1f, DifficultyPhase.AttackIntervalMultiplier);
	ShotsPerBurst = DifficultyPhase.ShotsPerBurstOverride > 0
		? DifficultyPhase.ShotsPerBurstOverride
		: BaseShotsPerBurst;
	TimeBetweenShots = BaseTimeBetweenShots *
		FMath::Max(0.1f, DifficultyPhase.TimeBetweenShotsMultiplier);
	DefaultProjectileDefinition = DifficultyPhase.DefaultProjectileDefinition;
	ProjectileRules = DifficultyPhase.ProjectileRules;
	bUseWeightedPatterns = DifficultyPhase.bUseWeightedPatterns;
	DefaultProjectileWeight = DifficultyPhase.DefaultProjectileWeight;
	RingAttackRule = DifficultyPhase.RingAttack;
	if (DifficultyPhase.bBreatherPhase)
	{
		RingAttackRule.ShotInterval = 0;
		RingAttackRule.Weight = 0;
	}
	AttackVariation = DifficultyPhase.AttackVariation;
	RandomizePatternStart();

	if (Enemy->IsPoolActive() && bAutoStartFiring)
	{
		StopFiring();
		StartFiring();
	}
}

void URLEnemyAttackComponent::ApplyWaveDefinition(const FRLWaveDefinition& WaveDefinition)
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return; }

	AttackInterval = BaseAttackInterval *
		FMath::Max(0.1f, WaveDefinition.AttackIntervalMultiplier);
	ShotsPerBurst = WaveDefinition.ShotsPerBurstOverride > 0
		? WaveDefinition.ShotsPerBurstOverride
		: BaseShotsPerBurst;
	TimeBetweenShots = BaseTimeBetweenShots *
		FMath::Max(0.1f, WaveDefinition.TimeBetweenShotsMultiplier);
	DefaultProjectileDefinition = WaveDefinition.DefaultProjectileDefinition;
	ProjectileRules = WaveDefinition.ProjectileRules;
	bUseWeightedPatterns = WaveDefinition.bUseWeightedPatterns;
	DefaultProjectileWeight = WaveDefinition.DefaultProjectileWeight;
	RingAttackRule = WaveDefinition.RingAttack;
	AttackVariation = WaveDefinition.AttackVariation;
	RandomizePatternStart();

	if (Enemy->IsPoolActive() && bAutoStartFiring)
	{
		StopFiring();
		StartFiring();
	}
}

void URLEnemyAttackComponent::PrepareShot(float SecondsUntilFire)
{
	ShotPoseDeadline = GetWorld()->GetTimeSeconds() + SecondsUntilFire;
	OnShotPoseChanged.ExecuteIfBound();
}

void URLEnemyAttackComponent::CancelShotPose()
{
	ShotPoseDeadline = -1.;
	OnShotPoseChanged.ExecuteIfBound();
}

double URLEnemyAttackComponent::GetShotPoseRemaining() const
{
	if (ResolveCounter()) { return GetWorld()->GetTimerManager().GetTimerRemaining(CounterTimer); }
	return ShotPoseDeadline < 0. ? -1. : ShotPoseDeadline - GetWorld()->GetTimeSeconds();
}

bool URLEnemyAttackComponent::IsPreparingShot() const
{
	if (ShotPoseDeadline < 0. && !HeldCounter.IsValid()) { return false; }
	const double Remaining = ShotPoseDeadline - GetWorld()->GetTimeSeconds();
	// Meshes can update before the timer manager on the release frame, even after a hitch.
	return (Remaining >= -GetWorld()->GetDeltaSeconds() && Remaining <= ShotWindup + UE_KINDA_SMALL_NUMBER) || ResolveCounter();
}

void URLEnemyAttackComponent::StartFiring()
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return; }

	if (!GetWorld() || !IsExperimentAttackAllowed() || Cadence.IsFiring() || !Enemy->IsPoolActive() || Enemy->IsSpawning() || bTutorialCombatControlled)
	{
		return;
	}

	const float Jitter = UsesAttackVariation() && FMath::IsFinite(AttackVariation.InitialDelayJitterSeconds)
		? FMath::FRandRange(0.0f, FMath::Max(0.0f, AttackVariation.InitialDelayJitterSeconds)) : 0.0f;
	QueueBurst(Cadence.Start(InitialFireDelay, Jitter));
}

void URLEnemyAttackComponent::SetOpeningShotDelay(float DelaySeconds)
{
	Cadence.SetOpeningDelay(DelaySeconds);
	if (Cadence.IsFiring() && ShotsFiredSinceActivation == 0)
	{
		StopFiring();
		StartFiring();
	}
}

void URLEnemyAttackComponent::SetChamberBurst(int32 ShotCount, float ShotGap)
{
	Cadence.SetChamberBurst(ShotCount, ShotGap);
}

void URLEnemyAttackComponent::EnableOvercharge(int32 Order, const TSharedRef<FEscortCounters>& Group, float ChargeDuration)
{
	if (bOvercharged) { return; }
	bOvercharged = true;
	EscortCounters = Group;
	Cadence.SetChamberBurst(2, .32f);
	TransferOrder = Order;
	const float Delay = FEscortCounters::ShotGap * Order;
	Cadence.SetOpeningDelay(Delay);
	if (ChargeDuration > 0.f) { PrepareShot(ChargeDuration + Delay); }
}

void URLEnemyAttackComponent::ShowOvercharge()
{
	if (!bOvercharged || ChargeMarker.IsValid()) { return; }
	if (auto* Kit = GetOwner()->FindComponentByClass<URLEnemyKitComponent>(); Kit && Kit->GetRole() != ERLEnemyKit::Duelist)
	{
		Kit->Equip(ERLEnemyKit::Battery);
	}
	GetOwner()->FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(URLChamberPracticeComponent::OverchargeMagenta);
	auto* Marker = URLChamberPracticeComponent::CreateMarker(*GetOwner(), 145.f, 52.f);
	Marker->SetText(FText::FromString(TEXT("+")));
	Marker->SetWorldSize(105.f);
	Marker->SetTextRenderColor(URLChamberPracticeComponent::OverchargeMagenta.ToFColorSRGB());
	ChargeMarker = Marker;
}

ARLProjectile* URLEnemyAttackComponent::ResolveCounter() const
{
	auto* Shot = HeldCounter.Get();
	return Shot && Shot->IsPoolActive() && !Shot->IsFadingOut() && Shot->GetLaunchSerial() == HeldSerial &&
		Shot->GetOwner() == GetOwner() && Shot->IsEscortCounter() ? Shot : nullptr;
}

bool URLEnemyAttackComponent::TryCounterShot(ARLProjectile& Shot)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	const auto* Definition = Shot.GetProjectileDefinition();
	if (!EscortCounters || bCounterSpent || bTutorialCombatControlled || !bExperimentAttackAllowed ||
		!Enemy->IsPoolActive() || Enemy->IsSpawning() || !Enemy->IsShieldEmitterActive() ||
		!Shot.IsReflected() || Shot.IsBossRallyShot() || Shot.IsEscortCounter() || Shot.IsGuardProjectile() ||
		!Definition || Definition->Behavior != ERLProjectileBehavior::Normal) { return false; }

	// Reserve a slot during the flash and flight, until parry, despawn or pool reuse.
	auto& Slots = EscortCounters->Active;
	Slots.RemoveAllSwap([](const FEscortCounters::FSlot& Slot)
	{
		auto* Active = Slot.Shot.Get();
		return !Active || !Active->IsPoolActive() || Active->IsFadingOut() ||
			Active->GetLaunchSerial() != Slot.Serial || Active->IsReflected();
	});
	if (Slots.Num() >= EscortCounters->Limit) { return false; }

	const float Speed = Shot.GetTravelSpeed() * 1.5f;
	bCounterSpent = true;
	HeldCounter = &Shot;
	HeldSerial = Shot.GetLaunchSerial();
	Slots.Add(FEscortCounters::FSlot{&Shot, HeldSerial});
	Shot.HoldEscortCounter(*Enemy);
	GetWorld()->GetTimerManager().SetTimer(CounterTimer,
		FTimerDelegate::CreateUObject(this, &ThisClass::ReleaseCounter, Speed), .32f, false);
	OnShotPoseChanged.ExecuteIfBound();
	return true;
}

void URLEnemyAttackComponent::ReleaseCounter(float Speed)
{
	auto* Shot = ResolveCounter();
	HeldCounter.Reset();
	OnShotPoseChanged.ExecuteIfBound();
	if (!Shot) { return; }
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || !Enemy->IsPoolActive() || !Enemy->IsShieldEmitterActive() || bTutorialCombatControlled)
	{
		Shot->ReturnToPool();
		return;
	}
	const FVector Direction = (Player->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { Shot->ReturnToPool(); return; }
	const FVector From = Enemy->GetActorLocation() + Direction * (Enemy->GetSimpleCollisionRadius() + 28.f);
	Shot->SetActorLocation(From);
	PlayLaunchSound(Shot->GetProjectileDefinition(), From);
	Shot->LaunchEscortCounter(Direction, Speed);
	OnShotSpawned.ExecuteIfBound();
}

bool URLEnemyAttackComponent::CanProvokeBatCounter() const
{
	if (bTutorialCombatControlled)
	{
		const auto* Practice = GetOwner()->FindComponentByClass<URLChamberPracticeComponent>();
		const auto* Twin = Cast<ARLCrossReturnBoss>(GetOwner());
		const bool bEligible = Twin ? Twin->CanCounterGuardHit() : (Practice && Practice->CanProvokePair() && bExperimentAttackAllowed);
		const auto* Definition = Twin ? Twin->GetGuardCounterShot() : DefaultProjectileDefinition.Get();
		return bEligible && !bBatCounterPending && Definition && Definition->Behavior == ERLProjectileBehavior::Normal &&
			GetWorld()->GetTimeSeconds() >= NextBatCounterTime;
	}
	if (!bBatCounterEnabled || bBatCounterPending || !Cadence.IsFiring() || !bExperimentAttackAllowed ||
		bOvercharged || !ProjectileClass || !MuzzlePoint || !DefaultProjectileDefinition ||
		DefaultProjectileDefinition->Behavior != ERLProjectileBehavior::Normal || GetWorld()->GetTimeSeconds() < NextBatCounterTime)
	{
		return false;
	}
	const auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	// Explosion rooms also install this component on ordinary shooters.
	const auto* Assault = Enemy->FindComponentByClass<URLAssaultEnemyComponent>();
	return Enemy->IsPoolActive() && !Enemy->IsSpawning() && Enemy->IsShieldEmitterActive() &&
		!Enemy->FindComponentByClass<URLEnemyShieldComponent>()->IsSupportProtected() &&
		!Enemy->FindComponentByClass<URLChamberPracticeComponent>() &&
		(!Assault || Assault->IsRegularShooter()) &&
		!Enemy->FindComponentByClass<URLMirrorEnemyComponent>();
}

bool URLEnemyAttackComponent::IsBatCounter(const ARLProjectile& Projectile) const
{
	return BatCounterShot.Get() == &Projectile && BatCounterSerial == Projectile.GetLaunchSerial();
}

bool URLEnemyAttackComponent::ProvokeBatCounter()
{
	if (!CanProvokeBatCounter()) { return false; }
	// Replace the scheduled burst, including any remaining pellets, with one telegraphed shot.
	Cadence.Stop(GetWorld());
	Cadence.Start(0.f, 0.f);
	bBatCounterPending = true;
	PrepareShot(.32f);
	NextBatCounterTime = GetWorld()->GetTimeSeconds() + 2.;
	GetOwner()->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(1.f);
	Cadence.QueueBurst(GetWorld()->GetTimerManager(), FTimerDelegate::CreateUObject(this, &ThisClass::ReleaseBatCounter), .32f);
	return true;
}

void URLEnemyAttackComponent::ReleaseBatCounter()
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(0.f);
	const auto* Practice = Enemy->FindComponentByClass<URLChamberPracticeComponent>();
	const auto* Twin = Cast<ARLCrossReturnBoss>(Enemy);
	const bool bCanFire = Twin ? Twin->CanCounterGuardHit() :
		bExperimentAttackAllowed && (!bTutorialCombatControlled || (Practice && Practice->CanProvokePair()));
	if (Enemy->IsShieldEmitterActive() && !Enemy->IsSpawning() && bCanFire)
	{
		const bool bFired = SpawnProjectile(Twin ? Twin->GetGuardCounterShot() : DefaultProjectileDefinition.Get(), ERLShotPattern::Single);
		if (Twin && bFired) { FRLPlaytest::Event(Twin, TEXT("twin_guard_counter")); }
	}
	bBatCounterPending = false;
	if (bTutorialCombatControlled) { Cadence.Stop(GetWorld()); return; }
	if (Cadence.IsFiring() && Enemy->IsPoolActive()) { QueueBurst(FMath::Max(.8f, AttackInterval / (SupportAttackRate * CleanupAttackRate))); }
}

void URLEnemyAttackComponent::StopFiring()
{
	if (bBatCounterPending)
	{
		bBatCounterPending = false;
		GetOwner()->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(0.f);
	}
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(CounterTimer); }
	if (auto* Shot = ResolveCounter()) { Shot->ReturnToPool(); }
	HeldCounter.Reset();
	CancelShotPose();
	if (auto* Marker = ChargeMarker.Get()) { Marker->SetWorldSize(52.f); }
	if (auto* Aim = GetOwner()->FindComponentByClass<URLBossAimComponent>()) { Aim->CancelShot(); }
	if (URLEnemyMovementComponent* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->CancelReposition();
	}
	Cadence.Stop(GetWorld());
}

void URLEnemyAttackComponent::PauseAutoFire(float Seconds)
{
	if (!GetWorld() || Seconds <= 0.f) { return; }
	// The escort owns this pause so killing the gunner early cannot cut it short.
	StopFiring();
	GetWorld()->GetTimerManager().SetTimer(AutoFirePause, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		AutoFirePause.Invalidate();
		if (bAutoStartFiring) { StartFiring(); }
	}), Seconds, false);
}

void URLEnemyAttackComponent::SetExperimentAttackAllowed(bool bAllowed, bool bResume)
{
	if (bExperimentAttackAllowed == bAllowed) { return; }
	bExperimentAttackAllowed = bAllowed;
	if (!bAllowed) { StopFiring(); }
	else if (bResume && bAutoStartFiring) { StartFiring(); }
}

void URLEnemyAttackComponent::ClearCleanupPressure()
{
	CleanupAttackRate = 1;
	bCleanupIncomingShot = false;
	CleanupRetryDelay = 0.15f;
}

void URLEnemyAttackComponent::SetCleanupPressure(float Rate, bool bIncomingShot, float MaxIdleWait, float RetryDelay)
{
	CleanupAttackRate = FMath::IsFinite(Rate) ? FMath::Clamp(Rate, 1.0f, 4.0f) : 1;
	bCleanupIncomingShot = bIncomingShot;
	CleanupRetryDelay = FMath::IsFinite(RetryDelay) ? FMath::Clamp(RetryDelay, 0.05f, 0.5f) : 0.15f;
	if (!GetWorld() || !Cadence.IsFiring() || bTutorialCombatControlled || Cadence.HasShots() || bBatCounterPending || bIncomingShot) { return; }
	const float IdleCap = FMath::IsFinite(MaxIdleWait) ? FMath::Clamp(MaxIdleWait, 0.1f, 3.0f) : 0.7f;
	const float Delay = FMath::Max(0.1f, FMath::Min(IdleCap, AttackInterval / (SupportAttackRate * CleanupAttackRate)));
	// Never restart a timer already closer to firing: polling must not postpone it.
	if (Cadence.NeedsEarlierBurst(GetWorld()->GetTimerManager(), Delay))
	{
		QueueBurst(Delay);
	}
}

void URLEnemyAttackComponent::SetCrossfireRoom(URLLinearChamberComponent* Room)
{
	CrossfireRoom = Room;
}

bool URLEnemyAttackComponent::TryStartCrossfireAttack(bool bSniper)
{
	auto* Room = CrossfireRoom.Get();
	return !Room || Room->ReserveCrossfireAttack(*CastChecked<ARLEnemyCharacter>(GetOwner()), bSniper);
}

void URLEnemyAttackComponent::QueueBurst(float Delay)
{
	// A burst shares one tell. Charged pairs already have their own marker wind-up.
	if (!bOvercharged || TransferOrder != INDEX_NONE) { PrepareShot(Delay); }
	Cadence.QueueBurst(GetWorld()->GetTimerManager(), FTimerDelegate::CreateUObject(this, &ThisClass::BeginBurst), Delay);
}

void URLEnemyAttackComponent::BeginBurst()
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy || !GetWorld()) { return; }

	if (!Cadence.IsFiring() || !Enemy->IsPoolActive() || bTutorialCombatControlled || Cadence.HasShots())
	{
		return;
	}

	if (TransferOrder != INDEX_NONE && EscortCounters)
	{
		// The transfer stun already telegraphed this shot. Let the line finish before normal pairs.
		const float Recovery = .55f + FEscortCounters::ShotGap * (EscortCounters->Shooters - 1 - TransferOrder)
			+ .08f * TransferOrder;
		TransferOrder = INDEX_NONE;
		if (auto* Marker = ChargeMarker.Get()) { Marker->SetWorldSize(52.f); }
		OnFireShot.ExecuteIfBound();
		if (Cadence.IsFiring() && Enemy->IsPoolActive()) { QueueBurst(Recovery); }
		return;
	}
	if (bCleanupIncomingShot)
	{
		QueueBurst(CleanupRetryDelay);
		return;
	}
	const double BurstStart = GetWorld()->GetTimeSeconds();
	if (URLEnemyMovementComponent* Movement = Enemy->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->StopAttackStrafe();
		if (Movement->IsRepositioning() || Movement->IsShieldCommitted())
		{
			QueueBurst(0.1f);
			return;
		}
	}
	if (!TryStartCrossfireAttack())
	{
		QueueBurst(0.12f);
		return;
	}
	float Interval = AttackInterval / (SupportAttackRate * CleanupAttackRate);
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	Interval *= FRLLabTuning::Scale(GetWorld(), FRLLabTuning::EnemyDelay);
#endif
	Cadence.BeginInterval(BurstStart, FRLEnemyAttackVariation::SampleInterval(Interval,
		UsesAttackVariation() ? AttackVariation.AttackIntervalJitterRatio : 0.0f, 0.1f));
	if (Cadence.HasChamberBurst() && OnAlternateAttack.IsBound() && OnAlternateAttack.Execute())
	{
		if (Cadence.IsFiring() && Enemy->IsPoolActive()) { ScheduleNextBurst(false); }
		return;
	}
	Cadence.BeginShots(ShotsPerBurst);
	if (bOvercharged)
	{
		if (auto* Marker = ChargeMarker.Get()) { Marker->SetWorldSize(105.f); }
		PrepareShot(.35f);
		Cadence.QueueShot(GetWorld()->GetTimerManager(), FTimerDelegate::CreateUObject(this, &ThisClass::FireNextShot), 0.35f);
		return;
	}
	FireNextShot();
}

void URLEnemyAttackComponent::FireNextShot()
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy || !GetWorld()) { return; }

	if (!Cadence.IsFiring() || !Enemy->IsPoolActive() || bTutorialCombatControlled || !Cadence.HasShots())
	{
		Cadence.CancelShot(GetWorld()->GetTimerManager());
		return;
	}

	if (auto* Marker = ChargeMarker.Get()) { Marker->SetWorldSize(52.f); }
	Cadence.ConsumeShot();
	{
		TGuardValue<bool> Predict(bPredictShot, bOvercharged && !Cadence.HasShots());
		OnFireShot.ExecuteIfBound();
	}
	// Fire can synchronously end a round and stop this enemy's timers.
	if (!Cadence.IsFiring() || !IsValid(Enemy) || !GetWorld() ||
		!Enemy->IsPoolActive() || bTutorialCombatControlled) { return; }

	if (Cadence.HasShots())
	{
		const float Variation = !Cadence.HasChamberBurst() && UsesAttackVariation() ? AttackVariation.BurstIntervalJitterRatio : 0.f;
		Cadence.QueueShot(GetWorld()->GetTimerManager(), FTimerDelegate::CreateUObject(this, &ThisClass::FireNextShot),
			Cadence.ShotDelay(TimeBetweenShots, Variation));
	}
	else
	{
		ScheduleNextBurst(true);
	}
}

void URLEnemyAttackComponent::ScheduleNextBurst(bool bReposition)
{
	float Delay = Cadence.NextBurstDelay(GetWorld()->GetTimeSeconds());
	if (bReposition)
	{
		if (auto* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>())
		{
			if (GetOwner()->IsA<ARLDirectionalShieldBoss>()) { Delay = Movement->FinishShieldBurst(Delay); }
			else { Movement->BeginReposition(Delay); }
		}
	}
	QueueBurst(Delay);
}

bool URLEnemyAttackComponent::UsesAttackVariation() const
{
	const ARLGameModeBase* GameMode = Cast<ARLGameModeBase>(UGameplayStatics::GetGameMode(this));
	return !bTutorialCombatControlled && (!GameMode || !GameMode->IsCurrentRoundTutorial());
}

void URLEnemyAttackComponent::RandomizePatternStart()
{
	PatternShotOffset = 0;
	if (bUseWeightedPatterns) { return; }
	if (!AttackVariation.bRandomizePatternStart || !UsesAttackVariation()) { return; }
	TArray<int32> Intervals;
	Intervals.Add(RingAttackRule.ShotInterval);
	for (const FRLProjectileSpawnRule& Rule : ProjectileRules)
	{
		if (Rule.ProjectileDefinition) { Intervals.Add(Rule.ShotInterval); }
	}
	PatternShotOffset = FMath::RandHelper(FRLEnemyAttackVariation::GetPatternCycleLength(Intervals));
}

void URLEnemyAttackComponent::Fire()
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return; }

	if (!Enemy->IsPoolActive() || Enemy->IsSpawning() || bTutorialCombatControlled || !GetWorld())
	{
		return;
	}

	const ARLGameModeBase* GameMode = Cast<ARLGameModeBase>(UGameplayStatics::GetGameMode(this));
	if (GameMode && GameMode->GetRunState() != ERLRunState::PlayingRound) { return; }
	if (BankShotsUntilRing > 0)
	{
		if (SpawnProjectile(DefaultProjectileDefinition.Get()) && BankShotsUntilRing > 0 && --BankShotsUntilRing == 0)
		{
			BankShotsUntilRing = 3;
			SpawnRingAttack();
		}
		return;
	}
	if (Cadence.HasChamberBurst())
	{
		SpawnProjectile(DefaultProjectileDefinition.Get());
		return;
	}
	if (bUseWeightedPatterns && (!GameMode || !GameMode->IsCurrentRoundTutorial()))
	{
		FireWeightedPattern();
		return;
	}
	// Bound legacy counters so unusually long sessions cannot overflow.
	ShotsFiredSinceActivation = ShotsFiredSinceActivation >= MAX_int32 - 4096
		? 1 : ShotsFiredSinceActivation + 1;
	const int32 PatternShotNumber = ShotsFiredSinceActivation + (UsesAttackVariation() ? PatternShotOffset : 0);
	// Emit alongside the selected projectile so matching ring intervals cannot
	// permanently suppress existing special-projectile rules.
	if ((!GameMode || !GameMode->IsCurrentRoundTutorial()) &&
		RingAttackRule.MatchesShot(PatternShotNumber))
	{
		SpawnRingAttack();
	}
	const FRLProjectileSpawnRule* SelectedRule = nullptr;
	for (const FRLProjectileSpawnRule& Rule : ProjectileRules)
	{
		if (Rule.ProjectileDefinition && Rule.ShotInterval > 0 &&
			PatternShotNumber % Rule.ShotInterval == 0)
		{
			SelectedRule = &Rule;
			break;
		}
	}

	SpawnProjectile(
		SelectedRule ? SelectedRule->ProjectileDefinition.Get() : DefaultProjectileDefinition.Get(),
		SelectedRule ? SelectedRule->ShotPattern : ERLShotPattern::Single,
		SelectedRule ? SelectedRule->CrossLateralOffset : 90.0f,
		SelectedRule ? SelectedRule->CrossTargetOffset : 110.0f);
}

void URLEnemyAttackComponent::FireWeightedPattern()
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	const double Now = World->GetTimeSeconds();
	const int64 DefaultWeight = IsValid(DefaultProjectileDefinition)
		? FMath::Max(0, DefaultProjectileWeight) : 0;
	const int64 RingWeight = Now >= NextRingAttackTime ? FMath::Max(0, RingAttackRule.Weight) : 0;
	int64 TotalWeight = DefaultWeight + RingWeight;
	for (const FRLProjectileSpawnRule& Rule : ProjectileRules)
	{
		if (IsValid(Rule.ProjectileDefinition)) { TotalWeight += FMath::Max(0, Rule.Weight); }
	}
	if (TotalWeight <= 0) { return; }
	int64 Ticket = FMath::RandRange(static_cast<int64>(0), TotalWeight - 1);
	if (Ticket < DefaultWeight)
	{
		SpawnProjectile(DefaultProjectileDefinition.Get());
		return;
	}
	Ticket -= DefaultWeight;
	for (const FRLProjectileSpawnRule& Rule : ProjectileRules)
	{
		const int64 Weight = IsValid(Rule.ProjectileDefinition) ? FMath::Max(0, Rule.Weight) : 0;
		if (Ticket < Weight)
		{
			SpawnProjectile(Rule.ProjectileDefinition.Get(), Rule.ShotPattern,
				Rule.CrossLateralOffset, Rule.CrossTargetOffset);
			return;
		}
		Ticket -= Weight;
	}
	if (RingWeight > 0 && Ticket < RingWeight)
	{
		// A ring replaces this shot; it is never emitted alongside a projectile.
		const float Cooldown = FMath::IsFinite(RingAttackRule.MinimumIntervalSeconds)
			? FMath::Max(0.0f, RingAttackRule.MinimumIntervalSeconds) : 20.0f;
		if (SpawnRingAttack()) { NextRingAttackTime = Now + Cooldown; }
	}
}

ARLExpandingRingAttack* URLEnemyAttackComponent::SpawnRingAttack(bool bAutoStart)
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return nullptr; }

	UWorld* World = GetWorld();
	if (!World || !UGameplayStatics::GetPlayerPawn(this, 0)) { return nullptr; }
	// Start at the feet, not the muzzle. The visibility trace aligns to the
	// arena floor; capsule bottom is the fallback if the trace misses.
	FVector GroundLocation = Enemy->GetActorLocation() - FVector(0.0f, 0.0f,
		Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FHitResult GroundHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RingAttackGroundTrace), false, Enemy);
	QueryParams.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this, 0));
	if (World->LineTraceSingleByChannel(GroundHit, Enemy->GetActorLocation(),
		GroundLocation - FVector(0.0f, 0.0f, 200.0f), ECC_Visibility, QueryParams))
	{
		GroundLocation = GroundHit.ImpactPoint;
	}
	const FTransform SpawnTransform(FRotator::ZeroRotator, GroundLocation);
	ARLExpandingRingAttack* Ring = World->GetSubsystem<URLRingAttackPoolSubsystem>()->AcquireRing(
		SpawnTransform, Enemy, Enemy, RingAttackRule.AttackData, bAutoStart);
	if (!Ring) { return nullptr; }
	if (!IsValid(Ring) || Ring->IsActorBeingDestroyed()) { return nullptr; }
	OnShotSpawned.ExecuteIfBound();
	return Ring;
}

bool URLEnemyAttackComponent::SpawnProjectile(
	URLProjectileDefinitionDataAsset* ProjectileDefinition,
	ERLShotPattern ShotPattern,
	float CrossLateralOffset,
	float CrossTargetOffset, float SpeedOverride, float FanDegrees, TOptional<FVector> FixedTarget, int32 FanPairs, uint32 VolleyId)
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return false; }

	if (!ProjectileClass || !MuzzlePoint || !GetWorld() || !ProjectileDefinition)
	{
		return false;
	}

	APawn* TargetPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	URLProjectilePoolSubsystem* PoolSubsystem =
		GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!TargetPawn || !PoolSubsystem)
	{
		return false;
	}

	if (!bExecutingAlignedShot)
	{
		if (auto* Aim = Enemy->FindComponentByClass<URLBossAimComponent>())
		{
			const TWeakObjectPtr<URLProjectileDefinitionDataAsset> Definition = ProjectileDefinition;
			FSimpleDelegate Shot;
			Shot.BindWeakLambda(this, [this, Definition, ShotPattern, CrossLateralOffset, CrossTargetOffset, SpeedOverride, FanDegrees, FixedTarget, FanPairs, VolleyId]()
			{
				const auto* OwnerEnemy = Cast<ARLEnemyCharacter>(GetOwner());
				if (!Definition.IsValid() || !OwnerEnemy || !OwnerEnemy->IsPoolActive() || OwnerEnemy->IsSpawning()) { return; }
				TGuardValue<bool> AlignedGuard(bExecutingAlignedShot, true);
				SpawnProjectile(Definition.Get(), ShotPattern, CrossLateralOffset, CrossTargetOffset, SpeedOverride, FanDegrees, FixedTarget, FanPairs, VolleyId);
			});
			return Aim->RequestShot(MoveTemp(Shot));
		}
	}
	const FVector SpawnLocation = MuzzlePoint->GetComponentLocation();
	FVector AimTarget = TargetPawn->GetActorLocation();
	if (bPredictShot)
	{
		const FVector Velocity = TargetPawn->GetVelocity().GetClampedToMaxSize2D(800.);
		const double Flight = FVector::Dist2D(AimTarget, SpawnLocation) / FMath::Max(1., ProjectileDefinition->ProjectileSpeed * 1.35);
		AimTarget += FVector(Velocity.X, Velocity.Y, 0.) * FMath::Min(.35, Flight);
	}
	if (AimMirror.IsValid())
	{
		const float Radius = ProjectileClass->GetDefaultObject<ARLProjectile>()->GetCollisionSphere()->GetUnscaledSphereRadius()
			* FMath::Max(0.1f, ProjectileDefinition->VisualScale);
		AimTarget = AimMirror->GetMirroredTarget(AimTarget, Radius);
	}
	const bool bSocketMuzzle = MuzzlePoint->GetAttachSocketName() == FName(TEXT("muzzle"));
	FVector ShotDirection = bSocketMuzzle
		? MuzzlePoint->GetForwardVector().GetSafeNormal2D()
		: (AimTarget - SpawnLocation).GetSafeNormal();
	if (AimMirror.IsValid() || bOvercharged) { ShotDirection = (AimTarget - SpawnLocation).GetSafeNormal2D(); }
	if (FixedTarget) { ShotDirection = (*FixedTarget - SpawnLocation).GetSafeNormal2D(); }
	if (ShotDirection.IsNearlyZero()) { ShotDirection = Enemy->GetActorForwardVector().GetSafeNormal2D(); }
	FTransform ShotTransform(ShotDirection.Rotation(), SpawnLocation);
	if (const auto* ShieldBoss = Cast<ARLDirectionalShieldBoss>(Enemy))
	{
		const float Radius = ProjectileClass->GetDefaultObject<ARLProjectile>()->GetCollisionSphere()->GetUnscaledSphereRadius()
			* FMath::Max(0.1f, ProjectileDefinition->VisualScale);
		ShotTransform = ShieldBoss->GetShieldShotTransform(Radius);
		ShotPattern = ERLShotPattern::Single;
	}
	auto* FacingMovement = Enemy->FindComponentByClass<URLEnemyMovementComponent>();
	if (FacingMovement && FacingMovement->IsShieldGuard())
	{
		ShotTransform.SetRotation(Enemy->GetActorQuat());
		ShotPattern = ERLShotPattern::Single;
	}
	// A scheduled crossfire shot can leave while the independent bat counter is winding up.
	const bool bCounterShot = bBatCounterPending && !VolleyId;
	if (bCounterShot)
	{
		// At contact range a barrel can extend past the player. Start at the shooter's center.
		const FVector Origin = Enemy->GetActorLocation();
		const FVector Offset = TargetPawn->GetActorLocation() - Origin;
		const FVector Direction = Offset.GetSafeNormal2D();
		if (Direction.IsNearlyZero()) { return false; }
		ShotTransform = FTransform(Direction.Rotation(), Origin);
		const float Travel = Offset.Size2D() - TargetPawn->GetSimpleCollisionRadius() - 16.f;
		SpeedOverride = FMath::Clamp(Travel / .2f, 100.f, 900.f);
		// Leave a close-range parry window for either linked pair.
		if (bTutorialCombatControlled) { SpeedOverride *= .9f; }
	}
	const FRotator SpawnRotation = ShotTransform.Rotator();
	// Socket-mounted guns fire from the barrel, not synthetic cross offsets.
	if (bSocketMuzzle || AimMirror.IsValid()) { ShotPattern = ERLShotPattern::Single; }
	auto SpawnConfiguredProjectile = [
		this,
		Enemy,
		PoolSubsystem,
		ProjectileDefinition,
		SpeedOverride, TargetPawn, VolleyId, bCounterShot](const FTransform& SpawnTransform)
	{
		ARLProjectile* Projectile = PoolSubsystem->AcquireProjectile(
			ProjectileClass, SpawnTransform, Enemy, Enemy);
		if (Projectile)
		{
			Projectile->InitializeFromDefinition(ProjectileDefinition, TargetPawn);
			Projectile->SetPairedVolley(VolleyId);
			if (bCounterShot)
			{
				BatCounterShot = Projectile;
				BatCounterSerial = Projectile->GetLaunchSerial();
			}
			if (bOvercharged && Projectile->IsPoolActive() && ProjectileDefinition->Behavior == ERLProjectileBehavior::Normal)
			{
				Projectile->Overcharge();
			}
			else if (SpeedOverride > 0.f && Projectile->IsPoolActive())
			{
				Projectile->SetProjectileSpeed(SpeedOverride, SpawnTransform.GetUnitAxis(EAxis::X));
			}
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
			const float Factor = FRLLabTuning::Scale(GetWorld(), FRLLabTuning::ShotSpeed);
			if (Factor != 1.f && Projectile->IsPoolActive() && ProjectileDefinition->Behavior == ERLProjectileBehavior::Normal)
			{
				Projectile->SetProjectileSpeed(Projectile->GetTravelSpeed() * Factor, Projectile->GetVelocity());
			}
#endif
			PlayLaunchSound(ProjectileDefinition, SpawnTransform.GetLocation());
		}
		return Projectile != nullptr;
	};

	if (ShotPattern == ERLShotPattern::Cross)
	{
		bool bSpawnedAny = false;
		const FVector RightDirection = SpawnRotation.RotateVector(FVector::RightVector);
		for (const float Side : {-1.0f, 1.0f})
		{
			const FVector CrossSpawnLocation = SpawnLocation +
				RightDirection * Side * FMath::Max(0.0f, CrossLateralOffset);
			const FVector CrossTargetLocation = TargetPawn->GetActorLocation() -
				RightDirection * Side * FMath::Max(0.0f, CrossTargetOffset);
			const FVector CrossDirection =
				(CrossTargetLocation - CrossSpawnLocation).GetSafeNormal();
			bSpawnedAny |= SpawnConfiguredProjectile(
				FTransform(CrossDirection.Rotation(), CrossSpawnLocation));
		}
		if (bSpawnedAny)
		{
			OnShotSpawned.ExecuteIfBound();
		}
		return bSpawnedAny;
	}

	const bool bSpawned = SpawnConfiguredProjectile(ShotTransform);
	if (bSpawned && FanDegrees > 0.f)
	{
		for (int32 Pair = 1; Pair <= FanPairs; ++Pair)
		{
			for (const float Side : {-1.f, 1.f})
			{
				SpawnConfiguredProjectile(FTransform(SpawnRotation + FRotator(0, Side * Pair * FanDegrees, 0), ShotTransform.GetLocation()));
			}
		}
	}
	if (bSpawned)
	{
		if (FacingMovement && FacingMovement->IsShieldGuard()) { FacingMovement->HoldGuardFacing(); }
		OnShotSpawned.ExecuteIfBound();
	}
	return bSpawned;
}

void URLEnemyAttackComponent::SetAimMirror(ARLProjectileMirrorWall* Mirror)
{
	AimMirror = Mirror;
}

void URLEnemyAttackComponent::PlayLaunchSound(const URLProjectileDefinitionDataAsset* Definition, const FVector& Location) const
{
	if (!Definition || !Definition->LaunchSound || !FMath::IsFinite(Definition->LaunchSoundVolume)) { return; }
	const float Volume = FMath::Clamp(Definition->LaunchSoundVolume, 0.0f, 1.0f);
	if (Volume > 0)
	{
		const float Pitch = FMath::IsFinite(Definition->LaunchSoundPitch) ? FMath::Clamp(Definition->LaunchSoundPitch, 0.5f, 2.0f) : 1.4f;
		// Attribute concurrency to the shooter so other enemies cannot silence a robot's shot.
		UGameplayStatics::PlaySoundAtLocation(this, Definition->LaunchSound, Location, FRotator::ZeroRotator, Volume,
			Pitch * FMath::FRandRange(0.95f, 1.05f), 0.0f, nullptr, nullptr, GetOwner());
	}
}

void URLEnemyAttackComponent::SetTutorialCombatControlled(bool bControlled)
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return; }

	bTutorialCombatControlled = bControlled;
	StopFiring();
	if (!bTutorialCombatControlled && Enemy->IsPoolActive() && bAutoStartFiring)
	{
		StartFiring();
	}
}

float URLEnemyAttackComponent::GetDefaultReturnSpeed() const
{
	if (!DefaultProjectileDefinition) { return 0.f; }
	return FMath::Max(1.f, DefaultProjectileDefinition->ProjectileSpeed) *
		FMath::Max(1.f, DefaultProjectileDefinition->ReflectedSpeedMultiplier);
}

int32 URLEnemyAttackComponent::FireBeamFlankShots(FVector Origin, FVector Direction, float Length)
{
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Enemy || !Enemy->IsPoolActive() || !Player || !Pool || !ProjectileClass || !DefaultProjectileDefinition) { return 0; }
	Origin.Z = Player->GetActorLocation().Z;
	const FVector Side(-Direction.Y, Direction.X, 0.);
	int32 Fired = 0;
	for (int32 Row = 1; Row <= 4; ++Row)
	{
		const FVector Point = Origin + Direction * (FMath::Min(Length, 900.f) * Row / 4.f);
		for (float Sign : {-1.f, 1.f})
		{
			const FVector Outward = Side * Sign;
			if (auto* Shot = Pool->AcquireProjectile(ProjectileClass, FTransform(Outward.Rotation(), Point), Enemy, Enemy))
			{
				Shot->InitializeFromDefinition(DefaultProjectileDefinition, nullptr, false);
				Shot->SetParryEnabled(true);
				++Fired;
			}
		}
	}
	return Fired;
}

bool URLEnemyAttackComponent::FireFormationShot(const FVector& Target, float Speed)
{
	// The pair suspends normal cadence while coordinating. Never override a stun or a separate fire pause.
	const auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	return Enemy->IsPoolActive() && !Enemy->IsSpawning() && !bTutorialCombatControlled &&
		!bExperimentAttackAllowed && !AutoFirePause.IsValid() && !bBatCounterPending &&
		SpawnProjectile(DefaultProjectileDefinition.Get(), ERLShotPattern::Single, 0.f, 0.f, Speed, 0.f, Target);
}

bool URLEnemyAttackComponent::FireControlledShot(float SpeedOverride, URLProjectileDefinitionDataAsset* Definition,
	float FanDegrees, TOptional<FVector> FixedTarget, int32 FanPairs, uint32 VolleyId)
{
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	return Enemy && Enemy->IsPoolActive() && !Enemy->IsSpawning() && bTutorialCombatControlled &&
		SpawnProjectile(Definition ? Definition : DefaultProjectileDefinition.Get(), ERLShotPattern::Single, 0.f, 0.f,
			SpeedOverride, FanDegrees, FixedTarget, FanPairs, VolleyId);
}

bool URLEnemyAttackComponent::FireTutorialProjectile(
	URLProjectileDefinitionDataAsset* ProjectileDefinition)
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return false; }

	return Enemy->IsPoolActive() && !Enemy->IsSpawning() && bTutorialCombatControlled &&
		SpawnProjectile(ProjectileDefinition);
}

ARLExpandingRingAttack* URLEnemyAttackComponent::PrepareScriptedRingAttack()
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return nullptr; }

	return Enemy->IsPoolActive() && !Enemy->IsSpawning() && bTutorialCombatControlled ? SpawnRingAttack(false) : nullptr;
}
