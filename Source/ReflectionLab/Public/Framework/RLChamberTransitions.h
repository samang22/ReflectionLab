#pragma once

#include "CoreMinimal.h"

class ARLEnemyCharacter;
class USpringArmComponent;
class UStaticMeshComponent;

// The chamber supplies authored doors and drives updates on its existing tick.
class FRLChamberDoors
{
public:
	void Set(AActor* Door, bool bOpen, bool bAnimate);
	void Update(float DeltaTime);
	void FinishAll();
	bool IsMoving() const { return !DoorMotions.IsEmpty(); }

private:
	void FinishDoorMotion(int32 Index);
	struct FDoorMotion
	{
		TWeakObjectPtr<UStaticMeshComponent> DoorMesh;
		TWeakObjectPtr<UStaticMeshComponent> Panel;
		float Height = 0.0f;
		bool bOpening = false;
		float Elapsed = 0.0f;
	};
	TArray<FDoorMotion, TInlineAllocator<2>> DoorMotions;
};

class FRLChamberCamera
{
public:
	void Apply(USpringArmComponent& Boom, float Length, const AActor* Bounds, float DistanceMultiplier, const AActor* Frame);
	void Update(float DeltaTime, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Enemies);
	void Reset();
	void SetRallyApproach(bool bEnabled) { bRallyApproach = bEnabled; }
	void StartTracking() { ApproachZoom = TargetArmLength; ZoomInDelay = 0.f; bAssaultReinforced = false; }
	void OnAssaultReinforced() { bAssaultReinforced = true; }
	void OnMirrorLock(double Time) { MirrorLockTime = Time; }
	void CancelMirrorLock() { MirrorLockTime = -1; }
	bool IsActive() const { return CameraBoom.IsValid(); }

private:
	TWeakObjectPtr<USpringArmComponent> CameraBoom;
	float DefaultArmLength = 0.0f;
	float TargetArmLength = 0.0f;
	FVector DefaultCameraOffset = FVector::ZeroVector;
	FBox CameraBounds = FBox(ForceInit);
	FBox CombatCameraFrame = FBox(ForceInit);
	bool bRallyApproach = false;
	bool bAssaultReinforced = false;
	float ApproachZoom = 0.f;
	float ZoomInDelay = 0.f;
	double MirrorLockTime = -1;
	FVector MirrorCameraKick = FVector::ZeroVector;
};
