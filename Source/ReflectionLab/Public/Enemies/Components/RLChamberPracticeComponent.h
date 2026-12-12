#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLChamberPracticeComponent.generated.h"

class ARLEnemyCharacter;
class ARLProjectile;
class UTextRenderComponent;
class URLProjectileDefinitionDataAsset;

// Runtime rules for chamber approach encounters. The same pooled enemies keep
// their regular combat behavior outside these encounters.
UCLASS()
class REFLECTIONLAB_API URLChamberPracticeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLChamberPracticeComponent();
	static bool StartRally(ARLEnemyCharacter& Enemy, URLProjectileDefinitionDataAsset* Definition);
	static bool StartCrossReturn(ARLEnemyCharacter& Receiver, ARLEnemyCharacter& Source);

	bool HandleProjectile(ARLProjectile& Projectile);
	bool IsBarrierLocked() const { return bBarrierLocked; }
	bool GetProjectileTint(FLinearColor& OutTint) const;
	FText GetProjectileIcon() const;
	static UTextRenderComponent* CreateMarker(AActor& Actor, float Height, float WorldSize);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class ERole : uint8 { Rally, CrossSource, CrossReceiver };
	enum class ERallyPhase : uint8 { Ready, Charging, Incoming, HeldReturn, Outgoing };

	static URLChamberPracticeComponent* Attach(ARLEnemyCharacter& Enemy, ERole Role);
	void OpenBarrier(const FVector& Incoming);
	void UpdateMarker(const FText& Icon, const FLinearColor& Color);
	void UpdateRally(ARLEnemyCharacter& Enemy, APawn& Player, double Now);
	void PrepareRallyShot(ARLEnemyCharacter& Enemy, APawn& Player, double Now);
	ARLProjectile* GetLiveShot() const;

	UPROPERTY(Transient)
	TObjectPtr<URLProjectileDefinitionDataAsset> RallyDefinition;
	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> Marker;
	TWeakObjectPtr<ARLEnemyCharacter> CrossSource;
	TWeakObjectPtr<ARLProjectile> RallyShot;
	uint64 CrossSourceSerial = 0;
	uint64 RallyShotSerial = 0;
	double NextActionTime = 0.0;
	ERole Role = ERole::Rally;
	ERallyPhase RallyPhase = ERallyPhase::Ready;
	bool bBarrierLocked = false;
};
