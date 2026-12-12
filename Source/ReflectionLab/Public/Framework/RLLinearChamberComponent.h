#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/RLRunDefinitionDataAsset.h"
#include "RLLinearChamberComponent.generated.h"

class AStaticMeshActor;
class UStaticMeshComponent;
class ADecalActor;
class ATriggerBox;
class APawn;
class ARLWallTurret;
class ARLExplosiveBossPart;
class ARLCrossReturnBoss;
class ARLProjectile;
class ARLProjectileMirrorWall;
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
	bool PrepareApproachRoom(const FRLRoundDefinition& Round, int32 Index = 0);
	bool GatherApproachSpawns(const FRLChamberApproachDefinition& Approach,
		TArray<FRLChamberApproachSpawn>& OutSpawns) const;
	void SetApproachCombatEnabled(const FRLChamberApproachDefinition& Approach, bool bEnabled);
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
	bool IsExplosiveBossExposed() const { return bExplosiveBossExposed; }
	bool TryStrikeExplosiveBoss(APawn* Player, FHitResult* OutHit = nullptr);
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
	void HandleExplosivePartBroken(ARLExplosiveBossPart* Part);
	void UpdateDestroyedParts(const APawn* Player);
	void SetExplosiveBossExposed(bool bExposed);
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
	TWeakObjectPtr<USpringArmComponent> CameraBoom;
	TWeakObjectPtr<ATriggerBox> BossRoomEntry;
	float DefaultArmLength = 0.0f;
	float TargetArmLength = 0.0f;
	FVector DefaultCameraOffset = FVector::ZeroVector;
	FBox CameraBounds = FBox(ForceInit);
	FBox CombatCameraFrame = FBox(ForceInit);
	FBox2D ProjectilePlayArea = FBox2D(ForceInit);
	void ApplyProjectileBounds(const AActor& Bounds);
	void ApplyRoomCamera(float Length, const AActor* Bounds = nullptr, float DistanceMultiplier = 1.0f, const AActor* Frame = nullptr);
	void UpdateRoomCamera(float DeltaTime);
	void SetDoor(int32 Index, FName Tag, bool bOpen, bool bAnimate = false);
	void UpdateDoorMotions(float DeltaTime);
	void FinishDoorMotion(int32 Index);
	struct FDoorMotion
	{
		TWeakObjectPtr<UStaticMeshComponent> DoorMesh;
		TWeakObjectPtr<UStaticMeshComponent> Panel;
		float Height = 0.0f;
		bool bOpening = false;
		float Elapsed = 0.0f;
	};
	TArray<FDoorMotion, TInlineAllocator<2>> DoorMotions;
	void UpdateMirrorDeployment();
	void UpdateMirrorPossession(APawn* Boss);
	void TriggerPracticePossession(ARLProjectileMirrorWall& Wall, APawn& Target);
	void StopPracticePossession();
	FTimerHandle PracticePossessionTimer;
	TWeakObjectPtr<ARLProjectileMirrorWall> TriggeredPracticeWall;
	int32 MirrorPossessionPhase = INDEX_NONE;
	void SetMirrorGuidesVisible(bool bVisible);
	void SetMirrorsDeployed();
	struct FChamberMirror
	{
		TWeakObjectPtr<ARLProjectileMirrorWall> Wall;
		FVector RaisedLocation;
	};
	TArray<FChamberMirror, TInlineAllocator<4>> ChamberMirrors;
	TArray<TWeakObjectPtr<AActor>, TInlineAllocator<4>> ChamberMirrorGuides;
	double MirrorDeployEndTime = 0;
	double MirrorLowerEndTime = 0;
	double MirrorLockTime = -1;
	FVector MirrorCameraKick = FVector::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<AStaticMeshActor> Cue;
	UPROPERTY(EditDefaultsOnly, Category = "Chamber|Presentation")
	TSubclassOf<ARLWallTurret> WallTurretClass;

	UPROPERTY(Transient) TObjectPtr<ARLWallTurret> EncounterTurret;
	UPROPERTY(Transient) TArray<TObjectPtr<ARLExplosiveBossPart>> ExplosiveParts;
	struct FDestroyedPart
	{
		TWeakObjectPtr<ARLExplosiveBossPart> Part;
		float RestoreTime;
	};
	TArray<FDestroyedPart> DestroyedParts;
	TWeakObjectPtr<ARLExplosiveBossPart> WarningPart;
	float ExplosiveBossExposedUntil = 0.0f;
	float ExplosiveBossDamageRemaining = 0.0f;
	bool bExplosiveBossExposed = false;
	float NextExplosiveVolley = 0;
	float NextExplosiveBossRing = 0;
	float NextPartVolley = 0;
	int32 NextPartIndex = 0;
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
	TWeakObjectPtr<ARLCrossReturnBoss> RightTwin;
	float NextTwinShotTime = 0.0f;
	bool bFireRightTwinNext = false;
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
