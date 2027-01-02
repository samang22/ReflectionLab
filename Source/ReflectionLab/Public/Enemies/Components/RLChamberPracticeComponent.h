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
	enum class ECrossGroup : uint8 { Standard, RelayOpening, RelayReserve, Asymmetric, Synchronized };
	static bool StartCrossReturn(ARLEnemyCharacter& Receiver, ARLEnemyCharacter& Source,
		bool bAdvanced = false, class UMaterialInterface* ChargeMaterial = nullptr,
		TConstArrayView<ARLEnemyCharacter*> Squad = {}, ECrossGroup Group = ECrossGroup::Standard);
	bool CanProvokePair() const;
	void OnExposedBatHit();

	bool HandleProjectile(ARLProjectile& Projectile);
	void OnDefeated();
	void OnRallyParry(ARLProjectile& Shot, APawn& Player);
	bool IsInRallyDuel() const { return bInDuel; }
	bool IsAdvancedPair() const { return bAdvancedPair; }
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
	static constexpr float PairHitStun = .45f;
	void InterruptPairAttack(float StunSeconds);
	void BreakLinkShield(const FVector& Direction, float StunSeconds = PairHitStun);
	void OnPartnerImpact();
	void BeginPairStagger(double Until);
	void QueueProtection(double Now);
	void CancelProtection();
	enum class EDischarge : uint8 { GunnerOverload, QuickBreak };
	void DischargePair(EDischarge Kind);
	double NextOverloadAt = 0.;
	void Enrage();
	void UpdateLink(FVector Endpoint, bool bOtherShield, double Now);
	void PauseEscorts(bool bPause);
	void CleanupPair();
	void ResetPairShield();
	void SetPairColor(FLinearColor Color);
	void RestorePairMarker();
	void StartVolley(int32 Count, double Now);
	void UpdateJointAttack(URLChamberPracticeComponent& Runner, const APawn& Player, float Dt, double Now);
	void EndJointAttack(URLChamberPracticeComponent& Runner, double Now);
	static constexpr float OverloadRadius = 650.f;
	struct FWing
	{
		int32 EscortIndex = INDEX_NONE;
		bool bAiming = false;
		FVector Target = FVector::ZeroVector;
		TWeakObjectPtr<class UStaticMeshComponent> Guide;
	};
	FWing Wings[2];
	ARLEnemyCharacter* ResolveEscort(int32 Index) const;
	void MoveWings(const APawn& Player, float Dt);
	bool AimWings(const APawn& Player, bool bCover = false);
	double CoverShotAt = 0.;
	void ClearWingAim(bool bFire);
	class UStaticMeshComponent* MakeSegment(UMaterialInterface* Material);
	UPROPERTY(Transient) TObjectPtr<class URLBossChargeComponent> PairCharge;
	UPROPERTY(Transient) TObjectPtr<class UDecalComponent> ChargeLine;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Link;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Pulse;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> LinkMaterial;
	bool bEnraged = false;
	double RetreatRemaining = 0.;
	double ReloadUntil = 0.;
	enum class EJointAttack : uint8 { Charge, Barrage, Flank, Reserve };
	enum class EJointPhase : uint8 { None, Deploying, Lead, FollowUp, Burst, Sidestep, Crossfire, WingAim };
	EJointAttack JointAttack = EJointAttack::Charge;
	EJointPhase JointPhase = EJointPhase::None;
	ECrossGroup CrossGroup = ECrossGroup::Standard;
	FVector FlankGoal = FVector::ZeroVector;
	double RelayShotAt = 0.;
	double RelayLeadAt = 0.;
	FVector TransferOrigin = FVector::ZeroVector;
	double TransferUntil = 0.;
	bool bEscortsPaused = false;
	bool bAdvancedPair = false;
	bool bCanProtect = false;
	bool bDashFanPending = false;
	double ProtectAt = 0.;
	int32 ProtectionShots = 0;
	double ExposedAt = 0.;
	int32 ShieldHits = 0;
	int32 VolleyLeft = 0;
	double RecoverAt = 0.;
	double StaggerUntil = 0.;
	double InterruptedUntil = 0.;
	double BackflowUntil = 0.;
	bool bBackflowFromGun = false;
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
