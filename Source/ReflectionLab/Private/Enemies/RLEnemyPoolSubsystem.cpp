#include "Enemies/RLEnemyPoolSubsystem.h"

#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLDummyDebris.h"
#include "Engine/World.h"
#include "Framework/RLPoolDiagnosticsSubsystem.h"
#include "Kismet/GameplayStatics.h"

bool URLEnemyPoolSubsystem::ScatterParts(USkeletalMeshComponent& Pose,
	const TMap<FName, TObjectPtr<UStaticMesh>>& Parts, const FVector& Direction)
{
	// Recycle the oldest burst when multiple enemies die together.
	constexpr int32 MaxBursts = 4;
	if (!DebrisPool.IsValidIndex(NextDebris)) { DebrisPool.Add(nullptr); }
	auto& Burst = DebrisPool[NextDebris];
	if (!IsValid(Burst))
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.OverrideLevel = GetWorld()->PersistentLevel;
		Burst = GetWorld()->SpawnActor<ARLDummyDebris>(Params);
	}
	NextDebris = (NextDebris + 1) % MaxBursts;
	return Burst && Burst->Scatter(Pose, Parts, Direction);
}

#if WITH_DEV_AUTOMATION_TESTS
ARLEnemyCharacter* URLEnemyPoolSubsystem::CreateUnpooledForBenchmark(UWorld* World, const FTransform& Transform)
{
	if (!World) { return nullptr; }
	auto* Enemy = World->SpawnActorDeferred<ARLEnemyCharacter>(ARLEnemyCharacter::StaticClass(), FTransform::Identity,
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Enemy) { return nullptr; }
	Enemy->bIsPoolActive = false;
	UGameplayStatics::FinishSpawningActor(Enemy, FTransform::Identity);
	Enemy->DeactivateForPool();
	Enemy->ActivateFromPool(Transform);
	return Enemy;
}

void URLEnemyPoolSubsystem::DestroyUnpooledForBenchmark(ARLEnemyCharacter* Enemy)
{
	if (!IsValid(Enemy)) { return; }
	Enemy->DeactivateForPool();
	Enemy->Destroy();
}
#endif

void URLEnemyPoolSubsystem::PrewarmPool(
	TSubclassOf<ARLEnemyCharacter> EnemyClass,
	int32 DesiredInactiveCount)
{
	if (!EnemyClass || DesiredInactiveCount <= 0)
	{
		return;
	}

	FRLEnemyPoolBucket& Pool = EnemyPools.FindOrAdd(EnemyClass);
	Pool.InactiveEnemies.RemoveAll(
		[](const ARLEnemyCharacter* Enemy)
		{
			return !IsValid(Enemy);
		});

	const int32 Limit = RLPoolStorage::GetMaxInactive();
	const int32 Target = Limit > 0 ? FMath::Min(DesiredInactiveCount, Limit) : DesiredInactiveCount;
	while (Pool.InactiveEnemies.Num() < Target)
	{
		ARLEnemyCharacter* Enemy = SpawnEnemy(EnemyClass);
		if (!Enemy)
		{
			break;
		}

		Pool.InactiveEnemies.Add(Enemy);
	}
}

ARLEnemyCharacter* URLEnemyPoolSubsystem::AcquireEnemy(
	TSubclassOf<ARLEnemyCharacter> EnemyClass,
	const FTransform& SpawnTransform)
{
	if (!EnemyClass)
	{
		return nullptr;
	}

	FRLEnemyPoolBucket& Pool = EnemyPools.FindOrAdd(EnemyClass);
	ARLEnemyCharacter* Enemy = RLPoolStorage::PopValid(Pool.InactiveEnemies);

	const bool bReused = IsValid(Enemy);
	if (!Enemy)
	{
		Enemy = SpawnEnemy(EnemyClass);
	}

	if (Enemy)
	{
		Leases.Acquire(Enemy);
		URLPoolDiagnosticsSubsystem::Acquired(Enemy,TEXT("Enemy"),bReused);
		Enemy->ActivateFromPool(SpawnTransform);
	}

	return Enemy;
}

bool URLEnemyPoolSubsystem::AdoptActiveEnemy(ARLEnemyCharacter* Enemy)
{
	if (!IsValid(Enemy) || Enemy->GetWorld() != GetWorld() || !Enemy->IsPoolActive()) { return false; }
	if (!Leases.Contains(Enemy))
	{
		Leases.Acquire(Enemy);
		URLPoolDiagnosticsSubsystem::Created(Enemy, TEXT("Enemy"));
		URLPoolDiagnosticsSubsystem::Acquired(Enemy, TEXT("Enemy"), false);
	}
	return true;
}

bool URLEnemyPoolSubsystem::IsAcquired(const ARLEnemyCharacter* Enemy) const
{
	return Leases.Contains(Enemy);
}

void URLEnemyPoolSubsystem::ReleaseEnemy(ARLEnemyCharacter* Enemy)
{
	if (!IsValid(Enemy) || Enemy->GetWorld() != GetWorld() || !Leases.Release(Enemy))
	{
		return;
	}

	Enemy->DeactivateForPool();
	URLPoolDiagnosticsSubsystem::Released(Enemy,TEXT("Enemy"));
	auto& Inactive = EnemyPools.FindOrAdd(Enemy->GetClass()).InactiveEnemies;
	if (RLPoolStorage::CanRetain(Inactive.Num())) { Inactive.Add(Enemy); }
	else { Enemy->Destroy(); }
}

ARLEnemyCharacter* URLEnemyPoolSubsystem::SpawnEnemy(
	TSubclassOf<ARLEnemyCharacter> EnemyClass)
{
	UWorld* World = GetWorld();
	if (!World || !EnemyClass)
	{
		return nullptr;
	}

	const FTransform InactiveTransform(FRotator::ZeroRotator, FVector::ZeroVector);
	ARLEnemyCharacter* Enemy = World->SpawnActorDeferred<ARLEnemyCharacter>(
		EnemyClass,
		InactiveTransform,
		nullptr,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Enemy)
	{
		return nullptr;
	}

	Enemy->bIsPoolActive = false;
	UGameplayStatics::FinishSpawningActor(Enemy, InactiveTransform);
	Enemy->DeactivateForPool();
	URLPoolDiagnosticsSubsystem::Created(Enemy,TEXT("Enemy"));
	return Enemy;
}
