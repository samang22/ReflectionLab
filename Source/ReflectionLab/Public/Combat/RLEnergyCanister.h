#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLEnergyCanister.generated.h"

class ARLExplosionVisual;
class UCapsuleComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

// The chamber arms each floor-mounted cell once per encounter. It never blocks movement.
UCLASS()
class REFLECTIONLAB_API ARLEnergyCanister : public AActor
{
	GENERATED_BODY()

public:
	ARLEnergyCanister();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	void SetEncounterActive(bool bActive);
	void EnterEmergency();
	bool IsArmed() const { return bArmed; }
	bool Prime();
	bool ReceiveBeam();
	bool IsSupply() const { return ActorHasTag(TEXT("RL.Supply")); }
	bool CanReflectIntoSupply() const;

private:
	void Discharge();
	void SupplyPulse();
	bool bEmergency = false;
	FVector TransferFrom = FVector::ZeroVector;
	double TransferAt = -10.;
	FTimerHandle TransferTimer;
	void TransferPulse();
	UPROPERTY(Transient)
	TObjectPtr<class UInstancedStaticMeshComponent> Links;
	void ExposeSupply();
	FTimerHandle SupplyTimer;
	double ExposedUntil = 0.;
	void SetChargeColor(bool bPrimed);

	UPROPERTY(VisibleAnywhere, Category="Canister")
	TObjectPtr<UCapsuleComponent> Sensor;
	UPROPERTY(VisibleAnywhere, Category="Canister")
	TObjectPtr<UStaticMeshComponent> Housing;
	UPROPERTY(VisibleAnywhere, Category="Canister")
	TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY(EditAnywhere, Category="Canister|Presentation")
	TObjectPtr<UStaticMesh> HousingMesh;
	UPROPERTY(EditAnywhere, Category="Canister|Presentation")
	TObjectPtr<UMaterialInterface> EnergyMaterial;
	UPROPERTY(EditAnywhere, Category="Canister|Presentation")
	TObjectPtr<USoundBase> DischargeSound;

	UPROPERTY(EditAnywhere, Category="Canister", meta=(ClampMin="1", Units="cm"))
	float ChainRadius = 720.f;
	UPROPERTY(EditAnywhere, Category="Canister", meta=(ClampMin="1", Units="cm"))
	float ShieldRadius = 650.f;
	UPROPERTY(EditAnywhere, Category="Canister", meta=(ClampMin="0.01", Units="s"))
	float FuseSeconds = .16f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ChargeMaterial;
	TWeakObjectPtr<ARLExplosionVisual> Burst;
	FTimerHandle Fuse;
	bool bArmed = false;
};
