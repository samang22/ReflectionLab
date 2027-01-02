#include "Player/Components/RLParryComponent.h"
#include "Framework/RLPlaytest.h"
#include "Framework/RLCampaignVera.h"
#include "Framework/PlayerController/RLLabTuning.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Components/SkeletalMeshComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLPlayerStatsDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "GameFramework/Character.h"
#include "Player/Components/RLParryFeedbackComponent.h"
#include "Player/Components/RLParryProgressionComponent.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "TimerManager.h"

namespace
{
	constexpr float BatFollowUpPlayRate = 1.3f;
	constexpr float BatFollowUpBlendTime = 0.04f;
	constexpr double BatFollowUpWindowSeconds = 0.6;
	constexpr double SwingBufferSeconds = 0.1;
	constexpr double FastParryWindowSeconds = 0.3;
	constexpr float FastParryWindup = 0.03f;

	float GetFastParryStart(const UAnimMontage& Montage, float NormalStart)
	{
		// Skip only the windup. Keep the full notify window on both swing directions.
		static const FName WindowClass(TEXT("BP_ANS_ParryWindow_C"));
		for (const FAnimNotifyEvent& Notify : Montage.Notifies)
		{
			if (Notify.NotifyStateClass && Notify.NotifyStateClass->GetClass()->GetFName() == WindowClass)
			{
				return FMath::Max(NormalStart, Notify.GetTriggerTime() - FastParryWindup * Montage.RateScale);
			}
		}
		return NormalStart;
	}
}

URLParryComponent::URLParryComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// Assign montages on the player Blueprint component. Loading them here can
	// re-enter player class construction through the montage's Blueprint notifies.
}

void URLParryComponent::Initialize(URLParryProgressionComponent* Progression,
	URLRunRewardComponent* Rewards, URLParryFeedbackComponent* Feedback)
{
	ProgressionComponent = Progression;
	RewardComponent = Rewards;
	FeedbackComponent = Feedback;
}

void URLParryComponent::Configure(const URLPlayerStatsDataAsset* PlayerStatsData)
{
	BatStrikeDamage = PlayerStatsData ? FMath::Max(0.0f, PlayerStatsData->BatStrikeDamage)
		: GetDefault<URLPlayerStatsDataAsset>()->BatStrikeDamage;
	FRLParryStats NewStats;
	if (PlayerStatsData)
	{
		ParryAnimationStartTime = FMath::IsFinite(PlayerStatsData->ParryAnimationStartTime)
			? FMath::Clamp(PlayerStatsData->ParryAnimationStartTime, 0.0f, 0.15f) : 0.08f;
		NewStats.ReflectionCooldown = FMath::Max(0.0f, PlayerStatsData->FailedParryCooldown);
		NewStats.SuccessfulParryCooldown = FMath::Max(0.0f, PlayerStatsData->SuccessfulParryCooldown);
		NewStats.ReflectionRange = FMath::Max(1.0f, PlayerStatsData->ParryRange);
		NewStats.PerfectParryOuterBandWidth = FMath::Clamp(
			PlayerStatsData->PerfectParryOuterBandWidth,
			0.0f,
			NewStats.ReflectionRange);
		NewStats.PerfectSplitProjectileCount = FMath::Clamp(
			PlayerStatsData->PerfectSplitProjectileCount,
			1,
			8);
		NewStats.PerfectSplitAngleDegrees = FMath::Clamp(
			PlayerStatsData->PerfectSplitAngleDegrees,
			0.0f,
			90.0f);
		NewStats.BasePierceCount = FMath::Max(0, PlayerStatsData->BasePierceCount);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (PlayerStatsData->EnhancementDamageMultipliers.IsValidIndex(Index))
			{
				const float Value = PlayerStatsData->EnhancementDamageMultipliers[Index];
				NewStats.EnhancementDamageMultipliers[Index] = FMath::IsFinite(Value) ? FMath::Max(1.0f, Value) : 1.0f;
			}
		}
		NewStats.MaxReflectedSpeedMultiplier = FMath::Max(
			1.0f,
			PlayerStatsData->MaxReflectedSpeedMultiplier);
		NewStats.BaseReflectedProjectileScale = FMath::Max(
			1.0f,
			PlayerStatsData->BaseReflectedProjectileScale);
		NewStats.CloseRangeThreshold = FMath::Max(0.0f, PlayerStatsData->CloseRangeThreshold);
		NewStats.CloseRangePierceCount = FMath::Max(0, PlayerStatsData->CloseRangePierceCount);
		NewStats.CloseRangeProjectileScale = FMath::Max(1.0f, PlayerStatsData->CloseRangeProjectileScale);
		NewStats.ComboExtraProjectileSpreadAngle = FMath::Clamp(
			PlayerStatsData->ComboExtraProjectileSpreadAngle,
			0.0f,
			90.0f);
		NewStats.OverdriveProjectileCount = FMath::Clamp(PlayerStatsData->OverdriveProjectileCount, 1, 5);
		NewStats.OverdriveSpreadAngleDegrees = FMath::Clamp(
			PlayerStatsData->OverdriveSpreadAngleDegrees,
			0.0f,
			180.0f);
		NewStats.OverdriveProjectileScale = FMath::Max(1.0f, PlayerStatsData->OverdriveProjectileScale);
		NewStats.OverdrivePierceCount = FMath::Max(0, PlayerStatsData->OverdrivePierceCount);
		NewStats.ReflectionHalfAngleDegrees = FMath::Clamp(
			PlayerStatsData->ParryHalfAngleDegrees,
			0.0f,
			180.0f);
	}
	if (RewardComponent) { RewardComponent->ApplyModifiers(NewStats); }
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	if (const auto* Lab = FRLLabTuning::Find(GetWorld()))
	{
		NewStats.ReflectionRange *= Lab->Get(FRLLabTuning::Range) / 100.f;
		NewStats.PerfectParryOuterBandWidth = FMath::Min(NewStats.PerfectParryOuterBandWidth, NewStats.ReflectionRange);
		NewStats.ReflectionCooldown *= Lab->Get(FRLLabTuning::ParryDelay) / 100.f;
		NewStats.SuccessfulParryCooldown *= Lab->Get(FRLLabTuning::ParryDelay) / 100.f;
		BatStrikeDamage *= Lab->Get(FRLLabTuning::Bat) / 100.f;
	}
