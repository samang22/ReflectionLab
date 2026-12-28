#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "RLTwinReactorComponent.generated.h"

class ARLCrossReturnBoss;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// Presentation only. The two pool slots can swap roles on the next encounter.
UCLASS(ClassGroup=(ReflectionLab))
class REFLECTIONLAB_API URLTwinReactorComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	URLTwinReactorComponent();
	void BindPair(ARLCrossReturnBoss& Unit, ARLCrossReturnBoss& Partner);
	void Preview(ARLCrossReturnBoss& Unit);
	void Stow();
	bool IsDeployed() const { return IsComponentTickEnabled(); }
	void OnDischarge() { Recoil = 1.f; }
	void OnImpact() { Flash = 1.f; }
	void CollapseWith(const URLTwinReactorComponent& Partner, UStaticMesh* Shard, UMaterialInterface* Material);

protected:
	virtual void TickComponent(float Dt, ELevelTick Tick, FActorComponentTickFunction* Function) override;

private:
	friend class FRLTwinCoreTest;
	friend class ARLCrossReturnBoss;
	UPROPERTY(EditDefaultsOnly, Category="Reactor") TMap<FName, TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(EditDefaultsOnly, Category="Reactor") bool bPreviewRunner = false;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Lights;
	FVector DockCenter, DockAxis;
	float Age = 0.f;
	float Recoil = 0.f;
	float Flash = 0.f;
	float Fold = 0.f;
	float Open = 0.f;
	float Step = 0.f;
	float Stride = 0.f;
	bool BindMeshes(ARLCrossReturnBoss& Unit, bool bRunner);
	void UpdateRig(float Dt);
	void Pose(bool bRunner, float Spawn, float Charge, float Transfer, float Direction, float Yaw);
};

// The pooled characters are released on the killing hit. Only their visual shells linger.
UCLASS(Transient, NotBlueprintable)
class ARLTwinReactorCollapse : public AActor
{
	GENERATED_BODY()
public:
	ARLTwinReactorCollapse();
	void AddPiece(UStaticMeshComponent& Piece, int32 Index, const FVector& Facing);
	void SetDebris(UStaticMesh* Mesh, UMaterialInterface* Material);
	virtual void Tick(float Dt) override;
private:
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> DebrisMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> DebrisMaterial;
	TArray<FTransform> Start, Dock;
	float Elapsed = 0.f;
};
