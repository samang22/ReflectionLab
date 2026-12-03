#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLOverloadRallyBoss.generated.h"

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
	bool IsExposed() const { return Phase == EPhase::Exposed; }
	bool IsRallyInProgress() const { return Phase == EPhase::Rally; }
	bool IsRallyOpportunity() const { return Phase == EPhase::Charging || Phase == EPhase::OpeningShot; }
	int32 GetOverloadCount() const { return OverloadCount; }
	int32 GetRequiredReturns() const { return FMath::Max(1, RequiredReturns); }
	virtual void Tick(float DeltaSeconds) override;
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

protected:
	virtual void Die() override;
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const override;

private:
	enum class EPhase : uint8 { Inactive, Combat, Charging, OpeningShot, Rally, Exposed };
	void BeginOrdinaryCombat(float Delay);
	void UpdateOrdinaryCombat(APawn& Player, float Now);
	bool PrepareRallyShot(APawn& Player);
	void FadeOrdinaryRing();
	void ClearHostileOrdinaryShots();
	void UpdateDodge(float DeltaSeconds, float Now);
	void TryStartDodge(float Now);
	void StopDodge();
	bool HasLiveRallyShot() const;
	void RefreshShieldTint();
	FVector ChooseReturnDirection(const APawn& Player, const FVector& ShotLocation) const;

	UPROPERTY(VisibleAnywhere, Category="Rally")
	TObjectPtr<URLExplosiveBossPresentationComponent> StaggerPresentation;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	int32 RequiredReturns = 3;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float OpeningSpeed = 850.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float MaximumReturnSpeed = 1600.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float ReturnSpeedMultiplier = 1.4f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="0"))
	float ReturnLateralOffset = 175.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="0.1"))
	float ExposedSeconds = 4.5f;
	UPROPERTY(EditDefaultsOnly, Category="Rally")
	TObjectPtr<USoundBase> RallyChargeSound;
	UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="1"))
	float DodgeDistance = 190.0f;
	UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="0.1"))
	float DodgeDuration = 0.28f;
	UPROPERTY(Transient)
	TObjectPtr<URLProjectileDefinitionDataAsset> RallyDefinition;
	TWeakObjectPtr<ARLExpandingRingAttack> OrdinaryRing;
	TWeakObjectPtr<UAudioComponent> ChargeAudio;
	TWeakObjectPtr<ARLProjectile> RallyShot;
	uint64 RallyShotSerial = 0;
	float NextActionTime = 0.0f;
	float PendingSpeed = 0.0f;
	FVector PendingDirection = FVector::ZeroVector;
	FVector DodgeDirection = FVector::ZeroVector;
	FTransform RestMeshTransform;
	float DodgeElapsed = 0.0f;
	float NextDodgeCheckTime = 0.0f;
	int32 OverloadCount = 0;
	int32 OrdinaryAttackIndex = 0;
	EPhase Phase = EPhase::Inactive;
};
