#include "Combat/RLRingAttackPoolSubsystem.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Engine/World.h"
#include "Framework/RLPoolDiagnosticsSubsystem.h"
#include "Kismet/GameplayStatics.h"

ARLExpandingRingAttack* URLRingAttackPoolSubsystem::AcquireRing(const FTransform& Transform,
	AActor* NewOwner, APawn* NewInstigator, URLRingAttackDataAsset* Data, bool bAutoStart)
{
	if (!GetWorld() || GetWorld()->bIsTearingDown) { return nullptr; }
	ARLExpandingRingAttack* Ring = RLPoolStorage::PopValid(InactiveRings);
	const bool bReused = IsValid(Ring);
	if (!Ring)
	{
		Ring = GetWorld()->SpawnActorDeferred<ARLExpandingRingAttack>(ARLExpandingRingAttack::StaticClass(),
			Transform, NewOwner, NewInstigator, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Ring) { return nullptr; }
		Ring->bAutoStart = false;
		UGameplayStatics::FinishSpawningActor(Ring, Transform);
		URLPoolDiagnosticsSubsystem::Created(Ring, TEXT("RingAttack"));
	}
	Leases.Acquire(Ring);
	URLPoolDiagnosticsSubsystem::Acquired(Ring, TEXT("RingAttack"), bReused);
	Ring->ActivateFromPool(Transform, NewOwner, NewInstigator, Data, bAutoStart);
	return Ring->IsPoolActive() ? Ring : nullptr;
}

void URLRingAttackPoolSubsystem::ReleaseRing(ARLExpandingRingAttack* Ring)
{
	if (!IsValid(Ring) || Ring->GetWorld() != GetWorld() || !Leases.Release(Ring)) { return; }
	Ring->DeactivateForPool();
	URLPoolDiagnosticsSubsystem::Released(Ring, TEXT("RingAttack"));
	if (RLPoolStorage::CanRetain(InactiveRings.Num())) { InactiveRings.Add(Ring); }
	else { Ring->Destroy(); }
}
