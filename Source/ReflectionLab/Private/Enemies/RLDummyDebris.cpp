#include "Enemies/RLDummyDebris.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyKitComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Enemies/Components/RLEnemyFeedbackComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"

ARLDummyDebris::ARLDummyDebris()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
}

UStaticMeshComponent* ARLDummyDebris::Place(UStaticMesh* Mesh, const FTransform& Start)
{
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
	Piece->SetStaticMesh(Mesh);
	Piece->SetMaterial(0, nullptr);
	Piece->SetWorldTransform(Start, false, nullptr, ETeleportType::TeleportPhysics);
	Piece->SetOverlayMaterial(FinishingFlash);
	Piece->SetVisibility(true);
	return Piece;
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
		Piece->SetOverlayMaterial(nullptr);
	}

	Age = 0.f;
	Origin = Pose.GetComponentLocation();
	const auto* Enemy = Cast<ARLEnemyCharacter>(Pose.GetOwner());
	const auto* Kit = Enemy ? Enemy->TrialKit.Get() : nullptr;
	Role = Kit ? Kit->GetRole() : ERLEnemyKit::None;
	LaunchDirection = Direction * (Enemy && Enemy->bBatFinisher && Role != ERLEnemyKit::None ? 1.65 : 1.);
	Forward = Enemy ? Enemy->GetActorForwardVector() : FVector::ForwardVector;
	auto* Feedback = Pose.GetOwner()->FindComponentByClass<URLEnemyFeedbackComponent>();
	FinishingFlash = Feedback ? Feedback->DetachFinishingFlash() : nullptr;
	bWaitingForImpact = FinishingFlash != nullptr;
	HitTime = GetWorld()->GetRealTimeSeconds();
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
		Place(Part.Value, Start);
	}
	BodyCount = InitialScales.Num();
	// Copy poses now. Never keep component or dynamic material references to the next lease.
	if (Kit)
	{
		int32 K = 0;
		for (auto& Source : Kit->ActiveParts())
		{
			UStaticMesh* Mesh = Source->GetStaticMesh();
			if (!Mesh) { continue; }
			auto* Piece = Place(Mesh, Source->GetComponentTransform());
			if (!Afterglow.IsValidIndex(K)) { Afterglow.Add(nullptr); }
			auto& Light = Afterglow[K++];
			auto* Material = Mesh->GetMaterial(0);
			if (!Light || Light->Parent != Material)
			{
				Light = UMaterialInstanceDynamic::Create(Material, this);
			}
			if (Light)
			{
				Light->SetScalarParameterValue(TEXT("Glow"), 3.f);
				Piece->SetMaterial(0, Light);
			}
		}
	}
	if (!bWaitingForImpact) { LaunchPieces(); }
	SetActorTickEnabled(!InitialScales.IsEmpty());
	return !InitialScales.IsEmpty();
}

void ARLDummyDebris::LaunchPieces()
{
	bWaitingForImpact = false;
	for (int32 I = 0; I < InitialScales.Num(); ++I)
	{
		auto* Piece = Pieces[I].Get();
		Piece->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Piece->SetSimulatePhysics(true);
		const FVector Outward = (Piece->GetComponentLocation() - Origin).GetSafeNormal2D();
		FVector Speed = LaunchDirection * 180.f + Outward * 100.f +
			FMath::VRand() * 110.f + FVector::UpVector * FMath::FRandRange(155.f, 310.f);
		FVector Spin = FMath::VRand() * FMath::FRandRange(260.f, 650.f);
		const int32 K = I - BodyCount;
		if (K >= 0)
		{
			if (Role == ERLEnemyKit::Ram && K == 0) { Speed += Forward * 280; }
			if (Role == ERLEnemyKit::Rebound && (K == 1 || K == 2))
			{
				Spin = -Piece->GetRightVector() * 950.;
				Speed += Forward * 225;
				Speed.Z *= .48;
			}
			if (Role == ERLEnemyKit::Guard && K >= 1 && K <= 6) { Speed += Outward * 135; Spin *= .48; }
			if (Role == ERLEnemyKit::Sniper && K == 1) { Spin = FVector(130, 220, 720); }
			if (Role == ERLEnemyKit::Duelist) { Speed += Outward * 220; }
			if (Role == ERLEnemyKit::Laser)
			{
				Speed = K >= 2 ? Speed * .28 - Outward * 85 : Speed * .7;
				Spin *= .45;
			}
		}
		Piece->SetPhysicsLinearVelocity(Speed);
		Piece->SetPhysicsAngularVelocityInDegrees(Spin);
	}
}

void ARLDummyDebris::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Freeze only the detached pose. The dead enemy is already available for a new pool lease.
	if (FinishingFlash)
	{
		const float Seconds = GetWorld()->GetRealTimeSeconds() - HitTime;
		URLEnemyFeedbackComponent::FadeImpact(*FinishingFlash, Seconds);
		if (bWaitingForImpact && Seconds < .10f) { return; }
		if (bWaitingForImpact) { LaunchPieces(); }
		if (Seconds >= .12f)
		{
			for (auto& Piece : Pieces) { Piece->SetOverlayMaterial(nullptr); }
			FinishingFlash = nullptr;
		}
	}
	const float Previous = Age;
	Age += DeltaSeconds;
	const bool bHasGear = InitialScales.Num() > BodyCount;
	if (bHasGear && Previous < 1.5f)
	{
		for (int32 K = 0; K < InitialScales.Num()-BodyCount; ++K)
		{
			if (!Afterglow[K]) { continue; }
			const float Delay = Role == ERLEnemyKit::Battery ? .16f*K : 0.f;
			const float Length = Role == ERLEnemyKit::Gunner ? 1.4f : Role == ERLEnemyKit::Link ? .16f : .52f;
			const float Heat = 1.f-FMath::Clamp((Age-Delay)/Length,0.f,1.f);
			Afterglow[K]->SetScalarParameterValue(TEXT("Glow"), Heat*Heat*3.f);
		}
	}
	if (Age < 2.5f) { return; }
	for (int32 I = 0; I < InitialScales.Num(); ++I)
	{
		const float SettleTime = I < BodyCount ? 2.5f : 3.f;
		if (Age < SettleTime || Previous >= SettleTime+.4f) { continue; }
		auto* Piece = Pieces[I].Get();
		if (Previous < SettleTime)
		{
			Piece->SetSimulatePhysics(false);
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (Age >= SettleTime+.4f) { Piece->SetVisibility(false); }
		else { Piece->SetWorldScale3D(InitialScales[I] * (1.f - (Age - SettleTime) / .4f)); }
	}
	if (Age >= (bHasGear ? 3.4f : 2.9f)) { SetActorTickEnabled(false); }
}
