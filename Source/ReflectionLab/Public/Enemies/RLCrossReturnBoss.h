#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLCrossReturnBoss.generated.h"

UCLASS()
class REFLECTIONLAB_API ARLCrossReturnBoss : public ARLEnemyCharacter
{
	GENERATED_BODY()

public:
	ARLCrossReturnBoss();
	void LinkTwin(ARLCrossReturnBoss& Partner, bool bPrimary);
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile) override;
	virtual bool GetProjectileOriginTint(FLinearColor& OutTint) const override;

protected:
	virtual bool UsesPersonalBarrier() const override { return false; }
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const override { return MeleeAttacker != nullptr; }
	virtual void ApplyCombatDamage(float DamageAmount) override;
	virtual void Die() override;

private:
	ARLCrossReturnBoss* GetLinkedTwin() const;

	UPROPERTY(VisibleAnywhere, Category="Twin")
	TObjectPtr<UStaticMeshComponent> SourceMarker;
	UPROPERTY(EditDefaultsOnly, Category="Twin")
	TObjectPtr<UMaterialInterface> LeftMarkerMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Twin")
	TObjectPtr<UMaterialInterface> RightMarkerMaterial;
	TWeakObjectPtr<ARLCrossReturnBoss> Twin;
	uint64 TwinActivationSerial = 0;
	uint64 LinkedActivationSerial = 0;
	bool bPrimaryTwin = false;
};
