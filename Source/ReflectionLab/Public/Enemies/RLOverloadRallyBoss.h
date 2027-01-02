#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLOverloadRallyBoss.generated.h"

class URLProjectileEvasionComponent;
class URLExplosiveBossPresentationComponent;
class UAudioComponent;
class USoundBase;

UCLASS()
class REFLECTIONLAB_API ARLOverloadRallyBoss : public ARLEnemyCharacter
{
	GENERATED_BODY()

public:
	ARLOverloadRallyBoss();
	void StartRallyEncounter(URLProjectileDefinitionDataAsset* Definition);
	void StopRallyEncounter();
	void OnOrdinaryParry(APawn& Player);
	void OnRallyParry(ARLProjectile& Shot, APawn& Player);
#if WITH_EDITOR
	void DebugExpose();
#endif
	float GetExposureEndTime() const { return NextActionTime; }
	bool IsLastHealthPhase() const { return HealthPhase() == 4; }
	bool IsExposed() const { return Phase == EPhase::Exposed; }
	bool IsRallyInProgress() const { return Phase == EPhase::Rally; }
	bool IsRallyOpportunity() const { return Phase == EPhase::Charging || Phase == EPhase::OpeningShot; }
	int32 GetOverloadCount() const { return OverloadCount; }
	float GetRallyDamage() const { return RallyDamage; }
	float GetRallyDamageThreshold() const { return RallyDamageThreshold + 2.f * (HealthPhase() - 1); }
	int32 GetRequiredReturns() const;
	bool IsOvercharged() const { return OverchargeEnd > 0.f; }
	bool IsRecovering() const { return Phase == EPhase::Recovery; }
	virtual float TakeBatHit(float DamageAmount, APawn* Attacker) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile) override;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Die() override;
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const override;

