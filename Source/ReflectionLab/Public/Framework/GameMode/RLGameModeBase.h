#pragma once

#include "CoreMinimal.h"
#include "Combat/RLExplosionAudio.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Data/RLRunRewardTypes.h"
#include "GameFramework/GameModeBase.h"
#include "RLGameModeBase.generated.h"

enum class ERLChamberEncounter : uint8;
class URLWaveComponent;
class ARLEnemyCharacter;
class ARLExpandingRingAttack;
class URLRunStatsComponent;
class URLRunDefinitionDataAsset;
class URLRunRewardDataAsset;
class URLArenaExperimentDataAsset;
class URLArenaExperimentComponent;
class URLCombatPacingComponent;
class URLChamberExitComponent;
class URLLinearChamberComponent;
struct FRLDifficultyPhase;
struct FRLWaveDefinition;
struct FRLRoundDefinition;

UENUM(BlueprintType)
enum class ERLRunState : uint8
{
	Waiting,
	Countdown,
	PlayingRound,
	RewardSelection,
	Intermission,
	TutorialCompleted,
	RunCompleted,
	GameOver,
	CampaignCleared,
	AwaitingExit,
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FRLRunStateChangedSignature,
	ERLRunState,
	NewState,
	int32,
	RoundIndex);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FRLDifficultyPhaseChangedSignature,
	int32,
	RoundIndex,
	int32,
	PhaseIndex,
	FName,
	PhaseName);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FRLWaveChangedSignature,
	int32,
	RoundIndex,
	int32,
	WaveIndex,
	FName,
	WaveName);

UCLASS()
class REFLECTIONLAB_API ARLGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARLGameModeBase();

	UPROPERTY(EditDefaultsOnly, Category="VERA")
	TObjectPtr<class UDataTable> CampaignDialogue;

	UPROPERTY(EditDefaultsOnly, Category="VERA")
	TObjectPtr<UDataTable> DeathCountDialogue;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Presentation")
	TObjectPtr<class UMaterialInterface> ImpactMarkMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Presentation")
	TObjectPtr<class UMaterialInterface> ShockwaveMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Presentation")
	TObjectPtr<class UMaterialInterface> ControlDischargeMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Presentation")
	TObjectPtr<class USoundBase> RallyPulseSound;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Presentation")
	FRLExplosionAudio ExplosionAudio;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Presentation")
	TObjectPtr<class UMaterialInterface> RallyFocusMaterial;

	ARLEnemyCharacter* GetChamberBoss() const;
	bool CanAimParry() const;
	bool TryStrikeChamberBoss(APawn* Player, FHitResult& OutHit);
	bool IsChamberBossExposed() const;
	FBox2D GetCampaignProjectilePlayArea() const;
	bool IsLinearCampaign() const;
#if WITH_EDITOR
	bool CanDebugWave() const;
	bool CanDebugStagger() const;
	void DebugWave(bool bClear);
	void DebugStaggerBoss();
#endif
	bool IsAwaitingChamberEntry() const { return bAwaitingChamberEntry; }
	bool TryGetExitGuideTarget(const FVector& PlayerLocation, FVector& OutTarget) const;
	// Called by the one-way exit after a valid outward crossing.
	void EnterNextChamber();
	URLArenaExperimentDataAsset* GetCurrentArenaExperiment() const;
	FText GetArenaExperimentStatus() const;
	virtual void InitGame(
		const FString& MapName,
		const FString& Options,
		FString& ErrorMessage) override;
#if WITH_EDITOR
	void StartRoomPreview();