#endif
	Stats = NewStats;
	OnStateChanged.Broadcast();
}

bool URLParryComponent::CanParry() const
{
	return IsValid(GetOwner()) && Cast<ACharacter>(GetOwner()) && ProgressionComponent && RewardComponent && FeedbackComponent
		&& CanPerformParry.IsBound() && CanPerformParry.Execute();
}

FRLParryViewState URLParryComponent::GetViewState() const
{
	FRLParryViewState State;
	State.Stats = Stats;
	State.EnhancementLevel = ProgressionComponent ? ProgressionComponent->GetEnhancementLevel() : 1;
	State.bAttemptInProgress = bParryAttemptInProgress;
	State.bActive = bParryActive;
	State.bOnCooldown = bParryOnCooldown;
	return State;
}

void URLParryComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (IsInBacklash()) { TickBacklash(DeltaTime); return; }
	if (HasHeldReturn()) { UpdateAim(); return; }
	if (bParryActive && CanParry())
	{
		UpdateParry();
	}
	if (IsAttemptInProgress()) { return; }
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (!CanParry() || (Now > BatFollowUpUntil && Now > FastParryUntil && Now > BufferedSwingUntil))
	{
		ClearFollowUp();
		return;
	}
	if (Now <= BufferedSwingUntil && !bParryOnCooldown &&
		!(CanUseBatFollowUp() && FeedbackComponent->IsHitStopActive()))
	{
		const bool bAim = bBufferedAimHeld;
		BufferedSwingUntil = -1.0;
		bBufferedAimHeld = false;
		if (TryStartParry() && bAim) { BeginAimInput(); }
	}
}

void URLParryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FinishAim(true);
	SetComponentTickEnabled(false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ParryAttemptTimerHandle);
		World->GetTimerManager().ClearTimer(ParryCooldownTimerHandle);
	}
	bParryAttemptInProgress = false;
	bParryActive = false;
	bParryOnCooldown = false;
	CanPerformParry.Unbind();
	Super::EndPlay(EndPlayReason);
}

void URLParryComponent::ResetForRetry()
{
	CancelParry(false);
	GetWorld()->GetTimerManager().ClearTimer(ParryCooldownTimerHandle);
	ResetParryCooldown();
}

void URLParryComponent::CancelParry(bool bDowngradeEnhancement)
{
	BacklashRemaining = 0.f;
	FinishAim(true);
	ClearFollowUp();
	if (bParryAttemptInProgress || bParryActive)
	{
		EndParry(false);
	}
	else if (ProgressionComponent)
	{
		if (bDowngradeEnhancement) { ProgressionComponent->DowngradeParryEnhancement(); }
		ResetParryChain();
	}
}

