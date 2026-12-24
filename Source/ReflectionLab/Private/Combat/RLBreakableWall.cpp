#include "Combat/RLBreakableWall.h"

#include "Combat/RLExplosionVisual.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Combat/RLImpactMarks.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ARLBreakableWall::ARLBreakableWall()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WallMaterial(
		TEXT("/Game/ReflectionLab/Art/Materials/World/M_LabWallPanels.M_LabWallPanels"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CrackMaterial(
		TEXT("/Game/ReflectionLab/Art/Materials/World/M_LabFrame.M_LabFrame"));

	WallMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WallMesh"));
	WallMesh->SetupAttachment(GetRootComponent());
	WallMesh->SetStaticMesh(Cube.Object);
	if (WallMaterial.Object) { WallMesh->SetMaterial(0, WallMaterial.Object); }
	WallMesh->SetRelativeLocation(FVector(0, 0, 100));
	WallMesh->SetRelativeScale3D(FVector(0.28, 3.0, 2.0));
	WallMesh->SetCollisionProfileName(TEXT("BlockAll"));

	DamageCracks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DamageCracks"));
	DamageCracks->SetupAttachment(WallMesh);
	DamageCracks->SetStaticMesh(Cube.Object);
	if (CrackMaterial.Object) { DamageCracks->SetMaterial(0, CrackMaterial.Object); }
	DamageCracks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DamageCracks->SetCanEverAffectNavigation(false);
	DamageCracks->SetCastShadow(false);
	DamageCracks->SetVisibility(false);
}

void ARLBreakableWall::BeginPlay()
{
	Super::BeginPlay();
	// Child actors can be instantiated from an archetype before component instance data is initialized.
	DamageCracks->ClearInstances();
	const auto AddCrack = [this](const FVector& Start, const FVector& End)
	{
		const FVector Segment = End - Start;
		const FQuat Rotation = FQuat::FindBetweenNormals(FVector::ForwardVector, Segment.GetSafeNormal());
		DamageCracks->AddInstance(FTransform(Rotation, (Start + End) * 0.5,
			FVector(Segment.Size() / 100, 0.014, 0.014)));
	};
	for (const double Face : {-52.0, 52.0})
	{
		AddCrack(FVector(Face, -16, 49), FVector(Face, -6, 16));
		AddCrack(FVector(Face, -6, 16), FVector(Face, 11, 6));
		AddCrack(FVector(Face, 11, 6), FVector(Face, 4, -25));
		AddCrack(FVector(Face, 4, -25), FVector(Face, 17, -44));
		AddCrack(FVector(Face, 11, 6), FVector(Face, 31, 18));
	}
	AddCrack(FVector(-51, -16, 51), FVector(7, -20, 51));
	AddCrack(FVector(7, -20, 51), FVector(51, -16, 51));
}

void ARLBreakableWall::HitByNormalProjectile(const FVector& ImpactLocation)
{
	if (bRequiresExplosion)
	{
		if (RemainingHealth > 0) { PlayDebris(WallMesh->Bounds.GetBox().GetClosestPointTo(ImpactLocation), false); }
		return;
	}
	ApplyHit(1, ImpactLocation);
}

void ARLBreakableWall::HitByExplosion(const FVector& ExplosionLocation)
{
	ApplyHit(BlastDamage, ExplosionLocation);
}

UPrimitiveComponent* ARLBreakableWall::GetCollisionComponent() const
{
	return WallMesh;
}

void ARLBreakableWall::RestoreHealth()
{
	RemainingHealth = GetMaxHealth();
	DamageCracks->SetVisibility(false);
	WallMesh->SetVisibility(true);
	GetCollisionComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
}

void ARLBreakableWall::ApplyHit(int32 Damage, const FVector& HitLocation)
{
	if (RemainingHealth <= 0) { return; }

	RemainingHealth = FMath::Max(0, RemainingHealth - Damage);
	const bool bBroken = RemainingHealth == 0;
	const FVector DebrisLocation = bBroken
		? WallMesh->Bounds.Origin : WallMesh->Bounds.GetBox().GetClosestPointTo(HitLocation);
	DamageCracks->SetVisibility(!bBroken && RemainingHealth <= GetMaxHealth() / 2);
	if (bBroken)
	{
		GetCollisionComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		URLImpactMarks::TransferSurfaceMarks(*WallMesh, nullptr);
		WallMesh->SetVisibility(false);
		OnBroken.Broadcast();
	}
	PlayDebris(DebrisLocation, bBroken);
}

void ARLBreakableWall::PlayDebris(const FVector& Location, bool bBroken)
{
	UStaticMesh* ShardMesh = DamageCracks->GetStaticMesh();
	UMaterialInterface* Material = WallMesh->GetMaterial(0);
	if (!ShardMesh || !Material) { return; }

	auto* Debris = GetWorld()->SpawnActor<ARLExplosionVisual>(Location, FRotator::ZeroRotator);
	if (!Debris) { return; }
	if (!bBroken) { Debris->ConfigureProjectileDissolve(); }
	Debris->Initialize(ShardMesh, Material, bBroken ? FVector(0.3, 0.18, 0.12) : FVector(0.12, 0.06, 0.06),
		bBroken ? 155.0f : 42.0f, FLinearColor::White, false);
}
