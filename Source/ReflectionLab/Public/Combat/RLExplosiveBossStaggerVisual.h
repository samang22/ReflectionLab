#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLExplosiveBossStaggerVisual.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class REFLECTIONLAB_API ARLExplosiveBossStaggerVisual : public AActor
{
	GENERATED_BODY()

public:
	ARLExplosiveBossStaggerVisual();
	void Initialize(UStaticMesh* StarMesh, UMaterialInterface* EffectMaterial, FVector2D InRadii);
	void PlayShieldShatter(const FVector& ShieldCenter, float ShieldRadius,
		UStaticMesh* ShardMesh, UMaterialInterface* EffectMaterial);
	virtual void Tick(float DeltaTime) override;

private:
	void UpdateOrbit();

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Stars;

	FVector2D OrbitRadii = FVector2D::ZeroVector;
	float OrbitPhase = 0.0f;
};
