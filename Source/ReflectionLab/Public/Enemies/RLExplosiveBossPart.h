#pragma once

#include "Combat/RLBreakableWall.h"
#include "RLExplosiveBossPart.generated.h"

class UBoxComponent;

UCLASS(Blueprintable, meta = (DisplayName = "RL Explosive Boss Part"))
class REFLECTIONLAB_API ARLExplosiveBossPart : public ARLBreakableWall
{
	GENERATED_BODY()

public:
	ARLExplosiveBossPart();
	virtual UPrimitiveComponent* GetCollisionComponent() const override;
	float GetDurabilityFraction() const { return float(GetRemainingHealth()) / FMath::Max(1, GetMaxHealth()); }
	void SetEncounterActive(bool bActive);
	virtual void HitByExplosion(const FVector& ExplosionLocation) override;

protected:
	virtual void BeginPlay() override;
	virtual int32 GetMaxHealth() const override { return MaxHealth; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Part")
	TObjectPtr<UBoxComponent> PartCollision;

	UPROPERTY(EditDefaultsOnly, Category = "Part", meta = (ClampMin = "1"))
	int32 MaxHealth = 30;

	bool bEncounterActive = false;
};
