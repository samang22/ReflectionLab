#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLRallyFocusComponent.generated.h"

class ARLEnemyCharacter;
class UStaticMeshComponent;

// Lives on the player so the recovery grace period can outlast the mini-boss.
UCLASS(Transient)
class URLRallyFocusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLRallyFocusComponent();
	void StartImpact();
	void Start(ARLEnemyCharacter& Rival, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Escorts,
		class URLProjectileDefinitionDataAsset* ShotDefinition = nullptr);
	void Transfer(ARLEnemyCharacter& Rival, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Survivors,
		URLProjectileDefinitionDataAsset* ShotDefinition);
	bool BeginVolley();
	void ReleaseAfter(float Seconds, bool bSuccess = false);

protected:
	virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FStunnedEnemy
	{
		TWeakObjectPtr<ARLEnemyCharacter> Enemy;
		uint64 Serial;
		TWeakObjectPtr<UStaticMeshComponent> Halo;
		TWeakObjectPtr<UStaticMeshComponent> Sight;
		FVector Push = FVector::ZeroVector;
		ARLEnemyCharacter* Resolve() const;
	};
	TArray<FStunnedEnemy> Stunned;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Arcs;
	TWeakObjectPtr<class URLProjectileDefinitionDataAsset> Definition;
	FVector VolleyTarget = FVector::ZeroVector;
	float PushProgress = 0.f;
	bool bVolley = false;
	void UpdateEscorts(float Age, double Now);
	void Stun(TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Escorts);
	void Discharge();
	void FireVolley();
	void ClearArcs();
	UStaticMeshComponent* MakeBeam(const FVector& From, const FVector& To, float Width, FLinearColor Tint);
	double Started = 0.;
	double ReleaseAt = 0.;
	float CameraOffset = 0.f;
	void SetKick(float Amount);
	UStaticMeshComponent* MakeRing(const FVector& Center, float Radius, float Width);

	UPROPERTY()
	TObjectPtr<class UStaticMesh> Surface;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Overlay;
	TWeakObjectPtr<class UCameraComponent> Camera;
	TWeakObjectPtr<class USpotLightComponent> PlayerLight;
	TWeakObjectPtr<class USpotLightComponent> RivalLight;
	TWeakObjectPtr<ARLEnemyCharacter> Opponent;
	uint64 OpponentSerial = 0;
	FVector Origin = FVector::ZeroVector;
	double FadeStart = -1.;
	bool bWon = false;
	void UpdateLighting(float Age, double Now);
	void ClearLighting();
};