#endif

	UFUNCTION(BlueprintCallable, Category = "Run")
	void StartRun();

	UFUNCTION(BlueprintCallable, Category = "Run")
	void StopRun();

	UFUNCTION(BlueprintCallable, Category = "Run")
	void RestartRun();

	UFUNCTION(BlueprintCallable, Category = "Run")
	void ReturnToMainMenu();

	UFUNCTION(BlueprintCallable, Category = "Run")
	void StartMainGame();

	UFUNCTION(BlueprintCallable, Category = "Run")
	void ContinueInEndlessMode();

	UFUNCTION(BlueprintCallable, Category = "Run")
	void NotifyPlayerDied();

	UFUNCTION(BlueprintPure, Category = "Run")
	ERLRunState GetRunState() const { return RunState; }

	UFUNCTION(BlueprintPure, Category = "Run")
	int32 GetCurrentRoundIndex() const { return CurrentRoundIndex; }

	UFUNCTION(BlueprintPure, Category = "Run")
	int32 GetRoundCount() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	bool IsEndlessRun() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	int32 GetCurrentRoundNumber() const;
	ERLChamberEncounter GetCurrentChamberEncounter() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	bool IsCurrentRoundTutorial() const;

	UFUNCTION(BlueprintCallable, Category = "Run|Tutorial")
	void SetTutorialEnemyMovementLocked(bool bLocked);

	UFUNCTION(BlueprintPure, Category = "Run|Tutorial")
	bool IsTutorialEnemyMovementLocked() const
	{
		return bTutorialEnemyMovementLocked;
	}

	UFUNCTION(BlueprintCallable, Category = "Run|Tutorial")
	bool RequestTutorialProjectile(ERLProjectileBehavior ProjectileBehavior);
	bool FireTutorialBomb(class ARLFixedTurret& Turret);

	ARLExpandingRingAttack* RequestTutorialRingAttack();

	UFUNCTION(BlueprintCallable, Category = "Run|Tutorial")
	void CompleteTutorialCombatIntroduction();
	void BeginTutorialShieldPractice();
	bool IsTutorialEnemyShieldActive() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	int32 GetCurrentPhaseIndex() const { return CurrentPhaseIndex; }

	UFUNCTION(BlueprintPure, Category = "Run")
	int32 GetCurrentPhaseCount() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	float GetRoundElapsedSeconds() const { return RoundElapsedSeconds; }

	UFUNCTION(BlueprintPure, Category = "Run")
	float GetRoundRemainingSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	float GetNextPhaseRemainingSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	float GetIntermissionRemainingSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	float GetCountdownRemainingSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Run")
	FName GetCurrentPhaseName() const { return CurrentPhaseName; }

	UFUNCTION(BlueprintPure, Category = "Run|Wave")
	int32 GetCurrentWaveIndex() const;

	UFUNCTION(BlueprintPure, Category = "Run|Wave")
	int32 GetCurrentWaveCount() const;

	UFUNCTION(BlueprintPure, Category = "Run|Wave")
	FName GetCurrentWaveName() const;
	FText GetCurrentWaveDisplayName() const;

	UFUNCTION(BlueprintPure, Category = "Run|Wave")
	int32 GetRemainingEnemyCount() const;

	UFUNCTION(BlueprintPure, Category = "Run|Results")
	float GetTotalRunElapsedSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Run|Results")
	int32 GetRoundsCleared() const { return RoundsCleared; }

	UFUNCTION(BlueprintPure, Category = "Run|Results")
	int32 GetBestParryCombo() const;

	UFUNCTION(BlueprintPure, Category = "Run|Navigation")
	bool CanReturnToMainMenu() const { return !MainMenuLevelName.IsNone(); }

	UFUNCTION(BlueprintPure, Category = "Run|Rewards")
	bool IsChoosingReward() const { return RunState == ERLRunState::RewardSelection; }

	UFUNCTION(BlueprintPure, Category = "Run|Rewards")
	int32 GetRewardChoiceCount() const { return PendingRewardChoices.Num(); }

	UFUNCTION(BlueprintPure, Category = "Run|Rewards")
	FText GetRewardChoiceTitle(int32 ChoiceIndex) const;

	UFUNCTION(BlueprintPure, Category = "Run|Rewards")
	FText GetRewardChoiceDescription(int32 ChoiceIndex) const;

	TOptional<ERLRunRewardType> GetRewardChoiceType(int32 ChoiceIndex) const;
	const URLRunRewardDataAsset* GetRewardChoiceDefinition(int32 ChoiceIndex) const;

	UFUNCTION(BlueprintCallable, Category = "Run|Rewards")
	bool SelectReward(int32 ChoiceIndex);

	UPROPERTY(BlueprintAssignable, Category = "Run")
	FRLRunStateChangedSignature OnRunStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Run")
	FRLDifficultyPhaseChangedSignature OnDifficultyPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category = "Run|Wave")
	FRLWaveChangedSignature OnWaveChanged;

