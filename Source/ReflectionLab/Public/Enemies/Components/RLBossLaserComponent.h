#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLBossLaserComponent.generated.h"
class URLBossLaserDataAsset;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UAudioComponent;

UCLASS(ClassGroup=(ReflectionLab), meta=(BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLBossLaserComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URLBossLaserComponent();
	void Initialize(USkeletalMeshComponent* InMesh, UStaticMeshComponent* InBeam, UDecalComponent* InDecal, UMaterialInterface* Guide = nullptr);
	void Cancel(bool bResumeCombat = false);
	void SetBeatControlled(bool bEnabled) { bBeatControlled = bEnabled; }
	void QueueOpeningPreparation(const AActor* Marker, class UMaterialInterface* Guide);
	void AdvanceGrid(bool bEmergency, bool bEnableSweep, bool bFinal);
	void ResetPractice();
	void PassModules();
	static constexpr float HubAimTime(int32 Guards) { return Guards > 4 ? 2.f : Guards > 2 ? 1.7f : 1.4f; }
	void UpdateHub(TConstArrayView<TWeakObjectPtr<class ARLEnemyCharacter>> Members);
	bool IsPractice() const { return bPractice; }
	bool IsLaserHub() const { return bHub; }
	float GetShutdownAge() const;
	bool CanRequestLaser() const;
	bool RequestLaser();
	bool TryPrepareOnBeat();
	bool IsPreparing() const { return Phase == EPhase::Preparing; }
	bool IsFiring() const { return Phase == EPhase::Firing; }
	bool IsFading() const { return Phase == EPhase::Fading; }
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Laser") TObjectPtr<URLBossLaserDataAsset> Settings;
	// Opt-in minion group; the boss laser remains independent.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Laser") bool bSerializeWithPeers = false;
protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
	enum class EPhase : uint8 { Waiting, Preparing, Firing, Fading };
	void BeginPreparation();
	void BeginFiring();
	void BeginFadeOut();
	void UpdateVisualOpacity(float Opacity);
	void UpdateWarning();
	void UpdatePreparationPreview();
	void UpdateDecalProgress(float Progress);
	bool HasActivePeerLaser() const;
	void StopLaserAudio();
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> ChargeAudio;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> FireAudio;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> Decal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DecalMaterialInstance;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamMaterialInstance;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ReturnRay;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ReturnMaterial;
	EPhase Phase = EPhase::Waiting;
	FVector LockedDirection = FVector::ForwardVector;
	FVector LockedOrigin = FVector::ZeroVector;
	bool bAimLocked = false;
	bool bBeatControlled = false;
	bool bOpeningPreparationQueued = false;
	bool bPractice = false;
	float Head = 0.f;
	float TravelLimit = 0.f;
	float TurnAt = 0.f;
	float ReturnLimit = 0.f;
	float BeamRadius = 0.f;
	bool bReturnStopped = false;
	FVector ReturnDirection = FVector::ForwardVector;
	void AdvancePulse(float DeltaTime);
	void AdvanceReturn(float Distance);
	void CheckIncoming(const FVector& From, const FVector& To);
	float TravelRange(const FVector& Start, const FVector& Direction) const;
	bool bDouble = false, bSweepRole = false, bSweepEnabled = false, bSweeping = false;
	bool bReturnShot = false, bProvoked = false, bOverheat = false, bVulnerable = false;
	double LastShot = -100.;
	FVector SweepStart = FVector::ForwardVector;
	TSet<TWeakObjectPtr<AActor>> BeamHits;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GuideLine;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GuideTint;
	void FinishPracticeShot();
	float Windup() const;
	enum class EModule : uint8 { Basic = 1, Double = 2, Sweep = 4 };
	uint8 Modules = 0, LastInherited = 0;
	EModule Native = EModule::Basic;
	EModule Pattern = EModule::Basic;
	bool bGridChain = false;
	struct FHubGuard
	{
		TWeakObjectPtr<ARLEnemyCharacter> Unit;
		uint64 Serial;
		int32 Shots = 0;
	};
	TArray<FHubGuard> HubGuards;
	int32 GuardCursor = 0;
	int32 AimGuards = 6;
	float SplitDelay = -1.f;
	FVector SplitOrigin = FVector::ZeroVector;
	FVector SplitDirection = FVector::ZeroVector;
	void BeginHubAim();
	void TickHubVolley();
	void ReleaseHubGuards();
	bool bHub = false;
	TSet<TWeakObjectPtr<ARLEnemyCharacter>> SeveredGuards;
	double SweepPress = -1.;
	double SweepStarted = -1.;
	FVector SweepAxis = FVector::ForwardVector;
	float SweepAngle = 0.f;
	bool UpdatePlayerSweep();
	void CutSupplyLines(TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Members, float Reach, float HalfWidth);
	bool bBeamReturned = false;
	bool bReturnPerfect = false;
	bool bFlashCue = false;
	double ReturnStartedAt = 0.;
	float ReturnLife = 0.f;
	FVector ReturnStart = FVector::ZeroVector;
	struct FReturnImpact { FVector Point; double Time; };
	TArray<FReturnImpact> ReturnImpacts;
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> ReturnLight;
	bool bReturnChecked = false;
	bool bCanReturn = false;
	void ResolveLaserReturn(float Previous, float Next);
	void DrawReturnLight(float DeltaTime);
	bool bLinked = false;
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> SupplyLines;
	double RefreshLinesAt = 0.;
	bool bInheritedShot = false;
	bool bAlternate = false;
	float PreviousHealth = 0.f;
	float Cooling = 0.f;
	double HubTripTime = -10.;
	FVector LastCutPoint = FVector::ZeroVector;
	double TransferTime = -10.;
	FVector TransferOrigin = FVector::ZeroVector;
	EModule NextPattern() const;
	void UpdatePanels();
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> Panels;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PanelMaterial;
	int32 PanelState = INDEX_NONE;
	void ResolvePracticeBeam(const FVector& Origin, const FVector& End, float HalfWidth);
	float Remaining = 0.0f;
};
