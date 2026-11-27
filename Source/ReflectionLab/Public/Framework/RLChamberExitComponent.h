#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLChamberExitComponent.generated.h"

DECLARE_MULTICAST_DELEGATE(FRLChamberExitReached);

// Owns exit presentation and one-way crossing detection; the mode owns progression.
UCLASS(ClassGroup=(ReflectionLab), meta=(BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLChamberExitComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URLChamberExitComponent();
	void OpenExit(const FVector& Center, const FVector2D& Offset, float Width,
		const FVector& DirectionOverride = FVector::ZeroVector, bool bBuildMarker = true);
	void CloseExit();
	bool IsExitOpen() const { return bOpen; }
	FVector GetExitLocation() const { return ExitLocation; }
	FRLChamberExitReached OnExitReached;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function) override;
protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void BuildVisual();
	UPROPERTY(Transient) TObjectPtr<AActor> Visual;
	FVector ExitLocation = FVector::ZeroVector;
	FVector ExitDirection = FVector::ForwardVector;
	FVector PreviousPlayerLocation = FVector::ZeroVector;
	TWeakObjectPtr<APawn> TrackedPawn;
	float HalfWidth = 220;
	bool bOpen = false;
};
