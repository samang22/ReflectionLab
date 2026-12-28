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
	inline static const FLinearColor OverchargeMagenta{1.f, 0.01f, 0.32f};
	static bool StartRally(ARLEnemyCharacter& Enemy, URLProjectileDefinitionDataAsset* Definition, bool bAdvanced = false);
	static bool StartRallyGroup(TArrayView<ARLEnemyCharacter*> Enemies, URLProjectileDefinitionDataAsset* Definition,
		bool bAdvanced, bool bChain = false, bool bDischarge = false);
	static bool StartCrossReturn(ARLEnemyCharacter& Receiver, ARLEnemyCharacter& Source,
		bool bAdvanced = false, class UMaterialInterface* ChargeMaterial = nullptr,
		TConstArrayView<ARLEnemyCharacter*> Squad = {});
	bool CanProvokePair() const;

	bool HandleProjectile(ARLProjectile& Projectile);
	void OnDefeated();
	void OnRallyParry(ARLProjectile& Shot, APawn& Player);
	bool IsInRallyDuel() const { return bInDuel; }
	bool IsBarrierLocked() const { return bBarrierLocked; }
	bool GetProjectileTint(FLinearColor& OutTint) const;
	FText GetProjectileIcon() const;
	static UTextRenderComponent* CreateMarker(AActor& Actor, float Height, float WorldSize);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class ERole : uint8 { Rally, CrossSource, CrossReceiver };
	enum class ERallyPhase : uint8 { Ready, Charging, Incoming, HeldReturn, Overloading };

	static URLChamberPracticeComponent* Attach(ARLEnemyCharacter& Enemy, ERole Role);
	void OpenBarrier(const FVector& Incoming);
	void UpdateMarker(const FText& Icon, const FLinearColor& Color);
	void UpdateRally(ARLEnemyCharacter& Enemy, APawn& Player, double Now);
	void PrepareRallyShot(ARLEnemyCharacter& Enemy, APawn& Player, double Now);
	ARLProjectile* GetLiveShot() const;
	void UpdateWarning(ARLProjectile& Shot, const FVector& Direction, float Length);
	void LockReturnLane(ARLEnemyCharacter& Enemy, APawn& Player, ARLProjectile& Shot);
	void ShowReturnLane(ARLProjectile& Shot, const FVector& Target);
	void HideReturnLane();
	UPROPERTY(Transient)
	TObjectPtr<class UInstancedStaticMeshComponent> ReturnGuide;
	TOptional<FVector> ReturnTarget;
	bool bPendingLane = false;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMeshComponent> Warning;
	bool bWarningEmphasized = false;
	FVector ChargeScale = FVector::OneVector;
	float OriginalMaxHealth = 0.f;
	FVector OriginalMeshScale = FVector::OneVector;
	int32 Returns = 0;
	int32 CounterStage = 0;
	bool bRetryCounter = false;
	bool bOpeningReturned = false;
	int32 MissedOpeners = 0;
	int32 MissedFeints = 0;
	FVector FinalImpact = FVector::ZeroVector;
	void FireFlanks(ARLEnemyCharacter& Enemy, const FVector& Spawn, const FVector& Direction, float Speed);
	void AdvanceFormation(ARLEnemyCharacter& Enemy, APawn& Player, float Dt, double Now);
	FVector StepVelocity = FVector::ZeroVector;
	double StepEnd = 0.;
	bool bAdvancedRally = false;
	bool bSuccessor = false;
	bool bDischargeOnWin = false;
	// INDEX_NONE for the original two waves, 0..2 for the succession wave.
	int32 ChainStage = INDEX_NONE;
	struct FEscort
	{
		TWeakObjectPtr<ARLEnemyCharacter> Enemy;
		uint64 Serial;
	};
	TArray<FEscort> Escorts;
	TWeakObjectPtr<class URLRallyFocusComponent> Focus;
	void BeginDuel(ARLProjectile& Shot, APawn& Player);
	bool bInDuel = false;

	UPROPERTY(Transient)
	TObjectPtr<URLProjectileDefinitionDataAsset> RallyDefinition;
	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> Marker;
	TWeakObjectPtr<ARLEnemyCharacter> Partner;
	URLChamberPracticeComponent* GetPartner() const;
	void UpdatePair(ARLEnemyCharacter& Enemy, APawn& Player, float Dt, double Now);
	void BreakLinkShield(const FVector& Direction);
	void BeginPairStagger(double Until);
	void Enrage();
	void UpdateLink(const ARLEnemyCharacter& Other, double Now);
	void PauseEscorts(bool bPause);
	void CleanupPair();
	void ResetPairShield();
	void SetPairColor(FLinearColor Color);
	void StartVolley(int32 Count, double Now);
	UPROPERTY(Transient) TObjectPtr<class URLBossChargeComponent> PairCharge;
	UPROPERTY(Transient) TObjectPtr<class UDecalComponent> ChargeLine;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Link;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Pulse;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> LinkMaterial;
	bool bEnraged = false;
	bool bEscortsPaused = false;
	bool bAdvancedPair = false;
	int32 ShieldHits = 0;
	int32 VolleyLeft = 0;
	double RecoverAt = 0.;
	double StaggerUntil = 0.;
	double NextCombo = 0.;
	double NextDash = 0.;
	TWeakObjectPtr<ARLProjectile> RallyShot;
	uint64 PartnerSerial = 0;
	uint64 RallyShotSerial = 0;
	double NextActionTime = 0.0;
	ERole Role = ERole::Rally;
	ERallyPhase RallyPhase = ERallyPhase::Ready;
	bool bBarrierLocked = false;
};
