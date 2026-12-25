#include "Combat/RLBreakableWall.h"

#include "Combat/RLExplosionVisual.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Combat/RLImpactMarks.h"
#include "Framework/RLCampaignVera.h"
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

namespace
{
	// Lay out fractures on the stretched cube, but keep their stroke widths in cm.
	void BuildWallCracks(UInstancedStaticMeshComponent& Cracks, const UStaticMeshComponent& Wall)
	{
		const FVector Scale = Wall.GetComponentScale();
		Cracks.SetRelativeScale3D(FTransform::GetSafeScaleReciprocal(Scale));
		const FVector Half = Scale.GetAbs() * 50.;
		TArray<FTransform> Lines;
		auto Stroke = [&Lines](double Width, std::initializer_list<FVector> Points)
		{
			FVector From = *Points.begin();
			for (auto It = Points.begin() + 1; It != Points.end(); ++It)
			{
				const FVector Delta = *It - From;
				Lines.Emplace(FQuat::FindBetweenNormals(FVector::ForwardVector, Delta.GetSafeNormal()),
					(From + *It) * .5, FVector(Delta.Size() + Width * .55, Width, Width) / 100.);
				From = *It;
				Width *= .91;
			}
		};
		const auto Top = [Half](double X, double Y) { return FVector(X * Half.X, Y * Half.Y, Half.Z - .6); };
		Stroke(8, {Top(-1,-.77), Top(.22,-.65), Top(-.46,-.57), Top(.48,-.38), Top(1,-.4)});
		Stroke(5, {Top(-.46,-.57), Top(-.22,-.46), Top(-1,-.32)});
		Stroke(9, {Top(1,-.24), Top(-.16,-.11), Top(.34,-.04), Top(-.36,.12), Top(-1,.09)});
		Stroke(5, {Top(-.16,-.11), Top(-.7,-.16), Top(-1,-.13)});
		Stroke(6, {Top(-.36,.12), Top(.18,.21), Top(.06,.27), Top(1,.33)});
		Stroke(8, {Top(-1,.44), Top(.44,.57), Top(-.22,.63), Top(.54,.76), Top(1,.74)});
		Stroke(5, {Top(-.22,.63), Top(-.8,.79), Top(-.66,.89)});
		for (double Side : {-1., 1.})
		{
			const auto Face = [Half, Side](double Y, double Z) { return FVector(Side * (Half.X - .6), Y * Half.Y, Z * Half.Z); };
			const double Y0 = Side < 0 ? .09 : .33;
			Stroke(8, {Face(Y0,1), Face(Y0-.12,.56), Face(Y0-.06,.43), Face(Y0-.2,-.23), Face(Y0-.16,-.75)});
			Stroke(5, {Face(Y0-.12,.56), Face(Y0-.27,.42), Face(Y0-.32,.21)});
			const double Y1 = Side < 0 ? -.77 : -.4;
			Stroke(6, {Face(Y1,1), Face(Y1+.14,.47), Face(Y1+.1,.17)});
		}
		Stroke(6, {Top(.48,-.38), Top(.09,-.29), Top(.46,-.21), Top(-.16,-.11)});
		Stroke(6, {Top(.06,.27), Top(-.38,.4), Top(.44,.57)});
		Stroke(5, {Top(.54,.76), Top(.08,.85), Top(.19,1)});
		Cracks.ClearInstances();
		Cracks.AddInstances(Lines, false, false, false);
		Cracks.SetVisibility(true);
	}
}

void ARLBreakableWall::BeginPlay()
{
	Super::BeginPlay();
	if (GetCollisionComponent() == WallMesh)
	{
		BuildWallCracks(*DamageCracks, *WallMesh);
		return;
	}
	// Boss parts have their own collision and retain the original half-health overlay.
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

void ARLBreakableWall::RecordBombResult()
{
	if (RemainingHealth == 0)
	{
		if (!MissedBombs) { URLCampaignVera::Cue(this, TEXT("R01WallClean")); }
	}
	else if (++MissedBombs == 2) { URLCampaignVera::Cue(this, TEXT("R01Wall")); }
}

UPrimitiveComponent* ARLBreakableWall::GetCollisionComponent() const
{
	return WallMesh;
}

void ARLBreakableWall::RestoreHealth()
{
	RemainingHealth = GetMaxHealth();
	MissedBombs = 0;
	DamageCracks->SetVisibility(GetCollisionComponent() == WallMesh);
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
	DamageCracks->SetVisibility(!bBroken && (GetCollisionComponent() == WallMesh || RemainingHealth <= GetMaxHealth() / 2));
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
