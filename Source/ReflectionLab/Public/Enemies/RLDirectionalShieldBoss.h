#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLDirectionalShieldBoss.generated.h"

class USoundBase;
class URLMirrorBossPresentationComponent;
class ARLProjectileMirrorWall;
class URLExplosiveBossPresentationComponent;
class UDecalComponent;
class URLBossChargeComponent;

UCLASS()
class REFLECTIONLAB_API ARLDirectionalShieldBoss : public ARLEnemyCharacter
{
	GENERATED_BODY()

public:
	ARLDirectionalShieldBoss();
	void ConfigureChamberStrafe(const FVector& RoomCenter);
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual bool TryAbsorbReflectedProjectile(const FVector& Incoming = FVector::ZeroVector, const ARLProjectile* Shot = nullptr) override;
	virtual float TakeBatHit(float DamageAmount, APawn* Attacker) override;
	TDelegate<void(bool)> OnBankHit;
	FSimpleDelegate OnMirrorCounter;
	void PlayMirrorClaimSound() const;
	void ReleaseMirror(ARLProjectileMirrorWall& Wall);
	void BeginCaptureCounter();
	float GetStaggerSecondsLeft() const { return bStaggered ? FMath::Max(0.f, RecoveryRemaining) : 0.f; }
	bool IsThrowingShield() const { return ThrowPhase != EThrowPhase::Idle; }
	bool CanParryPlate() const;
	FVector GetPlateLocation() const;
	void ParryPlate(const FVector& Direction, bool bHold);
	bool IsPlateHeld() const { return ThrowPhase == EThrowPhase::Held; }
	void LaunchPlate(const FVector& Direction, bool bDiscard);
	bool PreviewPlate(const FVector& Direction, TArray<FVector>& Path) const;
	bool IsCounterPending() const { return bCounterBurst; }
	void FireAfterCharge();
	void DisableShield(float Duration, bool bFullStagger);
	void UpdateShieldRecovery(float DeltaSeconds);
	void StopMirrorFight();
	void UpdateHoverPresentation(float DeltaTime, bool bOccupied);
	bool IsReformingBarrier() const { return ReformRemaining > 0.f; }
	bool IsShieldDisabled() const { return RecoveryRemaining > 0.f || IsReformingBarrier(); }
	bool IsFrontalShield(const UPrimitiveComponent* Surface) const;
	FTransform GetShieldShotTransform(float ProjectileRadius) const;
	virtual float GetFacingTurnDegreesPerSecond() const override { return FacingTurnDegreesPerSecond; }

protected:
	virtual void BeginPlay() override;
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const override;

private:
	friend class FRLTutorialRewardTest;
	enum class EThrowPhase : uint8 { Idle, Warning, Outbound, Rebound, Returning, Held, Reflected, Banked };
	enum class EPlateHit : uint8 { None, Body, Neutral, Hostile, Solid };
	EPlateHit TracePlate(const FVector& Start, const FVector& Direction, float Distance, FHitResult& Hit) const;
	void UpdateReturnedPlate(float DeltaSeconds);
	void SetPlateTint(const FLinearColor& Tint);
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PlateMaterial;
	EThrowPhase ThrowPhase = EThrowPhase::Idle;
	FTransform ShieldHome;
	FVector ThrowDirection = FVector::ZeroVector;
	float ThrowTime = 0.f;
	float ThrowWindup = 0.f;
	static constexpr float PlateLaunchSpeed = 2080.f;
	static constexpr float LeadShotSpeed = 1600.f;
	static constexpr float LeadShotInterval = 0.24f;
	bool bThrowContact = false;
	bool bPlateParried = false;
	int32 PlateBanks = 0;
	static constexpr int32 MaxPlateBanks = 2;
	bool BeginShieldThrow();
	void UpdateShieldThrow(float DeltaSeconds);
	void CancelShieldThrow();
	bool TryAlternateAttack();
	bool IsFacingIncoming(const FVector& TowardSource) const;
	UPROPERTY(VisibleAnywhere, Category="Shield")
	TObjectPtr<UStaticMeshComponent> FrontalShield;
	UPROPERTY(VisibleAnywhere, Category="Shield")
	TObjectPtr<UStaticMeshComponent> SweepPreview;
	UPROPERTY(VisibleAnywhere, Category="Shield|Charge")
	TObjectPtr<URLBossChargeComponent> ShieldCharge;
	UPROPERTY(VisibleAnywhere, Category="Shield|Charge")
	TObjectPtr<UDecalComponent> ShieldChargeWarning;
	UPROPERTY(VisibleAnywhere, Category="Shield")
	TObjectPtr<URLExplosiveBossPresentationComponent> StaggerPresentation;
	UPROPERTY(VisibleAnywhere, Category="Hover")
	TObjectPtr<UStaticMeshComponent> HoverHull;
	UPROPERTY(VisibleAnywhere, Category="Hover")
	TObjectPtr<UStaticMeshComponent> HoverRotor;
	UPROPERTY(VisibleAnywhere, Category="Hover")
	TObjectPtr<UStaticMeshComponent> HoverLift;
	UPROPERTY(VisibleAnywhere, Category="Hover")
	TObjectPtr<UStaticMeshComponent> HoverIris;
	UPROPERTY(VisibleAnywhere, Category="Hover")
	TObjectPtr<UStaticMeshComponent> HoverFrame;
	UPROPERTY(VisibleAnywhere, Category="Hover")
	TObjectPtr<UStaticMeshComponent> HoverRams;
	UPROPERTY(VisibleAnywhere, Category="Hover")
	TObjectPtr<URLMirrorBossPresentationComponent> HoverPresentation;
	UPROPERTY(EditDefaultsOnly, Category="Mirror|Audio")
	TObjectPtr<USoundBase> MirrorClaimSound;
	UPROPERTY(EditDefaultsOnly, Category="Mirror|Audio")
	TObjectPtr<USoundBase> MirrorReclaimSound;

	float CounterDelay = 0.f;
	bool bCounterBurst = false;
	void FacePlayer();
	void ResumeMirrorAttacks();
	static constexpr float ReformDuration = 0.8f;
	float ReformRemaining = 0.f;
	TWeakObjectPtr<class ARLExpandingRingAttack> ReformRing;
	float RecoveryRemaining = 0.f;
	bool bStaggered = false;
	float StaggerEndHealth = 0.f;
	void FinishShieldRecovery();
	virtual void ApplyCombatDamage(float DamageAmount) override;
	int32 PatternIndex = 0;

	UPROPERTY(EditDefaultsOnly, Category="Shield", meta=(ClampMin="0", ClampMax="89"))
	float ShieldHalfAngle = 55.0f;

	UPROPERTY(EditDefaultsOnly, Category="Shield", meta=(ClampMin="1"))
	float FacingTurnDegreesPerSecond = 115.0f;
};
