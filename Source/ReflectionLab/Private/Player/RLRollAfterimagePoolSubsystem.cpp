#include "Player/RLRollAfterimagePoolSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Player/RLRollAfterimage.h"
#include "Framework/RLPoolDiagnosticsSubsystem.h"

void URLRollAfterimagePoolSubsystem::RemoveInvalidEntries()
{
	AllAfterimages.RemoveAll([](const ARLRollAfterimage* Image) { return !IsValid(Image); });
	InactiveAfterimages.RemoveAll([](const ARLRollAfterimage* Image) { return !IsValid(Image); });
}

void URLRollAfterimagePoolSubsystem::PrewarmPool(int32 DesiredCount,
	USkeletalMeshComponent* Source, UMaterialInterface* Material)
{
	if (bShuttingDown || !IsValid(Source) || Source->GetWorld() != GetWorld() ||
		!Source->GetSkeletalMeshAsset() || !IsValid(Material) || DesiredCount <= 0)
	{
		return;
	}
	RemoveInvalidEntries();
	for (ARLRollAfterimage* Image : InactiveAfterimages)
	{
		if (!Image->PrepareResources(Source, Material)) { return; }
	}
	const int32 Limit = RLPoolStorage::GetMaxInactive();
	const int32 Target = Limit > 0 ? FMath::Min(DesiredCount, Limit) : DesiredCount;
	while (AllAfterimages.Num() < Target)
	{
		ARLRollAfterimage* Image = SpawnAfterimage();
		if (!Image) { break; }
		InactiveAfterimages.Add(Image);
		if (!Image->PrepareResources(Source, Material)) { break; }
	}
}

ARLRollAfterimage* URLRollAfterimagePoolSubsystem::AcquireAfterimage(
	USkeletalMeshComponent* Source, UMaterialInterface* Material,
	const FLinearColor& Color, float Duration, float Opacity)
{
	if (bShuttingDown || !IsValid(Source) || Source->GetWorld() != GetWorld() ||
		!Source->GetSkeletalMeshAsset() || !IsValid(Material) ||
		!FMath::IsFinite(Duration) || Duration <= 0.0f || !FMath::IsFinite(Opacity))
	{
		return nullptr;
	}
	RemoveInvalidEntries();
	const bool bReused = !InactiveAfterimages.IsEmpty();
	ARLRollAfterimage* Image = InactiveAfterimages.IsEmpty()
		? SpawnAfterimage() : RLPoolStorage::PopValid(InactiveAfterimages);
	if (!Image) { return nullptr; }
	Leases.Acquire(Image);
	if (!Image->ActivateFromPool(Source, Material, Color, Duration, Opacity))
	{
		ReleaseAfterimage(Image);
		return nullptr;
	}
	URLPoolDiagnosticsSubsystem::Acquired(Image,TEXT("RollAfterimage"),bReused);
	return Image;
}

void URLRollAfterimagePoolSubsystem::ReleaseAfterimage(ARLRollAfterimage* Afterimage)
{
	if (bShuttingDown || !IsValid(Afterimage) || Afterimage->GetWorld() != GetWorld() ||
		!Leases.Release(Afterimage))
	{
		return;
	}
	Afterimage->DeactivateForPool();
	URLPoolDiagnosticsSubsystem::Released(Afterimage,TEXT("RollAfterimage"));
	if (RLPoolStorage::CanRetain(InactiveAfterimages.Num())) { InactiveAfterimages.Add(Afterimage); }
	else { AllAfterimages.RemoveSingleSwap(Afterimage); Afterimage->Destroy(); }
}

ARLRollAfterimage* URLRollAfterimagePoolSubsystem::SpawnAfterimage()
{
	UWorld* World = GetWorld();
	if (!World || bShuttingDown) { return nullptr; }
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARLRollAfterimage* Image = World->SpawnActor<ARLRollAfterimage>(
		ARLRollAfterimage::StaticClass(), FTransform::Identity, Parameters);
	if (Image)
	{
		Image->DeactivateForPool();
		AllAfterimages.Add(Image);
		URLPoolDiagnosticsSubsystem::Created(Image,TEXT("RollAfterimage"));
	}
	return Image;
}

void URLRollAfterimagePoolSubsystem::Deinitialize()
{
	bShuttingDown = true;
	Leases.Reset();
	for (ARLRollAfterimage* Image : AllAfterimages)
	{
		if (IsValid(Image) && !Image->IsActorBeingDestroyed())
		{
			Image->DeactivateForPool();
			Image->Destroy();
		}
	}
	InactiveAfterimages.Reset();
	AllAfterimages.Reset();
	Super::Deinitialize();
}
