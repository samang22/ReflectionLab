#include "Enemies/RLExplosiveBossPart.h"
#include "Enemies/RLEnemyCharacter.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"

ARLExplosiveBossPart::ARLExplosiveBossPart()
{
	SetRequiresExplosion(true);
	auto* Mesh = GetWallMesh();
	Mesh->SetStaticMesh(nullptr);
	Mesh->SetMaterial(0, nullptr);
	Mesh->SetRelativeScale3D(FVector::OneVector);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	PartCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("PartCollision"));
	PartCollision->SetupAttachment(GetRootComponent());
	PartCollision->SetCollisionProfileName(TEXT("BlockAll"));
	PartCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PartCollision->ShapeColor = FColor::Yellow;
	PartCollision->SetLineThickness(2.0f);
}

void ARLExplosiveBossPart::BeginPlay()
{
	Super::BeginPlay();
	SetActorHiddenInGame(!bEncounterActive);
}

UPrimitiveComponent* ARLExplosiveBossPart::GetCollisionComponent() const
{
	return PartCollision;
}

void ARLExplosiveBossPart::HitByExplosion(const FVector& ExplosionLocation)
{
	const auto* Boss = Cast<ARLEnemyCharacter>(GetOwner());
	if (bEncounterActive && Boss && Boss->IsShieldEmitterActive())
	{
		Super::HitByExplosion(ExplosionLocation);
	}
}

void ARLExplosiveBossPart::SetEncounterActive(bool bActive)
{
	bEncounterActive = bActive;
	SetActorHiddenInGame(!bActive);
	if (bActive)
	{
		RestoreHealth();
	}
	else
	{
		PartCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}
