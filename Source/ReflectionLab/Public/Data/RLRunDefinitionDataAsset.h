#pragma once

#include "CoreMinimal.h"
#include "Data/RLCombatPacingSettings.h"
#include "Data/RLDifficultyScheduleDataAsset.h"
#include "Engine/DataAsset.h"
#include "RLRunDefinitionDataAsset.generated.h"

class URLDifficultyScheduleDataAsset;
class URLRunRewardDataAsset;
class ARLEnemyCharacter;
class URLArenaExperimentDataAsset;

UENUM(BlueprintType)
enum class ERLChamberEncounter : uint8
{
	Legacy, Training, Explosion, Cover, Mirror, Rhythm, FinalBoss, OverloadRally, CrossReturnTwins
};

USTRUCT(BlueprintType)
struct REFLECTIONLAB_API FRLChamberTravelSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chamber")
	bool bWalkToExit = true;
	// Local XY offsets from the game mode's arena center, inside the existing walls.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chamber")
	FVector2D ExitOffset = FVector2D(1250, 1250);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chamber")
	FVector2D EntryOffset = FVector2D(-1250, -1250);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chamber", meta=(ClampMin="100"))
	float ExitHalfWidth = 220;
};

USTRUCT(BlueprintType)
struct REFLECTIONLAB_API FRLEnemyHealthMix
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float NormalHealth = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float ReinforcedHealth = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float HeavyHealth = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float ReinforcedRatio = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float HeavyRatio = 0;
	float GetHealthForSpawn(int32 Index, int32 Count) const;
};

USTRUCT(BlueprintType)
struct REFLECTIONLAB_API FRLCoverCrossfireSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crossfire", meta=(ClampMin="0.1"))
	float WarningSeconds = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crossfire", meta=(ClampMin="0.1"))
	float RecoverySeconds = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crossfire", meta=(ClampMin="0.05"))
	float BurstShotInterval = 0.17f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crossfire", meta=(ClampMin="1", ClampMax="8"))
	int32 BurstShotCount = 4;
};

UENUM(BlueprintType)
enum class ERLChamberApproachRule : uint8
{
	Standard, Rally, CrossReturn, CrossReturnRelay
};

USTRUCT(BlueprintType)
struct REFLECTIONLAB_API FRLChamberApproachDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach")
	bool bEnabled = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(EditCondition="bEnabled",
		ToolTip="Campaign approach population is read from the level's spawn points. The wave's Enemy Count is ignored."))
	FRLWaveDefinition Wave;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(EditCondition="bEnabled"))
	ERLChamberApproachRule Rule = ERLChamberApproachRule::Standard;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(EditCondition="bEnabled"))
	FText Briefing;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(EditCondition="bEnabled"))
	FName RoomTagPrefix = TEXT("Approach");
	// Optional separate formation for a follow-up wave inside the same room.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(EditCondition="bEnabled"))
	FName SpawnTagPrefix = NAME_None;
	// When assigned, spawn this class at each RobotSpawn point for this approach.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(EditCondition="bEnabled"))
	TSubclassOf<ARLEnemyCharacter> SpecialEnemyClass;

	FName GetRoomTag(const TCHAR* Suffix) const;
	FName GetSpawnTag(const TCHAR* Suffix) const
	{
		return SpawnTagPrefix.IsNone() ? GetRoomTag(Suffix) : FName(SpawnTagPrefix.ToString() + Suffix);
	}
};

