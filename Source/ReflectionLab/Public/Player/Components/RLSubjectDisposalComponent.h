#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLSubjectDisposalComponent.generated.h"

class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;

UCLASS()
class URLSubjectDisposalComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URLSubjectDisposalComponent();
	void BeginDisposal(int32 Number, UStaticMeshComponent* Bat, UMaterialInterface* Material, USoundBase* Sound);
	void Redeploy(int32 Number);
	void ClearEncounter(int32 Round, int32 Wave);

private:
	virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Function) override;
	struct FMark
	{
		TWeakObjectPtr<UTextRenderComponent> Text;
		int32 Round;
		int32 Wave;
	};
	TArray<FMark> Marks;
	UTextRenderComponent* MakeText(const FVector& Location, const FString& Label, float Size);
	void AddMark(int32 Number);
	void SetStatus(int32 Number, bool bLost);
	void Scatter();
	void UpdateDebris(float Age);

	UPROPERTY() TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Fragments;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Shell;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> BodyMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> BatMaterials;
	TWeakObjectPtr<UStaticMeshComponent> Weapon;
	TWeakObjectPtr<UTextRenderComponent> Status;
	TArray<FTransform> Seeds;
	TArray<FTransform> Poses;
	FVector Origin;
	double Started = 0.;
	double StatusUntil = 0.;
	bool bLost = false;
	bool bPausedBefore = false;
	bool bScattered = false;
};
