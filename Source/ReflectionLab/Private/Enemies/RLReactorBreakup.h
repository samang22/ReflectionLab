#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLReactorBreakup.generated.h"

// Lives independently of the pooled reactor. No colliders, damage, or references to its next activation.
UCLASS(Transient, NotBlueprintable)
class ARLReactorBreakup : public AActor
{
	GENERATED_BODY()
public:
	ARLReactorBreakup();
	virtual void Tick(float Dt) override;

private:
	friend class URLExplosiveBossPresentationComponent;
	void CopyPart(UStaticMeshComponent* Source, float ReleaseAt, float Angle);
	void Burst(const FVector& Center, float Radius, float Gain);

	struct FPiece
	{
		FTransform Pose;
		float ReleaseAt;
		float Angle;
	};
	TArray<FPiece> Motion;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TObjectPtr<class URLProjectileDefinitionDataAsset> Blast;
	float Age = 0.f;
};