USTRUCT(BlueprintType)
struct REFLECTIONLAB_API FRLRoundDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round")
	FName RoundName = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round")
	bool bIsTutorial = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber")
	ERLChamberEncounter ChamberEncounter = ERLChamberEncounter::Legacy;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber")
	bool bOfferChamberReward = false;

	// Optional ordered trio. Empty rounds continue to draw from the run pool.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber")
	TArray<TObjectPtr<URLRunRewardDataAsset>> FixedRewards;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber", meta=(ClampMin="1"))
	float ChamberBossHealth = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber", meta=(ClampMin="0",
		ToolTip="Legacy approach flag used when Chamber Approach is disabled. A positive value enables the legacy approach. Population comes from level spawn points."))
	int32 ChamberApproachEnemyCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber")
	FRLChamberApproachDefinition ChamberApproach;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber")
	TArray<FRLChamberApproachDefinition> AdditionalChamberApproaches;

	int32 GetChamberApproachCount() const
	{
		return ChamberApproach.bEnabled || ChamberApproachEnemyCount > 0 ? 1 + AdditionalChamberApproaches.Num() : 0;
	}
	const FRLChamberApproachDefinition& GetChamberApproach(int32 Index) const
	{
		return Index == 0 ? ChamberApproach : AdditionalChamberApproaches[Index - 1];
	}
	bool ContinuesInSameRoom(int32 Index) const
	{
		return Index >= 0 && Index + 1 < GetChamberApproachCount() &&
			GetChamberApproach(Index).bEnabled && GetChamberApproach(Index + 1).bEnabled &&
			!GetChamberApproach(Index).RoomTagPrefix.IsNone() &&
			GetChamberApproach(Index).RoomTagPrefix == GetChamberApproach(Index + 1).RoomTagPrefix;
	}
	int32 GetRoomStartWave(int32 Index) const
	{
		while (Index > 0 && ContinuesInSameRoom(Index - 1)) { --Index; }
		return Index;
	}
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Chamber",
		meta=(EditCondition="ChamberEncounter == ERLChamberEncounter::Cover", EditConditionHides))
	FRLCoverCrossfireSettings CoverCrossfire;

	// Standalone geometry levels. The connector is local to this room's world offset.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Room")
	TSoftObjectPtr<UWorld> RoomLevel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Room")
	TSoftObjectPtr<UWorld> ExitConnectorLevel;
	// Only the first room uses this origin. Subsequent rooms dock to the preceding connector.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Room")
	FVector RoomWorldOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Room", meta=(ClampMin="0"))
	float RoomCameraArmLength = 0.0f;

	// Retained for existing asset compatibility. Wave completion now ends a round.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deprecated", meta = (DeprecatedProperty, DeprecationMessage = "Rounds now end after the final wave."))
	float DurationSeconds = 300.0f;

	// Serialization compatibility only; post-reward progression is now immediate.
	UPROPERTY(meta = (DeprecatedProperty, DeprecationMessage = "Post-round waiting has been removed."))
	float IntermissionDurationSeconds = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Instanced, Category = "Round")
	TObjectPtr<URLDifficultyScheduleDataAsset> DifficultySchedule;

	// These belong to this displayed round, never to an index in a second map.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Experiment")
	TObjectPtr<URLArenaExperimentDataAsset> Experiment;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Enemies")
	TSubclassOf<ARLEnemyCharacter> EnemyClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Enemies", meta=(ClampMin="0", ToolTip="0 uses the wave enemy count multiplied by EnemyCountMultiplier."))
	int32 EnemyCountOverride = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Enemies", meta=(ClampMin="1"))
	int32 EnemyCountMultiplier = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Enemies")
	bool bSingleWave = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Enemies")
	bool bOverrideEnemyHealth = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Enemies", meta=(EditCondition="bOverrideEnemyHealth", EditConditionHides))
	FRLEnemyHealthMix EnemyHealth;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Combat", meta=(ClampMin="0.1"))
	float BaseAttackTimingMultiplier = 2;

	// Zero follows campaign progression. Set a tier to preserve authored timings when moving a chamber.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Round|Combat", meta=(ClampMin="0"))
	int32 AttackFrequencyRound = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Cleanup")
	bool bClearEnemiesOnComplete = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Cleanup")
	bool bClearProjectilesOnComplete = true;
};

UCLASS(BlueprintType)
class REFLECTIONLAB_API URLRunDefinitionDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Run|Chamber Travel")
	FRLChamberTravelSettings ChamberTravel;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Run|Combat Pacing")
	FRLCombatPacingSettings CleanupPacing;
	// Migration-only source fields. Runtime uses FRLRoundDefinition exclusively.
	UPROPERTY()
	TMap<int32, TObjectPtr<URLArenaExperimentDataAsset>> RoundExperiments;
	// Displayed rounds. Custom enemy classes (boss encounters) retain their own health.
	UPROPERTY()
	TMap<int32, FRLEnemyHealthMix> RoundEnemyHealthMixes;

	const FRLEnemyHealthMix* GetEnemyHealthMix(int32 RoundNumber) const
	{
		const FRLEnemyHealthMix* Result = nullptr;
		int32 LatestRound = 0;
		for (const auto& Entry : RoundEnemyHealthMixes)
		{
			if (Entry.Key > LatestRound && Entry.Key <= RoundNumber)
			{
				LatestRound = Entry.Key;
				Result = &Entry.Value;
			}
		}
		return Result;
	}
	// Uses displayed main-game round numbers, after wave splitting; tutorial is excluded.
	UPROPERTY()
	TMap<int32, TSubclassOf<ARLEnemyCharacter>> RoundEnemyClasses;
	// Explicit encounter sizes bypass the ordinary doubled-enemy balance rule.
	UPROPERTY()
	TMap<int32, int32> RoundEnemyCounts;
	UPROPERTY()
	TSet<int32> SingleWaveRounds;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category="Run|Migration", meta=(ToolTip="Enabled after migration. For a newly authored run, enable this before adding displayed rounds; legacy assets must use MigrateLegacyRoundLayout first."))
	bool bExplicitRoundLayout = false;
	// One-time conversion, also available to editor Python. Never saves implicitly.
	UFUNCTION(BlueprintCallable, Category="Run|Migration")
	bool MigrateLegacyRoundLayout();
	// Uses the displayed main-game round number in Rounds; tutorial is excluded.
	// Zero preserves normal entry; tutorial-only mode ignores this override.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run|Testing", meta = (ClampMin = "0", ToolTip = "0: normal start. Positive values: start at this main-game round (excluding tutorial). Skipped rewards are not granted. Ignored in tutorial-only mode."))
	int32 StartingRoundNumber = 0;

#if WITH_EDITORONLY_DATA
	UPROPERTY(EditDefaultsOnly, Category = "Run|Testing", meta = (DisplayName = "Start From Boss", ToolTip = "PIE only. Skip the approach rooms of the starting campaign round. Later rounds start normally."))
	bool bStartFromBoss = false;

	UPROPERTY(EditDefaultsOnly, Category = "Run|Testing", meta = (DisplayName = "Start Invincible", ToolTip = "PIE only. Toggle during play with P."))
	bool bStartInvincible = false;
#endif

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run|Rewards")
	TArray<TObjectPtr<URLRunRewardDataAsset>> RewardPool;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run|Progression")
	bool bRepeatFinalRound = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run|Progression", meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float AttackFrequencyGrowthPerRound = 1.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run|Progression", meta = (ClampMin = "1.0", ClampMax = "100.0"))
	float MaxAttackFrequencyMultiplier = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run")
	TArray<FRLRoundDefinition> Rounds;
};
