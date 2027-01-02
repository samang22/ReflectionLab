#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLExplosiveBossPresentationComponent.generated.h"

class ARLExplosiveBossStaggerVisual;
class UMaterialInterface;
class USoundBase;
class UStaticMesh;
class ARLExplosiveBossPart;
class UParticleSystem;
class UParticleSystemComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent, DisplayName = "Explosive Boss Presentation"))
class REFLECTIONLAB_API URLExplosiveBossPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void BeginMachinery(const TArray<TObjectPtr<ARLExplosiveBossPart>>& Parts);
	void UpdateMachinery(float Time, const APawn& Player, const ARLExplosiveBossPart* Warning, float RingCharge);
	void EndMachinery();
	AActor* BreakReactor(class URLProjectileDefinitionDataAsset* Blast);
	void KickCore() { CoreKick = 1.f; }
	void KickMount(const ARLExplosiveBossPart* Part);
	void StartStagger(USceneComponent* HoverAnchor = nullptr);
	void StopStagger();
	UMaterialInterface* GetPartWarningMaterial() const { return PartWarningMaterial; }
	float GetShieldFadeInSeconds() const { return ShieldFadeInSeconds; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category="Machinery")
	TObjectPtr<UStaticMesh> RotorMesh;
	UPROPERTY(EditDefaultsOnly, Category="Machinery")
	TObjectPtr<UStaticMesh> IrisMesh;
	UPROPERTY(EditDefaultsOnly, Category="Machinery")
	TObjectPtr<UStaticMesh> PupilMesh;
	UPROPERTY(EditDefaultsOnly, Category="Machinery")
	TObjectPtr<UStaticMesh> JawMesh;
	UPROPERTY(EditDefaultsOnly, Category="Machinery")
	TObjectPtr<UStaticMesh> ArcMesh;
	UPROPERTY(EditDefaultsOnly, Category="Machinery")
	TObjectPtr<UParticleSystem> CoolingSteam;

	struct FMount
	{
		TWeakObjectPtr<ARLExplosiveBossPart> Part;
		FVector Rest;
		UStaticMeshComponent* Jaws[2] = {};
		UStaticMeshComponent* Sparks = nullptr;
		int32 Health = 0;
		float Kick = 0;
		float Open = 0;
		float BrokenAt = -1;
	};
	TArray<FMount> Mounts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Visuals;
	TWeakObjectPtr<UStaticMeshComponent> Housing;
	FTransform RestPose;
	UStaticMeshComponent* Rotor = nullptr;
	UStaticMeshComponent* Iris = nullptr;
	UStaticMeshComponent* Pupil = nullptr;
	UStaticMeshComponent* Lamps[2] = {};
	TWeakObjectPtr<UParticleSystemComponent> Vents[2];
	float LastTime = 0;
	float CoreKick = 0;
	float Droop = 0;
	float Spin = 0;
	FVector Gaze = FVector::ZeroVector;
	UStaticMeshComponent* AddVisual(UStaticMesh* Mesh, USceneComponent* Parent);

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
