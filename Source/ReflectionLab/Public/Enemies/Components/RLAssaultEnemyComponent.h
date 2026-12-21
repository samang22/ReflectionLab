#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLAssaultEnemyComponent.generated.h"

class URLLinearChamberComponent;
class URLProjectileDefinitionDataAsset;
class URLBossChargeComponent;
class UDecalComponent;
class UPointLightComponent;
class UMaterialInterface;

// Installed for one pool activation in the explosion approaches only.
UCLASS()
class URLAssaultEnemyComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	void Configure(URLLinearChamberComponent* Room, const AActor* Marker, int32 Index,
		URLProjectileDefinitionDataAsset* Shot, UMaterialInterface* Warning);
	bool IsRegularShooter() const { return !Charge && !Bomb; }
	void Stun(float Duration);
	void OnKilled();
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
private:
	void Schedule(float Delay);
	void Act();
	void Impact();
	void Resume();
	TWeakObjectPtr<URLLinearChamberComponent> Chamber;
	UPROPERTY(Transient) TObjectPtr<URLProjectileDefinitionDataAsset> Bomb;
	UPROPERTY(Transient) TObjectPtr<URLBossChargeComponent> Charge;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> Line;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Plates;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Paint;
	FTimerHandle ActionTimer;
	bool bWarning = false;
	bool bRing = false;
	bool bDead = false;
	int32 Shots = 0;
};
