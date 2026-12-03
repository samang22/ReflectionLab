#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLDirectionalShieldBoss.generated.h"

UCLASS()
class REFLECTIONLAB_API ARLDirectionalShieldBoss : public ARLEnemyCharacter
{
	GENERATED_BODY()

public:
	ARLDirectionalShieldBoss();
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile) override;
	virtual float GetFacingTurnDegreesPerSecond() const override { return FacingTurnDegreesPerSecond; }

protected:
	virtual bool UsesPersonalBarrier() const override { return false; }
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const override;

private:
	bool IsFacingIncoming(const FVector& TowardSource) const;
	UPROPERTY(VisibleAnywhere, Category="Shield")
	TObjectPtr<UStaticMeshComponent> FrontalShield;

	UPROPERTY(EditDefaultsOnly, Category="Shield", meta=(ClampMin="0", ClampMax="89"))
	float ShieldHalfAngle = 55.0f;

	UPROPERTY(EditDefaultsOnly, Category="Shield", meta=(ClampMin="1"))
	float FacingTurnDegreesPerSecond = 115.0f;
};
