#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLExplosiveBossPresentationComponent.generated.h"

class ARLExplosiveBossStaggerVisual;
class UMaterialInterface;
class USoundBase;
class UStaticMesh;

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent, DisplayName = "Explosive Boss Presentation"))
class REFLECTIONLAB_API URLExplosiveBossPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void StartStagger();
	void StopStagger();
	UMaterialInterface* GetPartWarningMaterial() const { return PartWarningMaterial; }
	float GetShieldFadeInSeconds() const { return ShieldFadeInSeconds; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:

	UPROPERTY(EditAnywhere, Category = "Shield Rupture")
	TObjectPtr<USoundBase> ShieldRuptureSound;

	UPROPERTY(EditAnywhere, Category = "Shield Rupture", meta = (ClampMin = "0.0"))
	float ShieldRuptureVolume = 1.35f;

	UPROPERTY(EditAnywhere, Category = "Shield Rupture")
	TObjectPtr<UStaticMesh> ShieldShardMesh;

	UPROPERTY(EditAnywhere, Category = "Shield", meta = (ClampMin = "0.0"))
	float ShieldFadeInSeconds = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Stagger")
	TObjectPtr<UStaticMesh> StaggerStarMesh;

	UPROPERTY(EditAnywhere, Category = "Stagger")
	TObjectPtr<UMaterialInterface> StaggerEffectMaterial;

	UPROPERTY(EditAnywhere, Category = "Parts")
	TObjectPtr<UMaterialInterface> PartWarningMaterial;

	UPROPERTY(Transient)
	TObjectPtr<ARLExplosiveBossStaggerVisual> StaggerVisual;
};
