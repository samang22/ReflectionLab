#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLMirrorBossPresentationComponent.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

struct FRLMirrorHoverPose
{
	float ReformRemainingFraction;
	float CounterDelay;
	bool bStaggered;
	bool bOccupied;
	bool bPreparingCharge;
	bool bCharging;
};

// Cosmetic state only. Mesh attachment, collision and BP overrides stay on the character.
UCLASS()
class REFLECTIONLAB_API URLMirrorBossPresentationComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	void InitializeMaterials(UStaticMeshComponent& Iris, UStaticMeshComponent& Lift);
	void ResetMotion();
	void Update(float DeltaTime, const FRLMirrorHoverPose& Pose, UStaticMeshComponent& Hull,
		UStaticMeshComponent& Rams, UStaticMeshComponent& Rotor, UStaticMeshComponent& Iris);

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> IrisMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LiftMaterial;
	float HoverTime = 0.f;
	float RotorAngle = 0.f;
	float Landing = 0.f;
	float Windup = 0.f;
};
