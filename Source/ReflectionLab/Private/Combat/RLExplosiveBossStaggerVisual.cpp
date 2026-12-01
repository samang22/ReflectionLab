#include "Combat/RLExplosiveBossStaggerVisual.h"

#include "Combat/RLExplosionVisual.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr int32 StarCount = 3;
	constexpr float OrbitSeconds = 1.05f;
	constexpr float RadiusX = 68.0f;
	constexpr float RadiusY = 88.0f;
}

ARLExplosiveBossStaggerVisual::ARLExplosiveBossStaggerVisual()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("OrbitRoot")));

	for (int32 Index = 0; Index < StarCount; ++Index)
	{
		auto* Star = CreateDefaultSubobject<UStaticMeshComponent>(
			FName(*FString::Printf(TEXT("StaggerStar_%d"), Index + 1)));
		Star->SetupAttachment(GetRootComponent());
		Star->SetRelativeScale3D(FVector(1.25f));
		Star->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Star->SetCanEverAffectNavigation(false);
		Star->SetCastShadow(false);
		Star->SetReceivesDecals(false);
		Star->bDisallowNanite = true;
		Stars.Add(Star);
	}
}

void ARLExplosiveBossStaggerVisual::Initialize(UStaticMesh* StarMesh, UMaterialInterface* EffectMaterial)
{
	if (!StarMesh || !EffectMaterial) { return; }
	auto* Gold = UMaterialInstanceDynamic::Create(EffectMaterial, this);
	if (Gold)
	{
		Gold->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(1.0f, 0.58f, 0.04f));
		Gold->SetScalarParameterValue(TEXT("EmissiveIntensity"), 1.8f);
		Gold->SetScalarParameterValue(TEXT("FadeOpacity"), 1.0f);
	}
	for (UStaticMeshComponent* Star : Stars)
	{
		Star->SetStaticMesh(StarMesh);
		Star->SetMaterial(0, Gold ? Gold : EffectMaterial);
	}
	UpdateOrbit();
}

void ARLExplosiveBossStaggerVisual::PlayShieldShatter(const FVector& ShieldCenter, float ShieldRadius,
	UStaticMesh* ShardMesh, UMaterialInterface* EffectMaterial)
{
	if (!ShardMesh || !EffectMaterial) { return; }
	auto* Cyan = UMaterialInstanceDynamic::Create(EffectMaterial, this);
	if (!Cyan) { return; }
	Cyan->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(0.04f, 0.84f, 1.0f));
	Cyan->SetScalarParameterValue(TEXT("EmissiveIntensity"), 5.0f);
	Cyan->SetScalarParameterValue(TEXT("FadeOpacity"), 0.9f);

	if (auto* Shards = GetWorld()->SpawnActor<ARLExplosionVisual>(ShieldCenter, FRotator::ZeroRotator))
	{
		Shards->ConfigureShieldShatter(ShieldRadius);
		Shards->Initialize(ShardMesh, Cyan, FVector(0.36f, 0.095f, 0.065f), 165.0f, FLinearColor::White, false);
	}
}

void ARLExplosiveBossStaggerVisual::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	OrbitPhase = FMath::Fmod(OrbitPhase + DeltaTime * UE_TWO_PI / OrbitSeconds, UE_TWO_PI);
	UpdateOrbit();
}

void ARLExplosiveBossStaggerVisual::UpdateOrbit()
{
	for (int32 Index = 0; Index < Stars.Num(); ++Index)
	{
		const float Angle = OrbitPhase + Index * UE_TWO_PI / StarCount;
		float Sine, Cosine;
		FMath::SinCos(&Sine, &Cosine, Angle);
		auto* Star = Stars[Index].Get();
		Star->SetRelativeLocation(FVector(RadiusX * Cosine, RadiusY * Sine, 5.0f * Sine));
		Star->SetRelativeRotation(FRotator(0.0f, FMath::RadiansToDegrees(Angle), 0.0f));
	}
}
