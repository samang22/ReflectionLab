#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "RLEnemyKitComponent.generated.h"

class ARLEnemyCharacter;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;
class URLBossLaserComponent;
class URLBossChargeComponent;

enum class ERLEnemyKit : uint8
{
	None, Bomber, Ram, Guard, Sniper, Link, Rebound, Duelist, Battery, Gunner, Runner, Escort, Laser
};

// Cosmetic equipment for a single pool lease. Gameplay components own role selection.
UCLASS(ClassGroup=(ReflectionLab))
class REFLECTIONLAB_API URLEnemyKitComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URLEnemyKitComponent();
	bool Equip(ERLEnemyKit NewRole);
	void ResetKit();
	void Shot() { if (Role != ERLEnemyKit::None) { Kick = 1.f; } }
	void SetCharge(URLBossChargeComponent* Motor);
	void SetLink(AActor* Wall) { LinkedWall = Wall; }
	ERLEnemyKit GetRole() const { return Role; }
	TConstArrayView<TObjectPtr<UStaticMeshComponent>> ActiveParts() const { return MakeArrayView(Parts).Left(Count); }

	UPROPERTY(EditDefaultsOnly, Category="Trial Kit")
	TMap<FName, TObjectPtr<UStaticMesh>> Meshes;

private:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void Animate(float Dt);
	void Pose(int32 Index, const FVector& Point, const FRotator& Angle = FRotator::ZeroRotator, FVector Size = FVector::OneVector);
	void AnimateTripod(float Dt, const ARLEnemyCharacter& Unit);
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glass;
	TWeakObjectPtr<URLBossChargeComponent> Charge;
	TWeakObjectPtr<URLBossLaserComponent> Laser;
	TWeakObjectPtr<AActor> LinkedWall;
	ERLEnemyKit Role = ERLEnemyKit::None;
	int32 Count = 0;
	float Time = 0.f;
	float Load = 0.f;
	float Kick = 0.f;
	float Stride = 0.f;
	bool bSpawnSkin = false;
	FVector OldBarrier = FVector::ZeroVector;
	FVector OldCollider = FVector::ZeroVector;
	bool bWasHidden = false;
	EVisibilityBasedAnimTickOption OldTickPolicy{};
};
