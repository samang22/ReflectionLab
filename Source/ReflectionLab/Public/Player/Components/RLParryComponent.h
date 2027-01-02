#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "Player/RLPlayerCombatTypes.h"
#include "RLParryComponent.generated.h"

class ACharacter;
class APawn;
class ARLProjectile;
class ARLProjectileMirrorWall;
class ARLDirectionalShieldBoss;
class ARLEnemyCharacter;
class UAnimMontage;
class URLPlayerStatsDataAsset;
class URLParryProgressionComponent;
class URLRunRewardComponent;
class URLParryFeedbackComponent;
struct FRLProjectileReflectionParams;

DECLARE_MULTICAST_DELEGATE(FRLParryStateChangedSignature);
DECLARE_DELEGATE_RetVal(bool, FRLCanPerformParrySignature);

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLParryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLParryComponent();
	float GetReflectionRange() const { return Stats.ReflectionRange; }
	void Initialize(URLParryProgressionComponent* Progression, URLRunRewardComponent* Rewards,
		URLParryFeedbackComponent* Feedback);
	void Configure(const URLPlayerStatsDataAsset* PlayerStatsData);
	bool TryStartParry();
	void BeginAimInput();
	bool ReleaseAimInput();
	const TArray<FVector>& GetAimPath() const { return AimPath; }
	bool IsDoubleBankOnTarget() const { return bDoubleBankOnTarget; }
	void BeginParryWindow();
	void EndParryWindow();
	void CancelParry(bool bDowngradeEnhancement);
	void ResetForRetry();
	bool IsInBacklash() const { return BacklashRemaining > 0.f; }
	bool IsAttemptInProgress() const { return bParryAttemptInProgress || HasHeldReturn() || IsInBacklash(); }
	bool TryParryLaser(const FVector& Contact, bool& bPerfect);
	double GetAimPressTime() const { return PressedAt; }
	bool IsHoldingAimInput() const;
	bool IsActive() const { return bParryActive; }
	bool IsOnCooldown() const { return bParryOnCooldown; }
	FRLParryViewState GetViewState() const;
	FRLParryStateChangedSignature OnStateChanged;
	FRLCanPerformParrySignature CanPerformParry;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Animation", meta = (AllowPrivateAccess = "true", DisplayName = "Parry Montage"))
	TObjectPtr<UAnimMontage> ParryMontage;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Animation", meta = (AllowPrivateAccess = "true", DisplayName = "Mirrored Parry Montage"))
	TObjectPtr<UAnimMontage> MirroredParryMontage;

private:
	friend class FRLTutorialRewardTest;
	friend class FRLPlayerRollTest;
	friend class FRLTwinCoreTest;
	struct FHeldShot
	{
		TWeakObjectPtr<ARLProjectile> Shot;
		uint64 Serial;
		FVector Direction;
		float Speed;
		float Offset;
		FVector Incoming = FVector::ZeroVector;
		double CaughtAt = 0.;
		bool IsOverload() const { return !Incoming.IsNearlyZero(); }
	};
	TArray<FHeldShot> HeldShots;
	TWeakObjectPtr<ARLDirectionalShieldBoss> HeldPlate;
	bool HasHeldReturn() const { return !HeldShots.IsEmpty() || HeldPlate.IsValid() || bAiming; }
	TArray<FVector> AimPath;
	bool bDoubleBankOnTarget = false;
	TWeakObjectPtr<ARLProjectileMirrorWall> PreviewBanks[2];
	double PressedAt = -1.;
	float PreviousDilation = 1.f;
	bool bAiming = false;
	void HoldReturn(ARLProjectile* Shot, const FVector& Direction, FVector Incoming = FVector::ZeroVector);
	bool UpdateOverloadHold(bool bReleasing = false);
	void TickBacklash(float DeltaSeconds);
	FVector BacklashDirection = FVector::ZeroVector;
	float BacklashRemaining = 0.f;
	void UpdateAim();
	void BuildAimPath(const FVector& Start, const FVector& Direction, float Radius);
	bool FinishAim(bool bDiscard);
	FGuid ParryAttemptId;
	float ParryAnimationStartTime = 0.08f;
	bool CanParry() const;
	void UpdateParry();
	bool IsWithinParryArc(const FVector& Location) const;
	bool TryStrikeNearbyEnemies(APawn& Player, ARLEnemyCharacter* ChamberBoss, bool bAllowCounter, bool& bCounterHit, FHitResult& FirstHit, bool* bFinisher = nullptr);
	bool TryParryProjectile(ARLProjectile* Projectile, int32 ResultingCombo,
		bool& bOutPerfectParry, bool& bOutCloseRangeParry);
	void SpawnAdditionalReflectedProjectiles(ARLProjectile* SourceProjectile,
		const TArray<FVector>& SplitDirections, const FRLProjectileReflectionParams& ReflectionParams,
		float IncomingExplosiveSpeed);
	void EndParry(bool bSucceeded, bool bBatFollowUp = false, bool bPerfectParry = false);
	void ResetParryCooldown();
	void ResetParryChain();
	bool CanUseBatFollowUp() const;
	void ClearFollowUp();
	UPROPERTY(Transient)
	TObjectPtr<URLParryProgressionComponent> ProgressionComponent;
	UPROPERTY(Transient)
	TObjectPtr<URLRunRewardComponent> RewardComponent;
	UPROPERTY(Transient)
	TObjectPtr<URLParryFeedbackComponent> FeedbackComponent;
	FRLParryStats Stats;
	float BatStrikeDamage = 4.0f;
	FTimerHandle ParryAttemptTimerHandle;
	FTimerHandle ParryCooldownTimerHandle;
	bool bParryAttemptInProgress = false;
	double WindowOpenedAt = -1.;
	bool bParryActive = false;
	bool bPlayedBlock = false;
	bool bParryOnCooldown = false;
	bool bPlayMirroredParryNext = false;
	double BatFollowUpUntil = -1.0;
	bool bBatFollowUpInProgress = false;
	double FastParryUntil = -1.0;
	bool bFastParryInProgress = false;
	double BufferedSwingUntil = -1.0;
	bool bBufferedAimHeld = false;
};