void URLParryComponent::ResetParryChain()
{
	bPlayMirroredParryNext = false;
	ProgressionComponent->ResetParryChain();
}

bool URLParryComponent::CanUseBatFollowUp() const
{
	return GetWorld() && GetWorld()->GetRealTimeSeconds() <= BatFollowUpUntil;
}

void URLParryComponent::ClearFollowUp()
{
	if (!bParryActive && !HasHeldReturn() && !IsInBacklash()) { SetComponentTickEnabled(false); }
	BatFollowUpUntil = -1.0;
	FastParryUntil = -1.0;
	BufferedSwingUntil = -1.0;
	bBufferedAimHeld = false;
}

bool URLParryComponent::TryStartParry()
{
	if (!CanParry() || HasHeldReturn() || IsInBacklash() || !GetWorld())
	{
		return false;
	}
	const bool bFastFollowUp = CanUseBatFollowUp();
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bFastParry = Now <= FastParryUntil;
	if (bParryAttemptInProgress || bParryOnCooldown || (bFastFollowUp && FeedbackComponent->IsHitStopActive()))
	{
		// Only a fresh press can queue one swing. A miss discards presses from that swing.
		if (!bParryOnCooldown || GetWorld()->GetTimerManager().GetTimerRemaining(ParryCooldownTimerHandle) <= SwingBufferSeconds)
		{
			BufferedSwingUntil = Now + SwingBufferSeconds;
			bBufferedAimHeld = false;
			SetComponentTickEnabled(true);
		}
		return false;
	}

	if (!ParryMontage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Cannot start parry: ParryMontage is not assigned."));
		return false;
	}

	// Alternate once per successful parry attempt. This is intentionally separate
	// from ProgressionComponent->GetChainCount() because one swing can reflect multiple projectiles.
	UAnimMontage* MontageToPlay = ParryMontage;
	if (bPlayMirroredParryNext && MirroredParryMontage)
	{
		MontageToPlay = MirroredParryMontage;
	}

	UAnimInstance* AnimInstance = CastChecked<ACharacter>(GetOwner())->GetMesh()->GetAnimInstance();
	if (!AnimInstance) { return false; }
	const float StartTime = FMath::Clamp(bFastParry ? GetFastParryStart(*MontageToPlay, ParryAnimationStartTime)
		: ParryAnimationStartTime, 0.0f,
		FMath::Max(0.0f, MontageToPlay->GetPlayLength() - KINDA_SMALL_NUMBER));
	const float MontageDuration = bFastFollowUp
		? AnimInstance->Montage_PlayWithBlendIn(MontageToPlay, FAlphaBlendArgs(BatFollowUpBlendTime),
			BatFollowUpPlayRate, EMontagePlayReturnType::Duration, StartTime)
		: AnimInstance->Montage_Play(MontageToPlay, 1.0f, EMontagePlayReturnType::Duration, StartTime);
	if (MontageDuration <= 0.0f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Failed to play the parry montage."));
		return false;
	}

	ClearFollowUp();
	bParryAttemptInProgress = true;
	FRLPlaytest::Event(this, TEXT("parry_attempt"));
	bBatFollowUpInProgress = bFastFollowUp;
	bFastParryInProgress = bFastParry;
	ParryAttemptId = FGuid::NewGuid();
	FeedbackComponent->PlayParrySwingSound();
	OnStateChanged.Broadcast();

	// A notify state normally ends the attempt. This timer prevents a missing or
	// interrupted notify from leaving parry input permanently locked.
	GetWorld()->GetTimerManager().SetTimer(
		ParryAttemptTimerHandle,
		FTimerDelegate::CreateUObject(this, &ThisClass::EndParry, false, false, false),
		FMath::Max(KINDA_SMALL_NUMBER, MontageDuration *
			(1.0f - StartTime / MontageToPlay->GetPlayLength())) + 0.1f,
		false);
	return true;
}

void URLParryComponent::BeginParryWindow()
{
	if (!GetWorld() || !CanParry() || !bParryAttemptInProgress || bParryActive)
	{
		return;
	}

	WindowOpenedAt = GetWorld()->GetTimeSeconds();
	bParryActive = true;
	bPlayedBlock = false;
	SetComponentTickEnabled(true);
	OnStateChanged.Broadcast();
}

