#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLDirectionalShieldBoss.generated.h"

class UDecalComponent;
class URLBossChargeComponent;

UCLASS()
class REFLECTIONLAB_API ARLDirectionalShieldBoss : public ARLEnemyCharacter
{
	GENERATED_BODY()

public:
	ARLDirectionalShieldBoss();
	void ConfigureChamberStrafe(const FVector& RoomCenter);
	bool IsFrontalShield(const UPrimitiveComponent* Surface) const;
	FTransform GetShieldShotTransform(float ProjectileRadius) const;
	virtual float GetFacingTurnDegreesPerSecond() const override { return FacingTurnDegreesPerSecond; }

protected:
	virtual void BeginPlay() override;
	virtual bool UsesPersonalBarrier() const override { return false; }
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
	int32 PatternIndex = 0;

	UPROPERTY(EditDefaultsOnly, Category="Shield", meta=(ClampMin="0", ClampMax="89"))
	float ShieldHalfAngle = 55.0f;

	UPROPERTY(EditDefaultsOnly, Category="Shield", meta=(ClampMin="1"))
	float FacingTurnDegreesPerSecond = 115.0f;
};
