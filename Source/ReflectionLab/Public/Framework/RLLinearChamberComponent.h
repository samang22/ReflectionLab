#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/RLRunDefinitionDataAsset.h"
#include "Framework/RLChamberTransitions.h"
#include "Framework/RLBankVolley.h"
#include "RLLinearChamberComponent.generated.h"

class AStaticMeshActor;
class UStaticMeshComponent;
class ADecalActor;
class ATriggerBox;
class APawn;
class ARLWallTurret;
class ARLExplosiveBossPart;
class ARLExplosiveLaserLanes;
class ARLExpandingRingAttack;
class ARLCrossReturnBoss;
class ARLProjectile;
class ARLProjectileMirrorWall;
class ARLDirectionalShieldBoss;
class URLProjectileDefinitionDataAsset;
class UMaterialInterface;
class ULevel;
class ULevelStreamingDynamic;
class USpringArmComponent;

enum class ERLCampaignRoomState : uint8 { Inactive, Ready, Active, Cleared, Exiting, Completed };
enum class ERLCampaignRoomLoad : uint8 { Loading, Ready, Failed };

struct FRLChamberApproachSpawn
{
	FTransform Transform;
	bool bUsesSpecialClass = false;
	TWeakObjectPtr<const AActor> Marker = nullptr;
};

UCLASS(Config=Game)
class REFLECTIONLAB_API URLLinearChamberComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URLLinearChamberComponent();
	ERLCampaignRoomLoad LoadRooms(const TArray<FRLRoundDefinition>& Rounds);
#if WITH_EDITOR
	void UsePreviewRoom(int32 Index) { PreviewRoomIndex = Index; }
#endif
	bool PrepareRoom(int32 Index, bool bArrivedOnFoot);
	void BeginMirrorDeployment(float CountdownSeconds);
	void ResetMirrorDeployment();
	bool PrepareApproachRoom(const FRLRoundDefinition& Round, int32 Index = 0, bool bStartAtBoss = false, bool bResetRoute = false);
	bool GatherApproachSpawns(const FRLChamberApproachDefinition& Approach,
		TArray<FRLChamberApproachSpawn>& OutSpawns) const;
	void SetApproachCombatEnabled(const FRLChamberApproachDefinition& Approach, bool bEnabled);
	void PrepareBankRoom(TArray<FRLChamberApproachSpawn>& Spawns);
	void ObserveBankAttempt(const FGuid& Attempt, const ARLProjectile& Shot, APawn* Target, APawn* BlockingGuard);
	void ConfigureBankEnemy(ARLEnemyCharacter& Enemy, const AActor* Marker, URLProjectileDefinitionDataAsset* Shot, int32 ReserveIndex = INDEX_NONE);
	void SplitReinforcements(TArray<FRLChamberApproachSpawn>& Spawns, int32 GridWaveIndex);
	const TArray<TWeakObjectPtr<class ARLEnergyCanister>>& GetGridCells() const { return GridCells; }
	bool UsesSplitGrid() const { return GridWave == 2; }
	void PreviewTwinRelay(const FRLChamberApproachDefinition& Approach, float Delay);
	int32 PrepareTwinRelay(const FRLChamberApproachDefinition& Approach);
	bool AwaitReinforcements(const FRLChamberApproachDefinition& Approach, int32 Alive,
		const TArray<TWeakObjectPtr<class ARLEnemySpawner>>& Spawners);
	void ConfigureAssaultEnemy(ARLEnemyCharacter& Enemy, const AActor* Marker, int32 Index);
	bool ReserveCharge(ARLEnemyCharacter& Enemy);
	bool ReserveCrossfireAttack(ARLEnemyCharacter& Enemy, bool bSniper);
	UMaterialInterface* GetChargeMaterial() const { return ChargeMaterial.Get(); }
	void UpdateMirrorPressure(int32 Alive);
	void TrackApproachEnemies(TConstArrayView<ARLEnemyCharacter*> Enemies);
	TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> GetApproachEnemies() const { return ApproachEnemies; }
	TWeakObjectPtr<class ARLBreakableWall> VeraWall;
	bool HasIntactApproachBarrier(const FRLChamberApproachDefinition& Approach) const;
	bool HasDeployableMirrors() const { return !ChamberMirrors.IsEmpty(); }
	void OpenApproachRoute(const FRLChamberApproachDefinition& Approach, bool bNextIsBoss);
	const AActor* GetApproachRoomEntry(const FRLChamberApproachDefinition& Approach) const;
	bool TryEnterApproachRoom(const FRLRoundDefinition& Round, int32 Index, const APawn* Player);
	bool TryEnterBossRoom(const APawn* Player);
	const AActor* GetBossRoomEntry() const;
	void MarkActive(bool bDeployMirrors = true);
	void MarkCleared();
	void MarkCompleted();
	void ResetRoomCamera();
	void OpenRoomExit();
	bool BeginConnector(int32 NextIndex);
	ULevel* GetActiveLevel() const;
	FBox2D GetProjectilePlayArea() const { return ProjectilePlayArea; }
	FTransform GetSpawnTransform(FName Tag, int32 Index = 0) const;
	const AActor* FindRoomMarker(FName Tag) const;
	const AActor* GetEntranceThreshold(int32 Index) const;
	const AActor* GetExitThreshold() const;
	float GetGateHalfWidth(const AActor* Threshold) const;
	void BeginEncounter(ERLChamberEncounter Encounter, ARLEnemyCharacter* Boss);
	void BeginTwinEncounter(ARLCrossReturnBoss& Left, ARLCrossReturnBoss& Right);
	bool IsRallyBossExposed() const;
	FText GetRallyBossStatus() const;
	bool TryStrikeRallyBoss(APawn* Player, FHitResult& OutHit);
	void BeginCrossfire(const FRLCoverCrossfireSettings& Settings, bool bApproach);
	void ClearEncounter();
	ARLEnemyCharacter* GetBoss() const { return ActiveBoss.Get(); }
	ERLChamberEncounter GetEncounter() const { return ActiveEncounter; }
	const TArray<TObjectPtr<ARLExplosiveBossPart>>& GetExplosiveParts() const { return ExplosiveParts; }
	float GetCoreSecondsLeft() const { return FMath::Max(0.f, CoreStateEndTime - Elapsed); }
	bool HasReclaimedMirror() const { return bFirstMirrorReleased; }
	bool IsClaimingMirror() const { return MirrorControl == EMirrorControl::Warning; }
	bool HasOccupiedMirror() const { return MirrorControl == EMirrorControl::Occupied; }