bool URLParryComponent::TryParryLaser(const FVector& Contact, bool& bPerfect)
{
	if (!bParryActive || !bParryAttemptInProgress || !CanParry()) { return false; }
	// Measure the moving tip contact from the active notify, independent of the remaining tail.
	bPerfect = GetWorld()->GetTimeSeconds() - WindowOpenedAt <= .06;
	const bool bOverdrive = ProgressionComponent->GetEnhancementLevel() >= 4;
	const FRLParryResult Result{1, bPerfect, false, bOverdrive};
	FRLPlaytest::Event(this, TEXT("parry_success"));
	if (bPerfect) { FRLPlaytest::Event(this, TEXT("parry_perfect")); }
	RewardComponent->OnParrySwing(nullptr);
	RewardComponent->ApplyPerfectRecovery(Result);
	ProgressionComponent->RegisterSuccess(Result);
	FeedbackComponent->PlayLaserReturn(Contact, bPerfect, bAiming);
	EndParry(true, false, bPerfect);
	if (bOverdrive) { ProgressionComponent->ConsumeOverdriveEnhancement(); }
	return true;
}

void URLParryComponent::EndParryWindow()
{
	if (!bParryAttemptInProgress)
	{
		return;
	}
	// The outgoing montage can end its notify after the next montage has started.
	if ((bBatFollowUpInProgress || bFastParryInProgress) && !bParryActive) { return; }

	EndParry(false);
}

void URLParryComponent::UpdateParry()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	ARLProjectile* FirstNormal = nullptr;
	int32 ParriedProjectileCount = 0;
	bool bPerfectParry = false;
	bool bCloseRangeParry = false;
	FVector ParrySoundLocation = GetOwner()->GetActorLocation();
	const int32 ResultingCombo = ProgressionComponent->GetChainCount() + 1;
	const bool bOverdrive = ProgressionComponent->GetEnhancementLevel() >= 4;
	// Collision overlap queries have a Z extent. Enumerate projectiles instead
	// and let IsWithinParryArc perform the exact XY-only filtering.
	for (TActorIterator<ARLProjectile> Iterator(World); Iterator; ++Iterator)
	{
		if (!CanParry() || !bParryActive) { return; }
		ARLProjectile* Projectile = *Iterator;
		if (Projectile->IsPoolActive() && !Projectile->IsFadingOut())
		{
			bool bProjectilePerfectParry = false;
			bool bProjectileCloseRangeParry = false;
			if (TryParryProjectile(
				Projectile,
				ResultingCombo,
				bProjectilePerfectParry,
				bProjectileCloseRangeParry))
			{
				if (ParriedProjectileCount == 0)
				{
					ParrySoundLocation = Projectile->GetActorLocation();
				}
				if (!FirstNormal && Projectile->CanArmCore()) { FirstNormal = Projectile; }
				++ParriedProjectileCount;
				bPerfectParry |= bProjectilePerfectParry;
				bCloseRangeParry |= bProjectileCloseRangeParry;
			}
		}
	}

	auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
	auto* ChamberBoss = Mode ? Mode->GetChamberBoss() : nullptr;
	auto& Player = *CastChecked<ACharacter>(GetOwner());
	if (auto* Boss = Cast<ARLDirectionalShieldBoss>(ChamberBoss);
		Boss && Boss->CanParryPlate() && IsWithinParryArc(Boss->GetPlateLocation()))
	{
		ParrySoundLocation = Boss->GetPlateLocation();
		const float Distance = FVector::Dist2D(ParrySoundLocation, Player.GetActorLocation());
		bPerfectParry |= Stats.PerfectParryOuterBandWidth > 0.f &&
			Distance >= Stats.ReflectionRange - Stats.PerfectParryOuterBandWidth;
		bCloseRangeParry |= Stats.CloseRangeThreshold > 0.f && Distance <= Stats.CloseRangeThreshold;
		Boss->ParryPlate(Player.GetActorForwardVector().GetSafeNormal2D(), PressedAt >= 0.);
		if (Boss->IsPlateHeld()) { HeldPlate = Boss; }
		++ParriedProjectileCount;
	}
	FHitResult BatHit;
	const bool bHitBoss = Mode && Mode->TryStrikeChamberBoss(&Player, BatHit);
	if (bHitBoss)
	{
		FeedbackComponent->PlayBatHit(BatHit.ImpactPoint);
	}
	bool bCounterHit = false;
	bool bFinisher = bHitBoss && (!IsValid(ChamberBoss) || !ChamberBoss->IsPoolActive());
	const bool bHitEnemy = (!Mode || Mode->GetRunState() == ERLRunState::PlayingRound) &&
		TryStrikeNearbyEnemies(Player, ChamberBoss, !bHitBoss && ParriedProjectileCount == 0, bCounterHit, BatHit, &bFinisher);
	const bool bBatHit = bHitBoss || bHitEnemy;
	// Count the entire swing once, including the chamber's separate stagger targets.
	const bool bBlast = bBatHit && !bCounterHit && RewardComponent->OnBatStrike(BatHit.ImpactPoint);
	// Resolve the strongest contact once per swing, even when it also catches a projectile.
	const float BatStop = bBlast ? .105f : bFinisher ? .10f : bCounterHit ? .04f : bBatFollowUpInProgress ? .035f : .065f;
	if (bBatHit && !bCounterHit)
	{
		FeedbackComponent->PlayBatImpactSound(ParriedProjectileCount > 0);
	}
	if (ParriedProjectileCount > 0)
	{
		FRLPlaytest::Event(this, TEXT("parry_success"));
		if (bPerfectParry) { FRLPlaytest::Event(this, TEXT("parry_perfect")); }
		const FRLParryResult Result{ParriedProjectileCount, bPerfectParry, bCloseRangeParry, bOverdrive};
		RewardComponent->OnParrySwing(FirstNormal);
		RewardComponent->ApplyPerfectRecovery(Result);
		ProgressionComponent->RegisterSuccess(Result);
		FeedbackComponent->PlayParryImpactSound(ParrySoundLocation, ProgressionComponent->GetEnhancementLevel(), bPerfectParry);
		if (!HeldShots.ContainsByPredicate([](const FHeldShot& Held) { return Held.IsOverload(); }))
		{
			FeedbackComponent->TriggerParryHitStop(bPerfectParry, bOverdrive, bBatHit ? BatStop : 0.f);
		}
		else if (bBlast) { FeedbackComponent->TriggerHitStop(BatStop); }
		EndParry(true, bBatHit, bPerfectParry);
		if (bOverdrive)
		{
			ProgressionComponent->ConsumeOverdriveEnhancement();
		}
	}
	else if (bBatHit)
	{
		FRLPlaytest::Event(this, TEXT("bat_only"));
		FeedbackComponent->TriggerHitStop(BatStop);
		EndParry(true, true);
	}
}