protected:
	UPROPERTY(VisibleAnywhere, Category="Run|Chamber")
	TObjectPtr<URLLinearChamberComponent> LinearChamber;
	UPROPERTY(EditDefaultsOnly, Category="Run|Chamber")
	TSoftObjectPtr<URLRunDefinitionDataAsset> LinearRunDefinition;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Run|Chamber Travel")
	TObjectPtr<URLChamberExitComponent> ChamberExit;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Run|Combat Pacing")
	TObjectPtr<URLCombatPacingComponent> CombatPacing;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Run|Experiments")
	TObjectPtr<URLArenaExperimentComponent> ArenaExperiment;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run")
	TObjectPtr<URLRunDefinitionDataAsset> RunDefinition;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run")
	bool bAutoStartRun = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run", meta = (ClampMin = "0.05"))
	float RunUpdateInterval = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run", meta = (ClampMin = "0.0"))
	float RoundCountdownDuration = 3.0f;

	// Arena center in world XY coordinates. The player's current height is retained
	// when a new round begins so the destination remains valid on uneven floors.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run|Arena")
	FVector ArenaCenterLocation = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Run|Navigation")
	FName MainMenuLevelName = TEXT("MainMenu");

private:
	UPROPERTY(VisibleAnywhere, Category="VERA")
	TObjectPtr<class URLCampaignVera> CampaignVera;

	UPROPERTY(VisibleAnywhere, Category="Run")
	TObjectPtr<URLRunStatsComponent> RunStats;

	void BeginRoundCountdown(int32 RoundIndex, int32 FirstWaveIndex = 0);
	void ResetPlayerToArenaCenter();
	void FinishRoundCountdown();
	void StartRound(int32 RoundIndex);
	void RetryBoss();
	void StartWaveAndUpdates(int32 WaveIndex);
	FTransform BossEntryTransform = FTransform::Identity;
	float BossEntryHealth = 0.f;
	void UpdateRound();
	void BeginWave(int32 WaveIndex);
	void FinishRound();
	void BeginRewardSelection();
	void BeginIntermission();
	void FinishIntermission();
	void BuildRewardChoices();
	void ApplyDifficultyPhase(const FRLDifficultyPhase& DifficultyPhase, int32 PhaseIndex);
	void ApplyWaveDefinition(const FRLWaveDefinition& WaveDefinition, int32 WaveIndex, int32 RequestedEnemyCount);
	void ClearActiveProjectiles();
	void FadeActiveRingAttacks();
	void CleanupRoundActors(const FRLRoundDefinition& RoundDefinition, bool bForceClear = false);
	void ResetRunRecord();
	void PrepareShortRounds();
	float GetRoundAttackFrequencyMultiplier() const;
	friend class FRLShortRoundsTest;
	friend class FRLTutorialRewardTest;
	friend class URLTutorialFlowComponent;
	bool bTutorialPairDeployed = false;
	bool bShortRoundsPrepared = false;
	bool bEnterFromChamber = false;
	bool bAwaitingChamberEntry = false;
	void AdvanceFromChamber(bool bUsingExit);
	void ContinueCampaignStart(int32 RoundIndex, double Deadline);
	void SetRunState(ERLRunState NewState);
	const FRLRoundDefinition* GetCurrentRoundDefinition() const;
	int32 ResolveStartingRoundIndex() const;
	ARLEnemyCharacter* GetTutorialEnemy() const;
	URLProjectileDefinitionDataAsset* FindTutorialProjectileDefinition(
		ERLProjectileBehavior ProjectileBehavior) const;

	UPROPERTY(VisibleAnywhere, Category="Run")
	TObjectPtr<URLWaveComponent> Waves;

	FTimerHandle RoundUpdateTimerHandle;
	FTimerHandle IntermissionTimerHandle;
	FTimerHandle CountdownTimerHandle;
	ERLRunState RunState = ERLRunState::Waiting;
	int32 CurrentRoundIndex = INDEX_NONE;
#if WITH_EDITOR
	int32 PIEStartingRoundIndex = INDEX_NONE;
	bool RedirectRetiredRoomPreview();
	void SetupRoomPreviewActors();
#endif
	bool IsRoomPreview() const;
	int32 RepeatedRoundCount = 0;
	bool bEndlessModeEntered = false;
	int32 CurrentPhaseIndex = INDEX_NONE;
	float RoundElapsedSeconds = 0.0f;
	float IntermissionEndTimeSeconds = 0.0f;
	float CountdownEndTimeSeconds = 0.0f;
	int32 CountdownStartWave = 0;
#if WITH_EDITOR
	FTransform DebugWaveEntry;
#endif
	int32 RoundsCleared = 0;
	FName CurrentPhaseName = NAME_None;
	bool bWaitingForChamberEntry = false;
	bool bTutorialEnemyMovementLocked = false;
	bool bTutorialOnlyMode = false;
	UPROPERTY(Transient)
	TArray<TObjectPtr<URLRunRewardDataAsset>> PendingRewardChoices;
	TWeakObjectPtr<ARLEnemyCharacter> TutorialEnemy;
};
