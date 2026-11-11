#pragma once

#include "CoreMinimal.h"
#include "Framework/RLPoolStorage.h"
#include "Subsystems/WorldSubsystem.h"
#include "RLEnemyPoolSubsystem.generated.h"

class ARLEnemyCharacter;

USTRUCT()
struct FRLEnemyPoolBucket
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<ARLEnemyCharacter>> InactiveEnemies;
};

UCLASS()
class REFLECTIONLAB_API URLEnemyPoolSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Enemy Pool")
	void PrewarmPool(TSubclassOf<ARLEnemyCharacter> EnemyClass, int32 DesiredInactiveCount);

	UFUNCTION(BlueprintCallable, Category = "Enemy Pool")
	ARLEnemyCharacter* AcquireEnemy(
		TSubclassOf<ARLEnemyCharacter> EnemyClass,
		const FTransform& SpawnTransform);

	UFUNCTION(BlueprintCallable, Category = "Enemy Pool")
	void ReleaseEnemy(ARLEnemyCharacter* Enemy);
	bool IsAcquired(const ARLEnemyCharacter* Enemy) const;
	bool AdoptActiveEnemy(ARLEnemyCharacter* Enemy);
#if WITH_DEV_AUTOMATION_TESTS
	// Lifecycle-only benchmark access: no subsystem instance, bucket, lease or reuse.
	static ARLEnemyCharacter* CreateUnpooledForBenchmark(UWorld* World, const FTransform& Transform);
	static void DestroyUnpooledForBenchmark(ARLEnemyCharacter* Enemy);
#endif

private:
	FRLPoolLeases Leases;
	ARLEnemyCharacter* SpawnEnemy(TSubclassOf<ARLEnemyCharacter> EnemyClass);

	UPROPERTY()
	TMap<TSubclassOf<ARLEnemyCharacter>, FRLEnemyPoolBucket> EnemyPools;
};