bool URLParryComponent::TryStrikeNearbyEnemies(APawn& Player, ARLEnemyCharacter* ChamberBoss, bool bAllowCounter, bool& bCounterHit, FHitResult& FirstHit, bool* bFinisher)
{
	if (BatStrikeDamage <= 0.0f || !Player.IsPlayerControlled()) { return false; }
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BatStrikeTargets), false, &Player);
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	if (bAllowCounter) { Objects.AddObjectTypesToQuery(URLEnemyShieldComponent::CollisionChannel); }
	GetWorld()->OverlapMultiByObjectType(Overlaps, Player.GetActorLocation(), FQuat::Identity,
		Objects, FCollisionShape::MakeSphere(ARLEnemyCharacter::BatStrikeRange), Query);

	TArray<ARLEnemyCharacter*, TInlineAllocator<8>> Targets;
	// The exposed R01 optic is WorldDynamic, so a pawn-only overlap misses its outer edge.
	if (IsValid(ChamberBoss) && !ChamberBoss->RequiresBatHit() && ChamberBoss->GetBatTargetRadius() > 0.f)
	{
		Targets.Add(ChamberBoss);
	}
	for (const FOverlapResult& Overlap : Overlaps)
	{
		auto* Enemy = Cast<ARLEnemyCharacter>(Overlap.GetActor());
		// Bosses that require a bat hit use the chamber's strike rules and damage limits.
		if (IsValid(Enemy) && (Enemy != ChamberBoss || !Enemy->RequiresBatHit()))
		{
			Targets.AddUnique(Enemy);
		}
	}

	bool bHit = false;
	ARLEnemyCharacter* CounterTarget = nullptr;
	ARLEnemyCharacter* Blocked = nullptr;
	for (ARLEnemyCharacter* Enemy : Targets)
	{
		FHitResult Hit;
		bool bBlocked = false;
		if (!IsValid(Enemy)) { continue; }
		auto* Twin = Cast<ARLCrossReturnBoss>(Enemy);
		if (!Enemy->TryGetBatHit(Player, Hit, bAllowCounter && (Enemy != ChamberBoss || Twin),
			bPlayedBlock ? nullptr : &bBlocked)) { continue; }
		if (bBlocked)
		{
			if (!Blocked || Player.GetSquaredDistanceTo(Enemy) < Player.GetSquaredDistanceTo(Blocked)) { Blocked = Enemy; }
			continue;
		}
		if (Enemy->IsShieldEmitterActive())
		{
			if (!CounterTarget || Player.GetSquaredDistanceTo(Enemy) < Player.GetSquaredDistanceTo(CounterTarget))
			{
				CounterTarget = Enemy;
			}
			continue;
		}
		// Consume the opening swing so it cannot also damage the newly staggered twin.
		const bool bBackflow = Twin && Twin->TryBatBackflow();
		if (bBackflow || Enemy->TakeBatHit(BatStrikeDamage * RewardComponent->GetBatMultiplier(), &Player) > 0.0f)
		{
			if (!bHit && !FirstHit.GetActor()) { FirstHit = Hit; }
			if (bFinisher && !bBackflow && (!IsValid(Enemy) || !Enemy->IsPoolActive())) { *bFinisher = true; }
			FeedbackComponent->PlayBatHit(Hit.ImpactPoint);
			bHit = true;
			if (bBackflow) { break; }
		}
	}
	// A blocked swing remains active. Only a scheduled counter grants bat recovery.
	if (!bHit && IsValid(CounterTarget) && CounterTarget->ProvokeBatCounter())
	{
		bCounterHit = true;
		FeedbackComponent->PlayBarrierHit(*CounterTarget, (Player.GetActorLocation() - CounterTarget->GetActorLocation()).GetSafeNormal2D(), true);
		return true;
	}
	if (!bHit && IsValid(Blocked))
	{
		bPlayedBlock = true;
		FeedbackComponent->PlayBarrierHit(*Blocked, (Player.GetActorLocation() - Blocked->GetActorLocation()).GetSafeNormal2D(), false);
	}
	return bHit;
}

