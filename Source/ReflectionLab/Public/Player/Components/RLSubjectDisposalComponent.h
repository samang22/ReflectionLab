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
	static constexpr float LossDuration = 3.f;
	float GetLossAge() const;
	int32 GetLostNumber() const { return LostNumber; }
	void SetImpactDirection(FVector Direction) { Impact = Direction.GetSafeNormal2D(); }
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
	void Snapshot(USkeletalMeshComponent* Mesh, UStaticMeshComponent* Bat);
	void AnimateBreakup(float Age);
	void FinishBreakup();

	UPROPERTY() TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Fragments;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Shell;
	UPROPERTY(Transient) TObjectPtr<class UPoseableMeshComponent> Body;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LooseBat;
	UPROPERTY(Transient) TObjectPtr<class UPostProcessComponent> Blackout;
	struct FJoint
	{
		int32 Index;
		FTransform Start;
		FTransform Parent;
		FVector Travel;
		FVector ParentTravel;
	};
	TArray<FJoint> Joints;
	FTransform BatStart;
	FVector Impact = FVector::ZeroVector;
	FVector Recoil;
	FVector BatTravel;
	float FloorZ = 0.f;
	TWeakObjectPtr<UStaticMeshComponent> Weapon;
	TWeakObjectPtr<UTextRenderComponent> Status;
	TArray<FTransform> Seeds;
	TArray<FTransform> Poses;
	FVector Origin;
	int32 LostNumber = 0;
	double Started = 0.;
	double StatusUntil = 0.;
	bool bLost = false;
	bool bPausedBefore = false;
	bool bScattered = false;
};
