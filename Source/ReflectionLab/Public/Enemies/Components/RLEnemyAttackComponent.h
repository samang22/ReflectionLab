#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/RLDifficultyScheduleDataAsset.h"
#include "Enemies/Components/RLEnemyAttackSchedule.h"
#include "RLEnemyAttackComponent.generated.h"

class URLLinearChamberComponent;
class ARLProjectile;
class ARLExpandingRingAttack;
class USceneComponent;
class ARLProjectileMirrorWall;
struct FRLEnemyCombatRow;

// Owns attack timing, pattern selection and spawning. The character keeps the
// virtual Fire entrypoint so derived enemies can still customize each shot.
UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLEnemyAttackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLEnemyAttackComponent();
	void Configure(const FRLEnemyCombatRow& Config, TSubclassOf<ARLProjectile> NewProjectileClass,
		USceneComponent* NewMuzzlePoint, bool bAutoStart);
	void ActivateForPool();
	void DeactivateForPool();
	void ApplyDifficultyPhase(const FRLDifficultyPhase& DifficultyPhase);
	void ApplyWaveDefinition(const FRLWaveDefinition& WaveDefinition);
	void StartFiring();
	// A visual deadline only. The existing attack or pattern still owns the release.
	static constexpr float ShotWindup = .30f;
	void PrepareShot(float SecondsUntilFire);
	void CancelShotPose();
	double GetShotPoseRemaining() const;
	bool IsPreparingShot() const;
	void EnableBatCounter() { bBatCounterEnabled = true; }
	bool CanProvokeBatCounter() const;
	bool CanShowBatBlock() const { return bBatCounterEnabled && !bBatCounterPending; }
	bool ProvokeBatCounter();
	bool IsBatCounter(const ARLProjectile& Projectile) const;
	bool HasPendingBurstShots() const { return Cadence.HasShots(); }
	void SetOpeningShotDelay(float DelaySeconds);
	void SetCrossfireRoom(URLLinearChamberComponent* Room);
	bool TryStartCrossfireAttack(bool bSniper = false);
	struct FEscortCounters
	{
		struct FSlot { TWeakObjectPtr<ARLProjectile> Shot; uint64 Serial; };
		TArray<FSlot> Active;
		int32 Limit = 2;
		int32 Shooters = 0;
		static constexpr float ShotGap = .15f;
	};
	void EnableOvercharge(int32 Order, const TSharedRef<FEscortCounters>& Group, float ChargeDuration = 0.f);
	bool TryCounterShot(ARLProjectile& Shot);
	bool IsOvercharged() const { return bOvercharged; }
	void ShowOvercharge();
	void ClearOvercharge();
	void EnableBankRings() { BankShotsUntilRing = 3; }
	void SetChamberBurst(int32 ShotCount, float ShotGap);
	bool FireStandaloneRing() { return SpawnRingAttack() != nullptr; }
	void SetSupportAttackRate(float Rate) { SupportAttackRate = FMath::IsFinite(Rate) ? FMath::Clamp(Rate, 1.0f, 3.0f) : 1.0f; }
	float GetSupportAttackRate() const { return SupportAttackRate; }
	void StopFiring();
	void SetCleanupPressure(float Rate, bool bIncomingShot, float MaxIdleWait, float RetryDelay);
	void ClearCleanupPressure();
	TSubclassOf<ARLProjectile> GetProjectileClass() const { return ProjectileClass; }
	float GetCleanupAttackRate() const { return CleanupAttackRate; }
	void SetExperimentAttackAllowed(bool bAllowed, bool bResume = true);
	void PauseAutoFire(float Seconds);
	bool IsExperimentAttackAllowed() const { return bExperimentAttackAllowed && !AutoFirePause.IsValid(); }
	void Fire();
	float GetDefaultReturnSpeed() const;
	int32 FireBeamFlankShots(FVector Origin, FVector Direction, float Length);
	bool FireFormationShot(const FVector& Target, float Speed);
	bool FireControlledShot(float SpeedOverride = 0.f, URLProjectileDefinitionDataAsset* Definition = nullptr,
		float FanDegrees = 0.f, TOptional<FVector> FixedTarget = {}, int32 FanPairs = 1, uint32 VolleyId = 0);
	bool IsBatCounterPending() const { return bBatCounterPending; }
	void SetAimMirror(ARLProjectileMirrorWall* Mirror);
	void PlayLaunchSound(const URLProjectileDefinitionDataAsset* Definition, const FVector& Location) const;
	void SetTutorialCombatControlled(bool bControlled);
	bool FireTutorialProjectile(URLProjectileDefinitionDataAsset* ProjectileDefinition);
	ARLExpandingRingAttack* PrepareScriptedRingAttack();

	FSimpleDelegate OnFireShot;
	FSimpleDelegate OnShotSpawned;
	FSimpleDelegate OnShotPoseChanged;
	TDelegate<bool()> OnAlternateAttack;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FRLTutorialRewardTest;
	TWeakObjectPtr<ARLProjectileMirrorWall> AimMirror;
	void CacheBaseCombatValues();
	void ResetPoolState();
	void QueueBurst(float Delay);
	void BeginBurst();
	void ReleaseBatCounter();
	bool bBatCounterEnabled = false;
	bool bBatCounterPending = false;
	TWeakObjectPtr<ARLProjectile> BatCounterShot;
	uint64 BatCounterSerial = 0;
	double NextBatCounterTime = 0.;
	void FireNextShot();
	void ScheduleNextBurst(bool bReposition);
	void RandomizePatternStart();
	bool UsesAttackVariation() const;
	void FireWeightedPattern();
	ARLExpandingRingAttack* SpawnRingAttack(bool bAutoStart = true);
	bool SpawnProjectile(URLProjectileDefinitionDataAsset* ProjectileDefinition,
		ERLShotPattern ShotPattern = ERLShotPattern::Single,
		float CrossLateralOffset = 90.0f, float CrossTargetOffset = 110.0f, float SpeedOverride = 0.f, float FanDegrees = 0.f,
		TOptional<FVector> FixedTarget = {}, int32 FanPairs = 1, uint32 VolleyId = 0);

	UPROPERTY(Transient)
	TSubclassOf<ARLProjectile> ProjectileClass;
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> MuzzlePoint;
	UPROPERTY(Transient)
	TObjectPtr<URLProjectileDefinitionDataAsset> DefaultProjectileDefinition;
	UPROPERTY(Transient)
	TArray<FRLProjectileSpawnRule> ProjectileRules;
	UPROPERTY(Transient)
	FRLRingAttackSpawnRule RingAttackRule;

	FRLEnemyAttackSchedule Cadence;
	double ShotPoseDeadline = -1.;
	FRLEnemyAttackVariation AttackVariation;
	float AttackInterval = 3.0f;
	float SupportAttackRate = 1.0f;
	float CleanupAttackRate = 1.0f;
	float CleanupRetryDelay = 0.15f;
	bool bCleanupIncomingShot = false;
	int32 ShotsPerBurst = 1;
	TWeakObjectPtr<URLLinearChamberComponent> CrossfireRoom;
	float TimeBetweenShots = 0.5f;
	float InitialFireDelay = 1.0f;
	float BaseAttackInterval = 3.0f;
	int32 BaseShotsPerBurst = 1;
	float BaseTimeBetweenShots = 0.5f;
	double NextRingAttackTime = 0.0;
	int32 DefaultProjectileWeight = 12;
	bool bUseWeightedPatterns = false;
	bool bOvercharged = false;
	bool bCounterSpent = false;
	bool bPredictShot = false;
	int32 TransferOrder = INDEX_NONE;
	TSharedPtr<FEscortCounters> EscortCounters;
	FTimerHandle CounterTimer;
	FTimerHandle AutoFirePause;
	TWeakObjectPtr<ARLProjectile> HeldCounter;
	uint64 HeldSerial = 0;
	ARLProjectile* ResolveCounter() const;
	void ReleaseCounter(float Speed);
	TWeakObjectPtr<class UTextRenderComponent> ChargeMarker;
	int32 BankShotsUntilRing = 0;
	int32 ShotsFiredSinceActivation = 0;
	int32 PatternShotOffset = 0;
	bool bExperimentAttackAllowed = true;
	bool bExecutingAlignedShot = false;
	bool bAutoStartFiring = true;
	bool bTutorialCombatControlled = false;
};