bool URLParryComponent::IsWithinParryArc(const FVector& Location) const
{
	const FVector OffsetToProjectile = Location - GetOwner()->GetActorLocation();
	if (OffsetToProjectile.SizeSquared2D() > FMath::Square(Stats.ReflectionRange))
	{
		return false;
	}

	const FVector DirectionToProjectile = OffsetToProjectile.GetSafeNormal2D();
	const FVector ForwardDirection = GetOwner()->GetActorForwardVector().GetSafeNormal2D();
	const float MinimumForwardDot =
		FMath::Cos(FMath::DegreesToRadians(Stats.ReflectionHalfAngleDegrees));
	return FVector::DotProduct(ForwardDirection, DirectionToProjectile) >= MinimumForwardDot;
}

bool URLParryComponent::TryParryProjectile(
	ARLProjectile* Projectile,
	int32 ResultingCombo,
	bool& bOutPerfectParry,
	bool& bOutCloseRangeParry)
{
	bOutPerfectParry = false;
	bOutCloseRangeParry = false;
	if (!IsValid(Projectile) || Projectile->IsReflected() ||
		Projectile->IsExcludedFromParryAttempt(ParryAttemptId) || !IsWithinParryArc(Projectile->GetActorLocation()))
	{
		return false;
	}

	const float DistanceToProjectile = FVector::Dist2D(
		Projectile->GetActorLocation(),
		GetOwner()->GetActorLocation());

	if (!Projectile->CanBeReflected())
	{
		return false;
	}

	const float PerfectBandInnerRadius = FMath::Max(
		0.0f,
		Stats.ReflectionRange - Stats.PerfectParryOuterBandWidth);
	const bool bPerfectParry = Stats.PerfectParryOuterBandWidth > 0.0f &&
		DistanceToProjectile >= PerfectBandInnerRadius &&
		DistanceToProjectile <= Stats.ReflectionRange;
	const bool bCloseRangeParry = Stats.CloseRangeThreshold > 0.0f &&
		DistanceToProjectile <= Stats.CloseRangeThreshold;
	const int32 RewardLevel = ProgressionComponent->PreviewNextSuccess();
	const bool bOverdrive = ProgressionComponent->GetEnhancementLevel() >= 4;
	const bool bMaximumSpeed = bCloseRangeParry || RewardLevel >= 2;

	const bool bExplosive = Projectile->IsExplosive();
	// Bombs keep their incoming speed, with only the round reward bonus applied.
	const float SpeedMultiplier = bExplosive
		? 1.0f + (RewardComponent ? FMath::Max(0.0f, RewardComponent->GetReflectedSpeedBonus()) : 0.0f)
		: (bMaximumSpeed ? Stats.MaxReflectedSpeedMultiplier : Projectile->GetBaseReflectedSpeedMultiplier());

	FRLProjectileReflectionParams ReflectionParams;
	ReflectionParams.ParryAttemptId = ParryAttemptId;
	ReflectionParams.SpeedMultiplier = SpeedMultiplier;
	// Use the same previewed level as the existing speed/extra-projectile rewards.
	ReflectionParams.DamageMultiplier = Stats.EnhancementDamageMultipliers[FMath::Clamp(RewardLevel, 1, 4) - 1];
	ReflectionParams.VisualScaleMultiplier = bOverdrive
		? Stats.OverdriveProjectileScale
		: (bCloseRangeParry ? Stats.CloseRangeProjectileScale : Stats.BaseReflectedProjectileScale);
	ReflectionParams.PierceCount = bOverdrive
		? Stats.OverdrivePierceCount
		: (bCloseRangeParry ? Stats.CloseRangePierceCount : Stats.BasePierceCount);
	ReflectionParams.ReflectionChain = ResultingCombo;
	ReflectionParams.bPerfectParry = bPerfectParry;
	ReflectionParams.bCloseRangeParry = bCloseRangeParry;
	ReflectionParams.bOverdrive = bOverdrive;

	const int32 SplitCount = Projectile->IsBossRallyShot() ? 1 :
		Stats.GetReflectedProjectileCount(bPerfectParry, RewardLevel, bOverdrive);
	if (Projectile->IsBossRallyShot()) { ReflectionParams.PierceCount = 0; }
	float SplitSpreadAngle = bPerfectParry ? Stats.PerfectSplitAngleDegrees : 0.0f;
	const bool bGuardProjectile = Projectile->IsGuardProjectile();
	if (RewardLevel >= 3)
	{
		if (SplitSpreadAngle <= 0.0f)
		{
			SplitSpreadAngle = Stats.ComboExtraProjectileSpreadAngle;
		}
	}
	if (bOverdrive)
	{
		SplitSpreadAngle = Stats.OverdriveSpreadAngleDegrees;
	}
	if (bGuardProjectile)
	{
		ReflectionParams.PierceCount = 0;
	}
	if (Projectile->IsRallyProjectile())
	{
		ReflectionParams.PierceCount = FMath::Clamp(ReflectionParams.PierceCount, 0, 1);
	}
	TArray<FVector> SplitDirections;
	SplitDirections.Reserve(SplitCount + 1);
	const FVector ParryDirection = GetOwner()->GetActorForwardVector().GetSafeNormal();
	// Keep the original projectile on aim. Even fans need a center shot, odd fans already have one.
	const bool bCenterPerfectFan = bPerfectParry && SplitSpreadAngle > 0.f;
	if (bCenterPerfectFan) { SplitDirections.Add(ParryDirection); }
	for (int32 SplitIndex = 0; SplitIndex < SplitCount; ++SplitIndex)
	{
		if (bCenterPerfectFan && SplitIndex * 2 == SplitCount - 1) { continue; }
		const float SplitAlpha = SplitCount > 1
			? static_cast<float>(SplitIndex) / static_cast<float>(SplitCount - 1)
			: 0.5f;
		const float SplitAngle = FMath::Lerp(
			-SplitSpreadAngle * 0.5f,
			SplitSpreadAngle * 0.5f,
			SplitAlpha);
		SplitDirections.Add(ParryDirection.RotateAngleAxis(SplitAngle, FVector::UpVector));
	}

	const FVector Incoming = Projectile->IsBossRallyShot() ? Projectile->GetVelocity().GetSafeNormal2D() : FVector::ZeroVector;
	const float IncomingExplosiveSpeed = bExplosive ? Projectile->GetTravelSpeed() : 0.0f;
	const auto* Shooter = Cast<ARLEnemyCharacter>(Projectile->GetOwner());
	const auto* Attack = Shooter ? Shooter->FindComponentByClass<URLEnemyAttackComponent>() : nullptr;
	const bool bBatCounter = Attack && Attack->IsBatCounter(*Projectile);
	if (!Projectile->Reflect(GetOwner(), CastChecked<ACharacter>(GetOwner()), SplitDirections[0], ReflectionParams))
	{
		return false;
	}
	if (bBatCounter) { URLCampaignVera::Cue(this, TEXT("R01Reply")); }
	SpawnAdditionalReflectedProjectiles(Projectile, SplitDirections, ReflectionParams, IncomingExplosiveSpeed);
	HoldReturn(Projectile, SplitDirections[0], Incoming);
	bOutPerfectParry = bPerfectParry;
	bOutCloseRangeParry = bCloseRangeParry;

	return true;
}