#if WITH_EDITOR
	bool CanDebugStagger() const;
	void DebugStaggerBoss();
	void DebugApproachWall(const FRLChamberApproachDefinition& Stage, bool bRestore);
#endif
	bool IsExplosiveBossExposed() const { return CoreState == ECoreState::Exposed; }
	bool IsExplosiveBossRecovering() const { return CoreState == ECoreState::Recovering; }
	bool IsExplosiveBossFinal() const { return bExplosiveFinal; }
	bool TryStrikeExplosiveBoss(APawn* Player, FHitResult* OutHit = nullptr);
	float GetReactorBreakupTimeLeft() const;
	FVector GetExitGuideTarget(const FVector& PlayerLocation) const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function) override;

private:
	ULevel* GetRoomLevel(int32 Index) const;
	AActor* FindMutableRoomMarker(FName Tag);
	AStaticMeshActor* AddPanel(const FVector& Offset, const FVector& Size, bool bBlock,
		UMaterialInterface* Material = nullptr);
	void FireRhythmBeat(int32 Beat, int32 Cycle);
	void FireShot(const FVector& Offset, const FVector& Direction, bool bParryable, float Speed = 0);
	void ShowCue(float Y, bool bDanger);
	void SetupExplosiveBoss();
	void UpdateExplosiveBoss();
	enum class ESpecial : uint8 { None, Ring, Barrage, Sweep, Rings, Focus, Supply, Cross, Pulse, Fan };
	ESpecial SelectSpecial() const;
	void BeginSpecial(ESpecial Attack, APawn& Player);
	void UpdateSpecial(APawn& Player);
	void CancelSpecial();
	void LaunchBossRing(float Speed);
	void FirePartShot(ARLExplosiveBossPart& Part, const FVector& Target);
	void FireCoreBomb(const APawn& Player);
	int32 BossPhase() const;
	friend class FRLExplosiveBossPartsTest;
	friend class FRLTutorialRewardTest;
	void HandleExplosivePartBroken(ARLExplosiveBossPart* Part);
	void UpdatePartRepairs(const APawn& Player);
	void SetExplosiveBossExposed(bool bExposed);
	void BeginCoreRecovery(float StartTime);
	bool HasIntactExplosivePart() const;
	void ClearExplosiveBoss();
	void UpdateCrossfire();
	void StopCrossfire();
	void HideCrossfireWarnings();
	void ShowCrossfireWarnings();
	void FireCrossfireBurstShot();

	UPROPERTY(Transient) TArray<TObjectPtr<AStaticMeshActor>> EncounterPanels;
	UPROPERTY(Transient) TArray<TObjectPtr<ULevelStreamingDynamic>> RoomLevels;
	UPROPERTY(Transient) TArray<TObjectPtr<ULevelStreamingDynamic>> ConnectorLevels;
	TArray<ERLCampaignRoomState> RoomStates;
	TArray<float> RoomCameraLengths;
	UPROPERTY(Config)
	TMap<FName, float> ApproachCameraDistanceMultipliers;
	int32 ActiveRoomIndex = INDEX_NONE;
	int32 PreviewRoomIndex = INDEX_NONE;
	FRLChamberCamera RoomCamera;
	FRLChamberDoors Doors;
	TWeakObjectPtr<ATriggerBox> BossRoomEntry;
	TArray<TWeakObjectPtr<ARLEnemyCharacter>> ApproachEnemies;
	TArray<FRLChamberApproachSpawn> BreachGroup, ReserveGroup, LastBankGroup;
	struct FCrossfireAttack
	{
		TWeakObjectPtr<ARLEnemyCharacter> Enemy;
		double AvailableAt = 0.;
		double BusyUntil = 0.;
		bool bSniper = false;
	};
	TArray<FCrossfireAttack> CrossfireAttacks;
	double NextCrossfireStart = 0.;
	int32 BankStage = 0;
	FGuid LastBankAttempt;
	TWeakObjectPtr<APawn> LastBlockingGuard;
	int32 MissedBanks = 0;
	int32 BankSniperIndex = 0;
	UPROPERTY(Transient) TObjectPtr<class URLBossSummonVisualComponent> SpawnWarnings;
	UPROPERTY(EditDefaultsOnly, Category="Approach") TObjectPtr<UMaterialInterface> WarningMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Approach") TObjectPtr<UMaterialInterface> ChargeMaterial;
	double SpawnAt = -1;
	int32 GridWave = INDEX_NONE;
	int32 GridStage = 0;
	TArray<FRLChamberApproachSpawn> FinalGridReserve;
	TArray<TWeakObjectPtr<class ARLEnergyCanister>> GridCells;
	void UpdateGrid(int32 Alive);
	int32 MirrorPressureCount = INDEX_NONE;
	double NextCharge = 0;
	void ResetReinforcements();
	void ShowSpawnWarnings(TConstArrayView<FRLChamberApproachSpawn> Spawns, float Duration);
	FBox2D ProjectilePlayArea = FBox2D(ForceInit);
	void ApplyProjectileBounds(const AActor& Bounds);
	void ApplyRoomCamera(float Length, const AActor* Bounds = nullptr, float DistanceMultiplier = 1.0f, const AActor* Frame = nullptr);
	bool PrepareBossRoom(bool bAnimateDoor);
	void SetDoor(int32 Index, FName Tag, bool bOpen, bool bAnimate = false);
	void UpdateMirrorDeployment();
	void UpdateMirrorPossession(APawn* Boss);
	void TriggerPracticePossession(ARLProjectileMirrorWall& Wall, APawn& Target);
	void StopPracticePossession();
	FTimerHandle PracticePossessionTimer;
	TWeakObjectPtr<ARLProjectileMirrorWall> TriggeredPracticeWall;
	void ReleaseOccupiedMirror(bool bAimedDoubleBank = false);
	void HandleMirrorCounter();
	void ForceMirrorStagger(ARLDirectionalShieldBoss& Boss);
	static constexpr float MirrorStaggerSeconds = 7.f;
	void UpdateMirrorCombat(ARLDirectionalShieldBoss& Boss, float DeltaTime);
	FRLBankVolley BankVolley;
	bool bCompressing = false;
	enum class EMirrorControl : uint8 { Rest, Warning, Occupied, Stagger };
	EMirrorControl MirrorControl = EMirrorControl::Rest;
	int32 PossessionIndex = 0;
	bool bFirstMirrorReleased = false;
	static constexpr float MirrorWarningDuration = 0.6f;
	float MirrorWarningAt = 0.f;
	void SetMirrorGuidesVisible(bool bVisible);
	void SetMirrorsDeployed();
	struct FChamberMirror
	{
		TWeakObjectPtr<ARLProjectileMirrorWall> Wall;
		FVector RaisedLocation;
		float Inset = 0.f;
	};
	TArray<FChamberMirror, TInlineAllocator<4>> ChamberMirrors;
	TArray<TWeakObjectPtr<AActor>, TInlineAllocator<4>> ChamberMirrorGuides;
	double MirrorDeployEndTime = 0;
	double MirrorLowerEndTime = 0;
	UPROPERTY(Transient) TObjectPtr<AStaticMeshActor> Cue;
	UPROPERTY(EditDefaultsOnly, Category = "Chamber|Presentation")
	TSubclassOf<ARLWallTurret> WallTurretClass;

	UPROPERTY(Transient) TObjectPtr<ARLWallTurret> EncounterTurret;
	UPROPERTY(Transient) TArray<TObjectPtr<ARLExplosiveBossPart>> ExplosiveParts;
	TWeakObjectPtr<ARLExplosiveLaserLanes> LaserLanes;
	TArray<TWeakObjectPtr<ARLExpandingRingAttack>> ExplosiveRings;
	ESpecial ActiveSpecial = ESpecial::None;
	int32 SpecialIndex = 0;
	int32 LastSpecialPhase = 0;
	int32 SpecialShots = 0;
	float SpecialStart = 0;
	float SpecialNextShot = 0;
	float SweepAngle = 0;
	bool bSpecialHit = false;
	bool bReverseSweep = false;
	FVector SpecialTarget = FVector::ZeroVector;
	int32 PendingLaserIndex = INDEX_NONE;
	TArray<float> PartRepairTimes;
	bool bExplosiveFinal = false;
	int32 MissedRepairIndex = INDEX_NONE;
	bool bFirstPartBroken = false;
	TWeakObjectPtr<ARLExplosiveBossPart> WarningPart;
	float CoreStateEndTime = 0.0f;
	float ExplosiveBossDamageRemaining = 0.0f;
	TWeakObjectPtr<AActor> ReactorBreakup;
	enum class ECoreState : uint8 { Active, Exposed, Recovering };
	ECoreState CoreState = ECoreState::Active;
	float NextExplosiveVolley = 0;
	float NextSpecial = 0;
	float NextPartVolley = 0;
	int32 NextPartIndex = 0;
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	friend struct FRLLabTuning;
#endif
	UPROPERTY() TSubclassOf<ARLProjectile> ProjectileClass;
	UPROPERTY() TObjectPtr<URLProjectileDefinitionDataAsset> NormalShot;
	UPROPERTY() TObjectPtr<URLProjectileDefinitionDataAsset> ExplosiveShot;
	UPROPERTY() TObjectPtr<URLProjectileDefinitionDataAsset> DangerShot;
	TWeakObjectPtr<ARLEnemyCharacter> ActiveBoss;
	ERLChamberEncounter ActiveEncounter = ERLChamberEncounter::Legacy;
	FVector Origin = FVector::ZeroVector;
	float Elapsed = 0;
	int32 NextBeat = 0;
	int32 NextCue = 0;
	bool bFinalRearPosition = false;
	struct FCrossfireState
	{
		FRLCoverCrossfireSettings Settings;
		TArray<TWeakObjectPtr<ARLWallTurret>, TInlineAllocator<2>> Turrets;
		TArray<TWeakObjectPtr<ADecalActor>, TInlineAllocator<2>> Warnings;
		FVector Aim = FVector::ZeroVector;
		float NextActionTime = 0.0f;
		int32 ShotsFired = 0;
		bool bWarning = false;
		bool bActive = false;
		bool bApproach = false;
	} Crossfire;
};