private:
	// Rigid pieces share the existing capsule, dodge trajectory and combat clock.
	UPROPERTY(EditDefaultsOnly, Category="Rally|Impact Tester")
	TMap<FName, TObjectPtr<class UStaticMesh>> ImpactMeshes;
	UPROPERTY()
	TObjectPtr<class USceneComponent> ImpactRoot;
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> ImpactParts;
	void CreateImpactRig();
	void BindImpactRig();
	void PoseImpactRig(float DeltaSeconds, float Now);
	void Punch(float Strength);
	FTransform RestBody;
	float StrikeAge = 1.f;
	float StrikeForce = 0.f;
	float StrikeSide = -1.f;
	float Fall = 0.f;
	float Flinch = 0.f;
	float Gait = 0.f;
	bool bImpactReady = false;

	TWeakObjectPtr<class URLRallyFocusComponent> Focus;
	enum class EPhase : uint8 { Inactive, Combat, Charging, OpeningShot, Rally, Exposed, Recovery };
	enum class EAttack : uint8 { Strafe, Slam, Dash, Fan, Rings, Combo, Orbit, Gravity };
	enum class ECounter : uint8 { Quick, Shift, Heavy, Final };
	int32 HealthPhase() const;
	int32 NextOverload(bool bPerfect) const;
	float PressureGap() const;
	void SelectChainAttack();
	void StartDuelFocus(APawn& Player, bool bFinalDuel);
	bool IsCourseBeat(int32 Beat) const;
	bool IsHeavyBeat(int32 Beat) const;
	void LockCourse(ARLProjectile& Shot, APawn& Player, float Now);
	bool BeginCounterPulse(float Now);
	bool IsPlayerPinned(const APawn& Player, const FVector& Away) const;
	UPROPERTY(Transient)
	TObjectPtr<class UInstancedStaticMeshComponent> ReturnGuide;
	TOptional<FVector> ReturnTarget;
	bool bCoursePending = false;
	int32 LastCourseSide = 0;
	int32 NormalStreak = 0;
	ECounter ChooseCounter() const;
	void StartCounter(ARLProjectile& Shot, APawn& Player, float Now);
	float LimitRallySpeed(const ARLProjectile& Shot, const APawn& Player, float Speed) const;
	void UpdateCounter(ARLProjectile& Shot, APawn& Player, float Now);
	void BeginRecovery();
	void FireVolley(const FVector& Direction, int32 Count, float Spacing, APawn* HomingTarget = nullptr, float FixedSpeed = 0.f);
	void UpdateBacklash(APawn& Player, float Now);
	float AttackInterval(float Seconds) const { return IsOvercharged() ? Seconds * .7f : Seconds; }
	void StartTravel(const FVector& Direction, float Distance, float Duration, bool bSide, FHitResult* OutWall = nullptr);
	float MeasureTravel(const FVector& Ray, float Distance, FHitResult* OutWall = nullptr) const;
	void QueueWallEscape(const FVector& Normal);
	bool bLastReturnHitWall = false;
	FVector EscapeTravel = FVector::ZeroVector;
	double EscapeAt = 0.;
	void FinishRetreat(const FHitResult& Wall);
	void ShowWallImpact(const FHitResult& Wall);
	void UpdateWallBurst(float Age);
	FVector RetreatAxis = FVector::ZeroVector;
	FVector RetreatStart = FVector::ZeroVector;
	FHitResult RetreatWall;
	FVector WallPoint = FVector::ZeroVector;
	FVector WallNormal = FVector::ZeroVector;
	float WallStrength = 0.f;
	double WallTime = -1.;
	double PerfectTime = -1.;
	UPROPERTY(Transient)
	TObjectPtr<class UInstancedStaticMeshComponent> WallBurst;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Impact Tester")
	TObjectPtr<USoundBase> WallImpactSound;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Impact Tester")
	TObjectPtr<class UMaterialInterface> SweepMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Impact Tester")
	TObjectPtr<USoundBase> SweepSound;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SweepPlane;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SweepSurface;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> SweepMID;
	static constexpr float SweepRadius = 480.f;
	static constexpr float SweepHalfAngle = 60.f;
	float SweepImpact = -1.f;
	float SweepSide = 1.f;
	void BeginSweep(float Now);
	void FinishCombo(float Now);
	void EndSweep();
	void UpdateSweep(float Now);
	void AdvanceTravel(float Dt, APawn& Player);
	void ShowLane(const FVector& From, const FVector& To, float Width);
	void ShowArcs(const FVector& End, float Charge = -1.f);
	void ClearCues();
	void FinishPattern(float Now, float Delay);
	void BeginOrdinaryCombat(float Delay);
	void UpdateOrdinaryCombat(APawn& Player, float Now);
	bool PrepareRallyShot(APawn& Player);
	void FadeOrdinaryRing();
	void EnterExposed();
	void ClearHostileOrdinaryShots();
	bool HasLiveRallyShot() const;
	void UpdateShieldTint(float DeltaSeconds);
	FVector AimRallyShot(ARLProjectile& Shot, const APawn& Player) const;

	UPROPERTY(VisibleAnywhere, Category="Dodge")
	TObjectPtr<URLProjectileEvasionComponent> Evasion;
	UPROPERTY(VisibleAnywhere, Category="Rally")
	TObjectPtr<URLExplosiveBossPresentationComponent> StaggerPresentation;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	int32 RequiredReturns = 6;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float OpeningSpeed = 1105.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float MaximumReturnSpeed = 2080.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float ReturnSpeedMultiplier = 1.4f;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Pressure", meta=(ClampMin="0"))
	float AdvanceDistance = 240.f;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Pressure", meta=(ClampMin="0"))
	float PlayerRecoilDistance = 60.f;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Pressure", meta=(ClampMin="0"))
	float PerfectRetreatDistance = 280.f;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Pressure", meta=(ClampMin="0.1"))
	float MinimumFlightTime = .26f;
	// Legacy serialized offset. Course distance now depends on phase and parry reach.
	UPROPERTY()
	float ReturnLateralOffset = 175.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="0.1"))
	float ExposedSeconds = 6.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally")
	TObjectPtr<USoundBase> RallyChargeSound;
	UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="1"))
	float DodgeDistance = 190.0f;
	UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="0.1"))
	float DodgeDuration = 0.28f;
	UPROPERTY(Transient)
	TObjectPtr<URLProjectileDefinitionDataAsset> RallyDefinition;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMeshComponent> Lane;
	UPROPERTY(Transient)
	TObjectPtr<class UInstancedStaticMeshComponent> Arcs;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMesh> LaneMesh;
	TArray<TWeakObjectPtr<ARLExpandingRingAttack>> OrdinaryRings;
	TWeakObjectPtr<UAudioComponent> ChargeAudio;
	TWeakObjectPtr<ARLProjectile> RallyShot;
	uint64 RallyShotSerial = 0;
	float NextActionTime = 0.0f;
	float PendingSpeed = 0.0f;
	bool bFinishFlash = false;
	FVector PendingDirection = FVector::ZeroVector;
	int32 OverloadCount = 0;
	int32 PerfectStreak = 0;
	bool bWeakenHeavy = false;
	bool bWeakenedShot = false;
	bool bPulsePending = false;
	bool bEscapeWarning = false;
	float EscapeAimTime = .25f;
	FVector PlayerRecoil = FVector::ZeroVector;
	float RecoilSeconds = 0.f;
	float ShieldTintProgress = 0.0f;
	EAttack Attack = EAttack::Strafe;
	int32 CompletedPatterns = 0;
	bool bRetry = false;
	float OverchargeEnd = 0.f;
	float GuidedBurstTime = 0.f;
	enum class EBacklash : uint8 { None, Windup, Retarget, Locked, Pulse, Guided };
	EBacklash Backlash = EBacklash::None;
	int32 BacklashTier = 0;
	int32 GravityHits = 0;
	float PlayerHealthAtGravityStart = 0.f;
	bool bFeint = false;
	bool bReleaseCue = false;
	float SpecialStart = 0.f;
	uint8 OrbitMask = 0;
	UPROPERTY(Transient)
	TObjectPtr<class UInstancedStaticMeshComponent> OrbitVisual;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMesh> OrbMesh;
	FVector OrbPosition(int32 Index, float Now) const;
	void UpdateSpecial(APawn& Player, float Now, float DeltaSeconds);
	void StepSpecial(APawn& Player, float Now);
	void AddCharge(APawn& Player, const FVector& At, float Damage);
	void SelectPattern();
	int32 PatternGoal() const { return HealthPhase() >= 3 ? 3 : 2; }
	void ClearSpecial();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void StartGravityView(APawn& Player);
	void UpdateGravityView(APawn& Player, float Now, float Dt);
	void StopGravityView();
	UPROPERTY(EditDefaultsOnly, Category="Rally|Gravity")
	TObjectPtr<UMaterialInterface> GravityMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Gravity", meta=(ClampMin="350", ClampMax="1200"))
	float GravityRadius = 700.f;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Gravity", meta=(ClampMin="0", ClampMax="2"))
	float DistortionStrength = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Gravity", meta=(ClampMin="0", ClampMax="4"))
	float WaveSpeed = 1.6f;
	UPROPERTY(EditDefaultsOnly, Category="Rally|Gravity", meta=(ClampMin="0", ClampMax="1"))
	float VortexStrength = .1f;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GravityMID;
	TWeakObjectPtr<class UCameraComponent> GravityCamera;
	struct FGravityBall
	{
		TWeakObjectPtr<ARLProjectile> Shot;
		uint64 Serial = 0;
	};
	FGravityBall GravityBalls[4];
	float GravityAlpha = 0.f;
	bool bUsedCombo = false;
	ECounter Counter = ECounter::Quick;
	int32 PatternStep = 0;
	int32 ChainIndex = 0;
	int32 ChainStep = 0;
	UPROPERTY(EditDefaultsOnly, Category = "Rally", meta = (ClampMin = "0.1"))
	float RallyDamageThreshold = 12.f;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Rally")
	float RallyDamage = 0.f;
	float CounterStart = 0.f;
	float StaggerEndHealth = 0.f;
	float TravelSeconds = 0.f;
	FVector TravelVelocity = FVector::ZeroVector;
	FVector DashStart = FVector::ZeroVector;
	FVector ChargeScale = FVector::OneVector;
	bool bDashContact = false;
	bool bDashCombo = false;
	bool bStrafeLeft = false;
	EPhase Phase = EPhase::Inactive;
};