void URLParryComponent::SpawnAdditionalReflectedProjectiles(
	ARLProjectile* SourceProjectile,
	const TArray<FVector>& SplitDirections,
	const FRLProjectileReflectionParams& ReflectionParams,
	float IncomingExplosiveSpeed)
{
	if (!IsValid(SourceProjectile) || SplitDirections.Num() <= 1)
	{
		return;
	}

	UWorld* World = GetWorld();
	URLProjectilePoolSubsystem* PoolSubsystem = World
		? World->GetSubsystem<URLProjectilePoolSubsystem>()
		: nullptr;
	if (!PoolSubsystem)
	{
		return;
	}

	const FVector SpawnLocation = SourceProjectile->GetActorLocation();
	for (int32 SplitIndex = 1; SplitIndex < SplitDirections.Num(); ++SplitIndex)
	{
		const FVector SplitDirection = SplitDirections[SplitIndex].GetSafeNormal();
		const FTransform SpawnTransform(SplitDirection.Rotation(), SpawnLocation);
		ARLProjectile* SplitProjectile = PoolSubsystem->AcquireProjectile(
			SourceProjectile->GetClass(),
			SpawnTransform,
			GetOwner(),
			CastChecked<ACharacter>(GetOwner()));
		if (SplitProjectile)
		{
			SplitProjectile->CopyLaunchOrigin(*SourceProjectile);
			SplitProjectile->InitializeFromDefinition(
				SourceProjectile->GetProjectileDefinition(),
				GetOwner(),
				SourceProjectile->IsExplosive() || SourceProjectile->IsRallyProjectile() || SourceProjectile->IsGuardProjectile());
			if (IncomingExplosiveSpeed > 0.0f)
			{
				SplitProjectile->SetProjectileSpeed(IncomingExplosiveSpeed, SplitDirection);
			}
		}
		if (!SplitProjectile ||
			!SplitProjectile->Reflect(GetOwner(), CastChecked<ACharacter>(GetOwner()), SplitDirection, ReflectionParams))
		{
			if (SplitProjectile)
			{
				SplitProjectile->ReturnToPool();
			}
		}
		else { HoldReturn(SplitProjectile, SplitDirection); }
	}
}

