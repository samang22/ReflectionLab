#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLWaveComponent.generated.h"

class ARLEnemyCharacter;
class ARLEnemySpawner;
class URLArenaExperimentComponent;
class URLArenaExperimentDataAsset;
class URLLinearChamberComponent;
struct FRLChamberApproachSpawn;
struct FRLDifficultyPhase;
struct FRLRoundDefinition;
struct FRLWaveDefinition;

struct FRLWaveLayout
{
	FRLWaveLayout(const FRLRoundDefinition& Round, int32 WaveIndex, bool bLinear);
	int32 ApproachCount;
	bool bApproach;
	bool bAuthoredApproach;
	bool bBankRoom;
	bool bAssault;
	bool bTwins;
	bool bCoverCrossfire;
	bool bChamber;
};

// Borrow resolved configuration for the synchronous spawn pass. Never retain views between waves.
struct FRLWaveDeployment
{
	const FRLWaveLayout& Layout;
	const FRLRoundDefinition& Round;
	const FRLWaveDefinition& Wave;
	TConstArrayView<FRLChamberApproachSpawn> Spawns;
	URLLinearChamberComponent& Chamber;
	URLArenaExperimentComponent& Arena;
	URLArenaExperimentDataAsset* Experiment;
	int32 RoundIndex;
	int32 WaveIndex;
	int32 Count;
	bool bLinear;
};

enum class ERLDeploymentResult : uint8 { Ready, NoSpawner, AbortRun };

UCLASS()
class REFLECTIONLAB_API URLWaveComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	void CacheEnemySpawners();
	void StopEnemySpawners();
	void ApplyDifficulty(const FRLDifficultyPhase& DifficultyPhase);
	void ResetWave();
	void SetWave(const FRLWaveDefinition& Wave, int32 Index);
	void Schedule(float Delay);
	void CancelTransition() { PendingStart.Reset(); }
	bool IsPending() const { return PendingStart.IsSet(); }
	bool ConsumeIfReady();
	int32 GetIndex() const { return CurrentIndex; }
	FName GetWaveName() const { return WaveName; }
	FText GetDisplayName() const { return DisplayName; }
	const TArray<TWeakObjectPtr<ARLEnemySpawner>>& GetSpawners() const { return EnemySpawners; }
	ERLDeploymentResult Deploy(const FRLWaveDeployment& Plan, TWeakObjectPtr<ARLEnemyCharacter>& TutorialEnemy);

private:
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<ARLEnemySpawner>> EnemySpawners;
	TOptional<float> PendingStart;
	int32 CurrentIndex = INDEX_NONE;
	FName WaveName = NAME_None;
	FText DisplayName;
};
