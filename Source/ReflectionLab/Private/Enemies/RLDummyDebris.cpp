#include "Enemies/RLDummyDebris.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"

ARLDummyDebris::ARLDummyDebris()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
}

bool ARLDummyDebris::Scatter(USkeletalMeshComponent& Pose,
	const TMap<FName, TObjectPtr<UStaticMesh>>& Parts, const FVector& Direction)
{
	if (!Pose.GetSkinnedAsset() || Parts.Num() > 15) { return false; }
	for (auto& Piece : Pieces)
	{
		Piece->SetSimulatePhysics(false);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetVisibility(false);
	}

	Age = 0.f;
	InitialScales.Reset();
	const auto& Ref = Pose.GetSkinnedAsset()->GetRefSkeleton();
	for (const auto& Part : Parts)
	{
		const int32 Bone = Ref.FindBoneIndex(Part.Key);
		if (!Part.Value || Bone == INDEX_NONE) { continue; }

		// Remove bind rotation only. Each exported piece is already centered on its joint.
		FTransform Bind = FTransform::Identity;
		for (int32 I = Bone; I != INDEX_NONE; I = Ref.GetParentIndex(I))
		{
			Bind *= Ref.GetRefBonePose()[I];
		}
		Bind.SetTranslation(FVector::ZeroVector);
		const FTransform Start = Bind.Inverse() * Pose.GetBoneTransform(Bone);
		const int32 Index = InitialScales.Add(Start.GetScale3D());
		if (!Pieces.IsValidIndex(Index))
		{
			auto* NewPiece = NewObject<UStaticMeshComponent>(this);
			NewPiece->SetMobility(EComponentMobility::Movable);
			NewPiece->SetCanEverAffectNavigation(false);
			NewPiece->SetGenerateOverlapEvents(false);
			NewPiece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			NewPiece->SetCollisionObjectType(ECC_PhysicsBody);
			NewPiece->SetCollisionResponseToAllChannels(ECR_Ignore);
			NewPiece->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			NewPiece->RegisterComponent();
			Pieces.Add(NewPiece);
		}
		auto* Piece = Pieces[Index].Get();
		Piece->SetStaticMesh(Part.Value);
		Piece->SetWorldTransform(Start, false, nullptr, ETeleportType::TeleportPhysics);
		Piece->SetVisibility(true);
		Piece->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Piece->SetSimulatePhysics(true);
		const FVector Outward = (Start.GetLocation() - Pose.GetComponentLocation()).GetSafeNormal2D();
		Piece->SetPhysicsLinearVelocity(Direction * 180.f + Outward * 100.f +
			FMath::VRand() * 110.f + FVector::UpVector * FMath::FRandRange(155.f, 310.f));
		Piece->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::FRandRange(260.f, 650.f));
	}
	SetActorTickEnabled(!InitialScales.IsEmpty());
	return !InitialScales.IsEmpty();
}

void ARLDummyDebris::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	constexpr float SettleTime = 2.5f;
	constexpr float ShrinkTime = 0.4f;
	const bool bWasSimulating = Age < SettleTime;
	Age += DeltaSeconds;
	if (Age < SettleTime) { return; }

	const float Scale = 1.f - (Age - SettleTime) / ShrinkTime;
	for (int32 I = 0; I < InitialScales.Num(); ++I)
	{
		auto* Piece = Pieces[I].Get();
		if (bWasSimulating)
		{
			Piece->SetSimulatePhysics(false);
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (Scale > 0.f) { Piece->SetWorldScale3D(InitialScales[I] * Scale); }
		else { Piece->SetVisibility(false); }
	}
	if (Scale <= 0.f) { SetActorTickEnabled(false); }
}
