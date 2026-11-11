#include "Combat/RLProjectilePoolSubsystem.h"

#include "Combat/RLProjectile.h"
#include "Engine/World.h"
#include "Framework/RLPoolDiagnosticsSubsystem.h"

void URLProjectilePoolSubsystem::PrewarmPool(
	TSubclassOf<ARLProjectile> ProjectileClass,
	int32 DesiredInactiveCount)
{
	if (!ProjectileClass || DesiredInactiveCount <= 0)
	{
		return;
	}

	FRLProjectilePoolBucket& Pool = ProjectilePools.FindOrAdd(ProjectileClass);
	Pool.InactiveProjectiles.RemoveAll(
		[](const TObjectPtr<ARLProjectile>& Projectile)
		{
			return !IsValid(Projectile);
		});

	const int32 Limit = RLPoolStorage::GetMaxInactive();
	const int32 Target = Limit > 0 ? FMath::Min(DesiredInactiveCount, Limit) : DesiredInactiveCount;
	while (Pool.InactiveProjectiles.Num() < Target)
	{
		ARLProjectile* Projectile = SpawnProjectile(ProjectileClass);
		if (!Projectile)
		{
			break;
		}

		Pool.InactiveProjectiles.Add(Projectile);
	}
}

ARLProjectile* URLProjectilePoolSubsystem::AcquireProjectile(
	TSubclassOf<ARLProjectile> ProjectileClass,
	const FTransform& SpawnTransform,
	AActor* NewOwner,
	APawn* NewInstigator)
{
	if (!ProjectileClass)
	{
		return nullptr;
	}

	FRLProjectilePoolBucket& Pool = ProjectilePools.FindOrAdd(ProjectileClass);
	ARLProjectile* Projectile = RLPoolStorage::PopValid(Pool.InactiveProjectiles);

	const bool bReused = IsValid(Projectile);
	if (!Projectile)
	{
		Projectile = SpawnProjectile(ProjectileClass);
	}

	if (Projectile)
	{
		Leases.Acquire(Projectile);
		URLPoolDiagnosticsSubsystem::Acquired(Projectile,TEXT("Projectile"),bReused);
		Projectile->ActivateProjectile(SpawnTransform, NewOwner, NewInstigator);
	}

	return Projectile;
}

bool URLProjectilePoolSubsystem::AdoptActiveProjectile(ARLProjectile* Projectile)
{
	if (!IsValid(Projectile) || Projectile->GetWorld() != GetWorld() || !Projectile->IsPoolActive()) { return false; }
	if (!Leases.Contains(Projectile))
	{
		Leases.Acquire(Projectile);
		URLPoolDiagnosticsSubsystem::Created(Projectile, TEXT("Projectile"));
		URLPoolDiagnosticsSubsystem::Acquired(Projectile, TEXT("Projectile"), false);
	}
	return true;
}

bool URLProjectilePoolSubsystem::IsAcquired(const ARLProjectile* Projectile) const
{
	return Leases.Contains(Projectile);
}

void URLProjectilePoolSubsystem::ReleaseProjectile(ARLProjectile* Projectile)
{
	if (!IsValid(Projectile) || Projectile->GetWorld() != GetWorld() || !Leases.Release(Projectile))
	{
		return;
	}

	Projectile->DeactivateForPool();
	URLPoolDiagnosticsSubsystem::Released(Projectile,TEXT("Projectile"));
	auto& Inactive = ProjectilePools.FindOrAdd(Projectile->GetClass()).InactiveProjectiles;
	if (RLPoolStorage::CanRetain(Inactive.Num())) { Inactive.Add(Projectile); }
	else { Projectile->Destroy(); }
}

ARLProjectile* URLProjectilePoolSubsystem::SpawnProjectile(
	TSubclassOf<ARLProjectile> ProjectileClass)
{
	UWorld* World = GetWorld();
	if (!World || !ProjectileClass)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ARLProjectile* Projectile = World->SpawnActor<ARLProjectile>(
		ProjectileClass,
		FTransform::Identity,
		SpawnParameters);

	if (Projectile)
	{
		Projectile->DeactivateForPool();
		URLPoolDiagnosticsSubsystem::Created(Projectile,TEXT("Projectile"));
	}

	return Projectile;
}