void URLParryComponent::EndParry(bool bSucceeded, bool bBatFollowUp, bool bPerfectParry)
{
	if (!bParryAttemptInProgress && !bParryActive)
	{
		return;
	}

	bParryAttemptInProgress = false;
	bParryActive = false;
	bBatFollowUpInProgress = false;
	bFastParryInProgress = false;
	GetWorld()->GetTimerManager().ClearTimer(ParryAttemptTimerHandle);

	if (!bSucceeded)
	{
		ClearFollowUp();
		ProgressionComponent->DowngradeParryEnhancement();
		ResetParryChain();
	}
	else
	{
		bPlayMirroredParryNext = !bPlayMirroredParryNext;
	}

	// A damaging bat contact earns one fast swing, even if the same swing also parried a shot.
	if (bBatFollowUp)
	{
		BatFollowUpUntil = GetWorld()->GetRealTimeSeconds() + BatFollowUpWindowSeconds;
	}
	else if (bSucceeded)
	{
		FastParryUntil = GetWorld()->GetRealTimeSeconds() + FastParryWindowSeconds;
	}
	SetComponentTickEnabled(bSucceeded || HasHeldReturn());
	const float CooldownDuration = bBatFollowUp ? 0.0f : bSucceeded
		? Stats.SuccessfulParryCooldown
		: Stats.ReflectionCooldown;

	GetWorld()->GetTimerManager().ClearTimer(ParryCooldownTimerHandle);
	if (CooldownDuration <= 0.0f)
	{
		bParryOnCooldown = false;
		OnStateChanged.Broadcast();
		if (bSucceeded)
		{
			FeedbackComponent->ShowParrySuccessIndicator(bPerfectParry);
		}
		else
		{
			FeedbackComponent->ClearParrySuccessIndicator();
		}
		return;
	}

	bParryOnCooldown = true;
	OnStateChanged.Broadcast();
	if (bSucceeded)
	{
		FeedbackComponent->ShowParrySuccessIndicator(bPerfectParry);
	}
	else
	{
		FeedbackComponent->ClearParrySuccessIndicator();
	}
	GetWorld()->GetTimerManager().SetTimer(
		ParryCooldownTimerHandle,
		this,
		&ThisClass::ResetParryCooldown,
		CooldownDuration,
		false);
}

void URLParryComponent::ResetParryCooldown()
{
	bParryOnCooldown = false;
	OnStateChanged.Broadcast();
}

