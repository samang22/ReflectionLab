#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLExplosiveLaserLanes.generated.h"

class ARLExplosiveBossPart;
class UBoxComponent;
class USoundBase;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// Placed once in the explosion room. Local +X is across the lanes, -Y points away from the boss.
UCLASS()
class REFLECTIONLAB_API ARLExplosiveLaserLanes : public AActor
{
	GENERATED_BODY()
public:
	ARLExplosiveLaserLanes();
	void Convert(int32 Index, ARLExplosiveBossPart& Part, float Time);
	void RemoveEmitter(int32 Index);
	void Interrupt();
	void ResetEncounter();
	bool Update(float Time, APawn* Player, bool bSpecialDue, bool bSpecialActive);
	bool ShowHazard(int32 Slot, FVector Center, FVector Direction, float Length, float Width,
		float Progress, float Flash, float Opacity = 1.f);
	void HideHazards();
	void PlayHazardSound(bool bFire);
	void ResolveHazardHit(APawn* Player);
	FVector GetArenaHalfSize() const;

private:
	UPROPERTY(VisibleAnywhere, Category="Lanes")
	TObjectPtr<UBoxComponent> LaneA;
	UPROPERTY(VisibleAnywhere, Category="Lanes")
	TObjectPtr<UBoxComponent> LaneB;
	UPROPERTY(VisibleAnywhere, Category="Lanes")
	TObjectPtr<UBoxComponent> LaneC;
	UPROPERTY(VisibleAnywhere, Category="Lanes")
	TObjectPtr<UBoxComponent> LaneD;
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<UStaticMesh> PlaneMesh;
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<UStaticMesh> ModuleMesh;
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<UStaticMesh> EmitterMesh;
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<UMaterialInterface> BeamMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<UMaterialInterface> TelegraphMaterial;
	struct FHazard
	{
		UStaticMeshComponent* Surface = nullptr;
		UMaterialInstanceDynamic* Material = nullptr;
	};
	FHazard Hazards[5];
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<USoundBase> DeploySound;
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<USoundBase> ChargeSound;
	UPROPERTY(EditDefaultsOnly, Category="Laser|Presentation")
	TObjectPtr<USoundBase> FireSound;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float Damage = 1.0f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float ChargeDuration = 1.2f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float FlashDuration = 0.1f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float Afterglow = 0.5f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float StepDelay = 0.6f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float RecoveryDelay = 2.0f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float DeployDuration = 0.55f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing", meta=(ClampMin="0.01"))
	float RingGrace = 0.65f;
	UPROPERTY(EditAnywhere, Category="Laser|Timing")
	FVector4 Periods = FVector4(5, 4.5, 4, 3.5);

	struct FEmitter
	{
		FVector Pivot = FVector::ZeroVector;
		UBoxComponent* Bounds = nullptr;
		UStaticMeshComponent* Surface = nullptr;
		UStaticMeshComponent* Core = nullptr;
		UStaticMeshComponent* Wings[2] = {};
		UMaterialInstanceDynamic* Light = nullptr;
		UMaterialInstanceDynamic* Beam = nullptr;
		float DeployStart = 0;
		float ChargeStart = -1;
		bool bFired = false;
	};
	FEmitter Emitters[4];
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Visuals;
	TWeakObjectPtr<UAudioComponent> ChargeAudio;
	int32 Count = 0;
	float NextVolley = 0;
	float LastFire = -100;
	bool bAlternate = false;
	bool bCharging = false;
	UStaticMeshComponent* CreateVisual(UStaticMesh* Mesh, const FVector& Position, const FRotator& Rotation);
	void BeginVolley(float Time);
	void PoseEmitter(FEmitter& E, float Open, float Charge, float Kick);
};
