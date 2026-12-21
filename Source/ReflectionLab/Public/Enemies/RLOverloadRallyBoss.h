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
	void OnRallyParry(ARLProjectile& Shot, APawn& Player);
#if WITH_EDITOR
	void DebugExpose();
#endif
	bool IsExposed() const { return Phase == EPhase::Exposed; }
	bool IsRallyInProgress() const { return Phase == EPhase::Rally; }
	bool IsRallyOpportunity() const { return Phase == EPhase::Charging || Phase == EPhase::OpeningShot; }
	int32 GetOverloadCount() const { return OverloadCount; }
	float GetRallyDamage() const { return RallyDamage; }
	float GetRallyDamageThreshold() const { return RallyDamageThreshold; }
	int32 GetRequiredReturns() const;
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
	enum class EAttack : uint8 { Strafe, Slam, Dash, Fan, Rings, Combo };
	enum class ECounter : uint8 { Quick, Shift, Heavy, Final };
	int32 HealthPhase() const;
	void StartDuelFocus(APawn& Player, bool bFinalDuel);
	ECounter ChooseCounter() const;
	void StartCounter(ARLProjectile& Shot, APawn& Player, float Now, int32 PreviousCount);
	float LimitRallySpeed(const ARLProjectile& Shot, const APawn& Player, float Speed) const;
	void UpdateCounter(ARLProjectile& Shot, APawn& Player, float Now);
	void BeginRecovery();
	void FireVolley(const FVector& Direction, int32 Count, float Spacing);
	void StartTravel(const FVector& Direction, float Distance, float Duration, bool bSide);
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
	int32 RequiredReturns = 5;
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
	// Retained for serialized boss blueprints. Rally shots always aim at the player.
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
	bool bCancelHeavy = false;
	FVector PlayerRecoil = FVector::ZeroVector;
	float RecoilSeconds = 0.f;
	float ShieldTintProgress = 0.0f;
	EAttack Attack = EAttack::Strafe;
	EAttack ResumeAttack = EAttack::Strafe;
	bool bUsedCombo = false;
	ECounter Counter = ECounter::Quick;
	int32 PatternStep = 0;
	UPROPERTY(EditDefaultsOnly, Category = "Rally", meta = (ClampMin = "0.1"))
	float RallyDamageThreshold = 6.f;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Rally")
	float RallyDamage = 0.f;
	float CounterStart = 0.f;
	float StaggerEndHealth = 0.f;
	float TravelSeconds = 0.f;
	FVector TravelVelocity = FVector::ZeroVector;
	FVector DashStart = FVector::ZeroVector;
	FVector ChargeScale = FVector::OneVector;
	bool bDashContact = false;
	bool bStrafeLeft = false;
	EPhase Phase = EPhase::Inactive;
};
