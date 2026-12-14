#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLDirectionalShieldBoss.generated.h"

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
	FSimpleDelegate OnBankHit;
	void ReleaseMirror(ARLProjectileMirrorWall& Wall);
	void BeginCaptureCounter();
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
	float CounterDelay = 0.f;
	bool bCounterBurst = false;
	void FacePlayer();
	void ResumeMirrorAttacks();
	static constexpr float ReformDuration = 0.8f;
	float ReformRemaining = 0.f;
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
