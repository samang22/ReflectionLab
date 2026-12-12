#include "Combat/RLProjectileMirrorWall.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ARLProjectileMirrorWall::ARLProjectileMirrorWall()
{
	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MirrorVisual"));
	SetRootComponent(Visual);
	Visual->SetMobility(EComponentMobility::Movable);
	Visual->SetCollisionProfileName(TEXT("BlockAll"));
	Visual->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Visual->SetStaticMesh(Cube.Object);
}

void ARLProjectileMirrorWall::Configure(float HalfWidth, UMaterialInterface* Material, int32 BounceLimit)
{
	MaxBounces = FMath::Clamp(BounceLimit,1,8);
	SetActorScale3D(FVector(HalfWidth / 50, HalfThickness / 50, 2));
	if (Material) { Visual->SetMaterial(0, Material); }
	WallMaterial = Visual->CreateDynamicMaterialInstance(0);
	SetPossession(nullptr);
}

void ARLProjectileMirrorWall::SetPossession(APawn* Boss, bool bWarning)
{
	Possessor = Boss;
	if (!WallMaterial) { WallMaterial = Visual->CreateDynamicMaterialInstance(0); }
	if (WallMaterial)
	{
		FLinearColor Color(0.1f, 0.35f, 0.85f);
		if (Boss) { Color = FLinearColor(1.0f, 0.012f, 0.006f); }
		else if (bWarning) { Color = FLinearColor(1.0f, 0.52f, 0.015f); }
		WallMaterial->SetVectorParameterValue(TEXT("SurfaceColor"), Color);
	}
}

FVector ARLProjectileMirrorWall::GetMirroredTarget(const FVector& Target, float ProjectileRadius) const
{
	const FVector Normal = -GetActorRightVector();
	const FVector Plane = GetActorLocation() + Normal * (HalfThickness + FMath::Max(0.0f, ProjectileRadius));
	FVector Result = Target - 2 * FVector::DotProduct(Target-Plane, Normal) * Normal;
	Result.Z = Target.Z;
	return Result;
}

void ARLProjectileMirrorWall::ConfigureBounce(UProjectileMovementComponent* Movement) const
{
	if (!Movement) { return; }
	Movement->bShouldBounce = true;
	Movement->Bounciness = 1;
	Movement->Friction = 0;
	Movement->BounceVelocityStopSimulatingThreshold = 0;
}

void ARLProjectileMirrorWall::PlayDeploymentSound(bool bLocking) const
{
	if (!DeploymentSound) { return; }
	UGameplayStatics::PlaySoundAtLocation(this, DeploymentSound, GetActorLocation(),
		bLocking ? 0.8f : 0.36f, bLocking ? 0.78f : 0.94f);
}

void ARLProjectileMirrorWall::PlayRicochetFeedback(const FHitResult& Hit, const FVector& IncomingVelocity)
{
	if (!RicochetMaterial && !RicochetSound) { return; }
	if (RicochetSound && !GetWorldTimerManager().IsTimerActive(RicochetTimer))
	{
		UGameplayStatics::PlaySoundAtLocation(this, RicochetSound, Hit.ImpactPoint, 0.58f, 1.22f);
	}
	if (RicochetMaterial && !ImpactFlash)
	{
		const auto AddVisual = [this]()
		{
			auto* Mesh = NewObject<UStaticMeshComponent>(this);
			Mesh->SetupAttachment(Visual);
			Mesh->SetAbsolute(true, true, true);
			Mesh->SetStaticMesh(Visual->GetStaticMesh());
			// The scaled flash must not retain the opaque frame of a multi-section mirror.
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
			{
				Mesh->SetMaterial(Slot, RicochetMaterial);
			}
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCastShadow(false);
			Mesh->bDisallowNanite = true;
			Mesh->RegisterComponent();
			return Mesh;
		};
		ImpactFlash = AddVisual();
		OutgoingStreak = AddVisual();
	}
	if (ImpactFlash && OutgoingStreak)
	{
		const FVector Direction = IncomingVelocity.GetSafeNormal2D();
		const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
		const FVector Outgoing = Direction - 2.0 * FVector::DotProduct(Direction, Normal) * Normal;
		const FVector Contact = Hit.ImpactPoint + Normal * 9.0;
		ImpactFlash->SetWorldTransform(FTransform(GetActorRotation(), Contact, FVector(0.72, 0.12, 0.52)));
		OutgoingStreak->SetWorldTransform(FTransform(Outgoing.Rotation(), Contact + Outgoing * 94.0 + FVector(0, 0, 10),
			FVector(1.6, 0.11, 0.11)));
		ImpactFlash->SetVisibility(true);
		OutgoingStreak->SetVisibility(true);
	}
	GetWorldTimerManager().SetTimer(RicochetTimer, this, &ThisClass::HideRicochetFeedback, 0.16f, false);
}

void ARLProjectileMirrorWall::HideRicochetFeedback()
{
	if (ImpactFlash) { ImpactFlash->SetVisibility(false); }
	if (OutgoingStreak) { OutgoingStreak->SetVisibility(false); }
}
