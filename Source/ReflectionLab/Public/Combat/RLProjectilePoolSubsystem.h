#pragma once

#include "CoreMinimal.h"
#include "Framework/RLPoolStorage.h"
#include "Subsystems/WorldSubsystem.h"
#include "RLProjectilePoolSubsystem.generated.h"

class ARLProjectile;

USTRUCT()
struct FRLProjectilePoolBucket
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<ARLProjectile>> InactiveProjectiles;
};

UCLASS()
class REFLECTIONLAB_API URLProjectilePoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Projectile Pool")
	void PrewarmPool(TSubclassOf<ARLProjectile> ProjectileClass, int32 DesiredInactiveCount);

	UFUNCTION(BlueprintCallable, Category = "Projectile Pool")
	ARLProjectile* AcquireProjectile(
		TSubclassOf<ARLProjectile> ProjectileClass,
		const FTransform& SpawnTransform,
		AActor* NewOwner,
		APawn* NewInstigator);

	void ReleaseProjectile(ARLProjectile* Projectile);
	bool IsAcquired(const ARLProjectile* Projectile) const;
	// Explicit entry for level-spawned actors returning themselves for the first time.
	bool AdoptActiveProjectile(ARLProjectile* Projectile);

private:
	FRLPoolLeases Leases;
	ARLProjectile* SpawnProjectile(TSubclassOf<ARLProjectile> ProjectileClass);

	UPROPERTY(Transient)
	TMap<TSubclassOf<ARLProjectile>, FRLProjectilePoolBucket> ProjectilePools;
};
