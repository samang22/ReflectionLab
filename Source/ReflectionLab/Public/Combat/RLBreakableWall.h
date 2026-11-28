#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLBreakableWall.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

DECLARE_MULTICAST_DELEGATE(FRLBreakableWallBroken);

UCLASS(Blueprintable, meta = (DisplayName = "RL Breakable Wall"))
class REFLECTIONLAB_API ARLBreakableWall : public AActor
{
	GENERATED_BODY()

public:
	ARLBreakableWall();
	void HitByNormalProjectile(const FVector& ImpactLocation);
	void HitByExplosion(const FVector& ExplosionLocation);
	int32 GetRemainingHealth() const { return RemainingHealth; }
	UStaticMeshComponent* GetWallMesh() const { return WallMesh; }
	void SetRequiresExplosion(bool bRequired) { bRequiresExplosion = bRequired; }
	FRLBreakableWallBroken OnBroken;

private:
	void ApplyHit(int32 Damage, const FVector& HitLocation);
	void PlayDebris(const FVector& Location, bool bBroken);

	static constexpr int32 MaxHealth = 10;

	UPROPERTY(VisibleAnywhere, Category = "Wall")
	TObjectPtr<UStaticMeshComponent> WallMesh;

	UPROPERTY(VisibleAnywhere, Category = "Wall")
	TObjectPtr<UInstancedStaticMeshComponent> DamageCracks;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Wall")
	int32 RemainingHealth = MaxHealth;

	UPROPERTY(EditAnywhere, Category = "Wall")
	bool bRequiresExplosion = false;
};
