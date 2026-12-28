#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLMirrorEnemyComponent.generated.h"

class ARLProjectileMirrorWall;
class URLLinearChamberComponent;
class URLBossChargeComponent;
class UDecalComponent;
class URLProjectileDefinitionDataAsset;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// Per-activation state for R02 marksmen and linked mirror operators.
UCLASS()
class URLMirrorEnemyComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	void OnKilled();
	bool IsBankSniper() const { return bSniper; }
	static bool WantsRole(const AActor& Marker);
	static bool IsControlSpawn(const AActor& Marker);
	void Configure(const AActor& Marker, URLProjectileDefinitionDataAsset* Shot, int32 Index, URLLinearChamberComponent* Chamber);
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	friend class FRLTutorialRewardTest;
	friend class FRLMirrorControlTest;
	void Advance();
	void ConfigureGuard(const AActor& Marker, URLLinearChamberComponent* Chamber);
	void UpdateGuard();
	TWeakObjectPtr<URLLinearChamberComponent> GuardRoom;
	UPROPERTY(Transient) TObjectPtr<URLBossChargeComponent> Charge;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> ChargeLine;
	double NextChargeTime = 0.;
	void Schedule(float Seconds);
	bool Aim(const FVector& Target);
	void ShowLine(int32 Index, FVector From, FVector To);
	void ReleaseWall();
	void PulseWarning();
	FTimerHandle Timer;
	FTimerHandle PulseTimer;
	bool ScatterOnImpact(ARLProjectileMirrorWall& Wall, const FHitResult& Hit);
	void LaunchFan(TWeakObjectPtr<ARLProjectileMirrorWall> Wall, const FVector& Start, const FVector& Direction, APawn* Player);
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;
	bool bBright = false;
	TWeakObjectPtr<ARLProjectileMirrorWall> LinkedWall;
	TArray<TWeakObjectPtr<ARLProjectileMirrorWall>> Mirrors;
	UPROPERTY(Transient) TObjectPtr<URLProjectileDefinitionDataAsset> Definition;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Lines;
	FVector Origin = FVector::ZeroVector;
	FVector Bounce = FVector::ZeroVector;
	FVector Post = FVector::ZeroVector;
	FVector AlternatePost = FVector::ZeroVector;
	int32 ShotsAtPost = 0;
	bool bAlternatePost = false;
	bool bSniper = false;
	bool bAiming = false;
};
