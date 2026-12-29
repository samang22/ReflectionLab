#pragma once

#include "CoreMinimal.h"
#include "Data/RLRingAttackDataAsset.h"
#include "GameFramework/Actor.h"
#include "RLExpandingRingAttack.generated.h"

class UInstancedStaticMeshComponent;
class ARLPlayerCharacter;
class UMaterialInstanceDynamic;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRLRingPlayerDodgedSignature, ARLPlayerCharacter*, Player);

// A world-space hazard, deliberately not an RLProjectile: it cannot be parried.
UCLASS()
class REFLECTIONLAB_API ARLExpandingRingAttack : public AActor
{
	GENERATED_BODY()

public:
	ARLExpandingRingAttack();
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "Ring Attack")
	bool StartAttack();
	bool StartAttackAtSpeed(float SpeedMultiplier);
	bool StartRescuePulse();
	void ShowWarning(float Progress, bool bRally = false);
	bool StartRallyPulse(float Distance, bool bPink = false);
	void ActivateFromPool(const FTransform& Transform, AActor* NewOwner, APawn* NewInstigator,
		URLRingAttackDataAsset* Data, bool bStartAutomatically);
	void DeactivateForPool();
	void ReturnToPool();
	bool IsPoolActive() const { return bPoolActive; }
	UFUNCTION(BlueprintCallable, Category = "Ring Attack")
	void BeginFadeOut();

	UPROPERTY(BlueprintAssignable, Category = "Ring Attack")
	FRLRingPlayerDodgedSignature OnPlayerDodged;

	// Rally rings resolve on first contact, even if damage is suppressed.
	TDelegate<void(bool)> OnRallyContact;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring Attack", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<URLRingAttackDataAsset> AttackData;
	// Placed test actors wait for PlayingRound before starting, then fire once.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ring Attack", meta = (ExposeOnSpawn = "true"))
	bool bAutoStart = true;

protected:
	virtual void BeginPlay() override;
	virtual void LifeSpanExpired() override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ring Attack")
	TObjectPtr<UInstancedStaticMeshComponent> RingVisual;

private:
	static bool IntersectsSweptRing(const FVector2D& Start, const FVector2D& End,
		float PreviousRadius, float NextRadius, float Padding);
	bool IsCombatActive() const;
	bool StartConfigured(float SpeedMultiplier, float RallyDistance, bool bPink = false, bool bInResolveOnDodge = false);
	void PrepareVisual();
	void UpdateVisual();
	void CheckPlayerHit(float PreviousRadius);
	bool bPoolManaged = false;
	bool bPoolActive = false;
	FRLRingAttackSettings ActiveSettings;
	float CurrentRadius = 0.0f;
	float ActiveElapsedTime = 0.0f;
	float FadeOutElapsedTime = 0.0f;
	bool bFadingOut = false;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMaterial;
	bool bActive = false;
	bool bPlayerHit = false;
	bool bPlayerDodged = false;
	bool bResolveOnDodge = false;
	FVector PreviousPlayerLocation = FVector::ZeroVector;
	TWeakObjectPtr<ARLPlayerCharacter> TrackedPlayer;
	bool bRadialSurface = false;
	static constexpr int32 SegmentCount = 96;
};
