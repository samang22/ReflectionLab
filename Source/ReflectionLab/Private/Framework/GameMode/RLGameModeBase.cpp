#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLGameInstance.h"
#include "Framework/RLPlayerSaveGame.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Enemies/RLRobotMinionCharacter.h"
#include "Framework/RLArenaExperimentComponent.h"
#include "Framework/RLWaveDefinitionResolver.h"
#include "Framework/RLCombatPacingComponent.h"
#include "Framework/RLChamberExitComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Data/RLArenaExperimentDataAsset.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Data/RLDifficultyScheduleDataAsset.h"
#include "Data/RLRunDefinitionDataAsset.h"
#include "Data/RLRunRewardDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemySpawner.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"



ARLGameModeBase::ARLGameModeBase()
{
	LinearChamber = CreateDefaultSubobject<URLLinearChamberComponent>(TEXT("LinearChamber"));
	LinearRunDefinition = TSoftObjectPtr<URLRunDefinitionDataAsset>(FSoftObjectPath(
		TEXT("/Game/ReflectionLab/Data/Difficulty/DA_LinearRun.DA_LinearRun")));
	ChamberExit = CreateDefaultSubobject<URLChamberExitComponent>(TEXT("ChamberExit"));
	CombatPacing = CreateDefaultSubobject<URLCombatPacingComponent>(TEXT("CombatPacing"));
	ArenaExperiment = CreateDefaultSubobject<URLArenaExperimentComponent>(TEXT("ArenaExperiment"));
	static ConstructorHelpers::FObjectFinder<URLRunDefinitionDataAsset> RunDefinitionFinder(
		TEXT("/Game/ReflectionLab/Data/Difficulty/DA_DefaultRun.DA_DefaultRun"));
	if (RunDefinitionFinder.Succeeded())
	{
		RunDefinition = RunDefinitionFinder.Object;
	}
}

URLArenaExperimentDataAsset* ARLGameModeBase::GetCurrentArenaExperiment() const
{
	const auto* Round = GetCurrentRoundDefinition();
	return Round && !Round->bIsTutorial && (!Round->EnemyClass || IsLinearCampaign()) ? Round->Experiment.Get() : nullptr;
}

bool ARLGameModeBase::IsLinearCampaign() const
{
	return !bTutorialOnlyMode && RunDefinition && !RunDefinition->Rounds.IsEmpty() &&
		(!RunDefinition->Rounds[0].RoomLevel.IsNull() ||
		 RunDefinition->Rounds[0].ChamberEncounter == ERLChamberEncounter::Training);
}

ARLEnemyCharacter* ARLGameModeBase::GetChamberBoss() const { return LinearChamber->GetBoss(); }

bool ARLGameModeBase::TryStrikeChamberBoss(APawn* Player, FHitResult& OutHit)
{
	return RunState == ERLRunState::PlayingRound &&
		(LinearChamber->TryStrikeExplosiveBoss(Player, &OutHit) || LinearChamber->TryStrikeRallyBoss(Player, OutHit));
}

bool ARLGameModeBase::IsChamberBossExposed() const
{
	return RunState == ERLRunState::PlayingRound &&
		(LinearChamber->IsExplosiveBossExposed() || LinearChamber->IsRallyBossExposed());
}

FBox2D ARLGameModeBase::GetCampaignProjectilePlayArea() const
{
	return IsLinearCampaign() ? LinearChamber->GetProjectilePlayArea() : FBox2D(ForceInit);
}

bool ARLGameModeBase::TryGetExitGuideTarget(const FVector& PlayerLocation, FVector& OutTarget) const
{
	if (bWaitingForChamberEntry)
	{
		const auto* Round = GetCurrentRoundDefinition();
		const int32 NextIndex = CurrentWaveIndex + 1;
		const AActor* Entry = Round && NextIndex < Round->GetChamberApproachCount()
			? LinearChamber->GetApproachRoomEntry(Round->GetChamberApproach(NextIndex))
			: LinearChamber->GetBossRoomEntry();
		if (!Entry) { return false; }
		OutTarget = Entry->GetActorLocation();
		return true;
	}
	if (RunState != ERLRunState::AwaitingExit || !ChamberExit->IsExitOpen())
	{
		return false;
	}
	OutTarget = IsLinearCampaign()
		? LinearChamber->GetExitGuideTarget(PlayerLocation)
		: ChamberExit->GetExitLocation() + FVector(0, 0, 150);
	return true;
}

FText ARLGameModeBase::GetArenaExperimentStatus() const
{
	const auto* Round = GetCurrentRoundDefinition();
	if (Round && Round->bIsTutorial && RunState == ERLRunState::PlayingRound)
	{
		const ARLEnemyCharacter* Enemy = GetTutorialEnemy();
		if (Enemy && Enemy->IsTutorialShieldPracticeActive() && Enemy->RequiresBatHit())
		{
			return NSLOCTEXT("ReflectionLabTutorial", "TutorialBatAttackObjective", "GET CLOSE AND LEFT-CLICK TO HIT WITH YOUR BAT");
		}
	}
	if (IsLinearCampaign() && Round)
	{
		const int32 ApproachCount = Round->GetChamberApproachCount();
		if (ApproachCount > 0 && CurrentWaveIndex < ApproachCount)
		{
			if (bWaitingForChamberEntry)
			{
				return CurrentWaveIndex + 1 == ApproachCount
					? NSLOCTEXT("ReflectionLab", "ChamberBossEntryOpen", "ENTER THE BOSS ROOM")
					: NSLOCTEXT("ReflectionLab", "LeaveLinearChamber", "EXIT UNLOCKED");
			}
			if (bWaveTransitionPending)
			{
				return NSLOCTEXT("ReflectionLab", "ChamberMirrorDeployment", "REFLECTION WALLS DEPLOYING");
			}
			const auto& Approach = Round->GetChamberApproach(FMath::Max(0, CurrentWaveIndex));
			if (Approach.bEnabled) { return Approach.Briefing; }
			if (Round->ChamberEncounter != ERLChamberEncounter::Cover) { return FText::GetEmpty(); }
		}
		switch (Round->ChamberEncounter)
		{
		case ERLChamberEncounter::Explosion:
			if (LinearChamber->IsExplosiveBossExposed())
			{
				return NSLOCTEXT("ReflectionLab", "ExplosiveChamberExposed", "CORE EXPOSED  /  GET CLOSE AND SWING");
			}
			return NSLOCTEXT("ReflectionLab", "ExplosiveChamber", "EXPLOSION  /  PARRY THE BLUE-LANE BOMBS");
		case ERLChamberEncounter::Rhythm:
			return NSLOCTEXT("ReflectionLab", "RhythmChamber", "RHYTHM  /  PARRY BLUE LANES, ROLL THROUGH RED");
		case ERLChamberEncounter::Cover:
			return NSLOCTEXT("ReflectionLab", "CrossfireChamber", "CROSSFIRE  /  USE COVER, RETURN FIRE");
		case ERLChamberEncounter::FinalBoss:
			return NSLOCTEXT("ReflectionLab", "FinalChamber", "FINAL TEST  /  DODGE THE BEAM AND RETURN TURRET FIRE");
		case ERLChamberEncounter::OverloadRally:
			return LinearChamber->GetRallyBossStatus();
		case ERLChamberEncounter::CrossReturnTwins:
			return NSLOCTEXT("ReflectionLab", "TwinCrossReturn", "TWIN CORES  /  RETURN EACH SHOT TO THE OTHER CORE");
		default:
			break;
		}
	}
	return ArenaExperiment ? ArenaExperiment->GetStatusText() : FText::GetEmpty();
}

void ARLGameModeBase::InitGame(
	const FString& MapName,
	const FString& Options,
	FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const FString RunMode = UGameplayStatics::ParseOption(Options, TEXT("RunMode"));
	bTutorialOnlyMode = RunMode.Equals(TEXT("Tutorial"), ESearchCase::IgnoreCase);
	if (!bTutorialOnlyMode && !LinearRunDefinition.IsNull())
	{
		if (auto* Campaign = LinearRunDefinition.LoadSynchronous()) { RunDefinition = Campaign; }
	}
}

void ARLGameModeBase::BeginPlay()
{
	Super::BeginPlay();
#if WITH_EDITOR
	if (RedirectRetiredRoomPreview()) { return; }
#endif
	ChamberExit->OnExitReached.AddUObject(this, &ThisClass::EnterNextChamber);
	CacheEnemySpawners();

	if (bAutoStartRun && !IsRoomPreview())
	{
		CountdownTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartRun);
	}
}

void ARLGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RunState == ERLRunState::PlayingRound) { SaveRoundStats(); }
	Super::EndPlay(EndPlayReason);
}

void ARLGameModeBase::StartRun()
{
	bAwaitingChamberEntry = false;
	LinearChamber->ClearEncounter();
	bEnterFromChamber = false;
	ChamberExit->CloseExit();
	PrepareShortRounds();
	if (!RunDefinition || RunDefinition->Rounds.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RunDefinition is not assigned or contains no rounds."));
		return;
	}

	GetWorldTimerManager().ClearTimer(RoundUpdateTimerHandle);
	GetWorldTimerManager().ClearTimer(IntermissionTimerHandle);
	GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
	PendingRewardChoices.Reset();
	ResetRunRecord();
	RepeatedRoundCount = 0;
	bEndlessModeEntered = false;
	BindPlayerStats();
	if (ARLPlayerCharacter* PlayerCharacter = Cast<ARLPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (URLRunRewardComponent* Rewards = PlayerCharacter->GetRunRewardComponent())
		{
			Rewards->ResetRunRewards();
		}
	}
	const int32 StartingRoundIndex = ResolveStartingRoundIndex();
	if (!RunDefinition->Rounds.IsValidIndex(StartingRoundIndex))
	{
		UE_LOG(LogTemp, Error, TEXT("RunDefinition has no valid starting round."));
		return;
	}
	if (const FRLRoundDefinition* FirstRound = &RunDefinition->Rounds[StartingRoundIndex])
	{
		CleanupRoundActors(*FirstRound);
	}
	if (IsLinearCampaign())
	{
		ContinueCampaignStart(StartingRoundIndex, GetWorld()->GetRealTimeSeconds() + 20.0);
		return;
	}
	BeginRoundCountdown(StartingRoundIndex);
}

void ARLGameModeBase::ContinueCampaignStart(int32 RoundIndex, double Deadline)
{
	const ERLCampaignRoomLoad Result = LinearChamber->LoadRooms(RunDefinition->Rounds);
	if (Result == ERLCampaignRoomLoad::Ready)
	{
		BeginRoundCountdown(RoundIndex);
		return;
	}
	if (Result == ERLCampaignRoomLoad::Loading && GetWorld()->GetRealTimeSeconds() < Deadline)
	{
		GetWorldTimerManager().SetTimer(CountdownTimerHandle,
			FTimerDelegate::CreateUObject(this, &ThisClass::ContinueCampaignStart, RoundIndex, Deadline),
			0.05f, false);
		return;
	}
	UE_LOG(LogTemp, Error, TEXT("Campaign startup could not finish loading the room levels."));
	StopRun();
}

void ARLGameModeBase::PrepareShortRounds()
{
	if (!RunDefinition || bShortRoundsPrepared)
	{
		return;
	}

	// Legacy assets are converted on a private copy; migrated assets already contain displayed rounds.
	RunDefinition = DuplicateObject<URLRunDefinitionDataAsset>(RunDefinition, this);
	if (!RunDefinition->MigrateLegacyRoundLayout()) { return; }
	bShortRoundsPrepared = true;
	UE_LOG(LogTemp, Display, TEXT("Prepared short rounds: %d rounds including tutorial."),
		RunDefinition->Rounds.Num());
}

void ARLGameModeBase::StopRun()
{
	bAwaitingChamberEntry = false;
	LinearChamber->ResetMirrorDeployment();
	if (const FRLRoundDefinition* Round = GetCurrentRoundDefinition()) { CleanupRoundActors(*Round); }
	else { LinearChamber->ClearEncounter(); }
	LinearChamber->ResetRoomCamera();
	bEnterFromChamber = false;
	ChamberExit->CloseExit();
	GetWorldTimerManager().ClearTimer(RoundUpdateTimerHandle);
	GetWorldTimerManager().ClearTimer(IntermissionTimerHandle);
	GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
	StopEnemySpawners();
	SetTutorialEnemyMovementLocked(false);
	CurrentRoundIndex = INDEX_NONE;
	CurrentPhaseIndex = INDEX_NONE;
	CurrentWaveIndex = INDEX_NONE;
	RoundElapsedSeconds = 0.0f;
	IntermissionEndTimeSeconds = 0.0f;
	CountdownEndTimeSeconds = 0.0f;
	CurrentPhaseName = NAME_None;
	CurrentWaveName = NAME_None;
	PendingRewardChoices.Reset();
	bWaveTransitionPending = false;
	NextWaveStartTimeSeconds = 0.0f;
	SetRunState(ERLRunState::Waiting);
}

void ARLGameModeBase::RestartRun()
{
	if (!GetWorld())
	{
		return;
	}

	const FName CurrentLevelName(*UGameplayStatics::GetCurrentLevelName(this, true));
	if (CurrentLevelName.IsNone())
	{
		UE_LOG(LogTemp, Error, TEXT("Cannot restart run: current level name is invalid."));
		return;
	}

	// Preserve the selected mode when restarting the map.
	UGameplayStatics::OpenLevel(this, CurrentLevelName, true,
		bTutorialOnlyMode ? TEXT("RunMode=Tutorial") : TEXT("RunMode=Main"));
}

void ARLGameModeBase::ReturnToMainMenu()
{
	if (MainMenuLevelName.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("Cannot return to main menu: MainMenuLevelName is not configured."));
		return;
	}

	UGameplayStatics::OpenLevel(this, MainMenuLevelName);
}

void ARLGameModeBase::StartMainGame()
{
	if (!GetWorld())
	{
		return;
	}

	const FName CurrentLevelName(*UGameplayStatics::GetCurrentLevelName(this, true));
	if (!CurrentLevelName.IsNone())
	{
		UGameplayStatics::OpenLevel(this, CurrentLevelName, true, TEXT("RunMode=Main"));
	}
}

void ARLGameModeBase::NotifyPlayerDied()
{
	if (RunState != ERLRunState::PlayingRound)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(RoundUpdateTimerHandle);
	GetWorldTimerManager().ClearTimer(IntermissionTimerHandle);
	GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
	StopEnemySpawners();
	if (const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition())
	{
		if (IsLinearCampaign() && !RoundDefinition->bIsTutorial &&
			CurrentWaveIndex == RoundDefinition->GetChamberApproachCount())
		{
			if (auto* Instance = Cast<URLGameInstance>(GetGameInstance()))
			{
				++Instance->GetPlayerRecord()->BossDeaths.FindOrAdd(GetCurrentRoundNumber());
			}
		}
		CleanupRoundActors(*RoundDefinition);
	}
	SetRunState(ERLRunState::GameOver);
}

float ARLGameModeBase::GetRoundRemainingSeconds() const
{
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	return RoundDefinition
		? FMath::Max(0.0f, RoundDefinition->DurationSeconds - RoundElapsedSeconds)
		: 0.0f;
}

float ARLGameModeBase::GetTotalRunElapsedSeconds() const
{
	if (!GetWorld() || RunStartTimeSeconds < 0.0f)
	{
		return 0.0f;
	}

	const float EndTime = RunEndTimeSeconds > 0.0f
		? RunEndTimeSeconds
		: GetWorld()->GetTimeSeconds();
	return FMath::Max(0.0f, EndTime - RunStartTimeSeconds);
}

int32 ARLGameModeBase::GetRoundCount() const
{
	if (!RunDefinition)
	{
		return 0;
	}

	int32 RoundCount = 0;
	for (const FRLRoundDefinition& RoundDefinition : RunDefinition->Rounds)
	{
		if (IsLinearCampaign() || !RoundDefinition.bIsTutorial)
		{
			++RoundCount;
		}
	}
	return RoundCount;
}

bool ARLGameModeBase::IsEndlessRun() const
{
	return RunDefinition && RunDefinition->bRepeatFinalRound && bEndlessModeEntered && !bTutorialOnlyMode;
}

void ARLGameModeBase::ContinueInEndlessMode()
{
	if (RunState != ERLRunState::CampaignCleared || !RunDefinition ||
		!RunDefinition->bRepeatFinalRound || bTutorialOnlyMode ||
		CurrentRoundIndex != RunDefinition->Rounds.Num() - 1 || IsCurrentRoundTutorial())
	{
		return;
	}
	bEndlessModeEntered = true;
	// Preserve upgrades and award the final campaign round's card before round 11.
	BeginRewardSelection();
}

float ARLGameModeBase::GetRoundAttackFrequencyMultiplier() const
{
	if (!RunDefinition || IsCurrentRoundTutorial()) { return 1.0f; }
	const float Growth = FMath::IsFinite(RunDefinition->AttackFrequencyGrowthPerRound)
		? FMath::Clamp(RunDefinition->AttackFrequencyGrowthPerRound, 1.0f, 2.0f) : 1.0f;
	const float Maximum = FMath::IsFinite(RunDefinition->MaxAttackFrequencyMultiplier)
		? FMath::Clamp(RunDefinition->MaxAttackFrequencyMultiplier, 1.0f, 100.0f) : 1.0f;
	// Clamp in logarithmic space before exponentiation to avoid overflow in long runs.
	const double Steps = FMath::Max(0, GetCurrentRoundNumber() - 1);
	return static_cast<float>(FMath::Exp(FMath::Min(
		Steps * FMath::Loge(static_cast<double>(Growth)),
		FMath::Loge(static_cast<double>(Maximum)))));
}

int32 ARLGameModeBase::GetCurrentRoundNumber() const
{
	if (!RunDefinition || !RunDefinition->Rounds.IsValidIndex(CurrentRoundIndex))
	{
		return 0;
	}

	int32 RoundNumber = 0;
	for (int32 Index = 0; Index <= CurrentRoundIndex; ++Index)
	{
		if (IsLinearCampaign() || !RunDefinition->Rounds[Index].bIsTutorial)
		{
			++RoundNumber;
		}
	}
	return RoundNumber + RepeatedRoundCount;
}

bool ARLGameModeBase::IsCurrentRoundTutorial() const
{
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	return RoundDefinition && RoundDefinition->bIsTutorial;
}

void ARLGameModeBase::SetTutorialEnemyMovementLocked(bool bLocked)
{
	if (bTutorialEnemyMovementLocked == bLocked)
	{
		return;
	}

	bTutorialEnemyMovementLocked = bLocked;
	if (!GetWorld())
	{
		return;
	}

	for (TActorIterator<ARLEnemyCharacter> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		if (Iterator->IsPoolActive())
		{
			Iterator->SetTutorialMovementLocked(bTutorialEnemyMovementLocked);
		}
	}

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Tutorial enemy movement lock: %s."),
		bTutorialEnemyMovementLocked ? TEXT("enabled") : TEXT("disabled"));
}

int32 ARLGameModeBase::GetCurrentPhaseCount() const
{
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	return RoundDefinition && RoundDefinition->DifficultySchedule
		? RoundDefinition->DifficultySchedule->Phases.Num()
		: 0;
}

int32 ARLGameModeBase::GetCurrentWaveCount() const
{
	const auto* CurrentRound = GetCurrentRoundDefinition();
	if (IsLinearCampaign() && CurrentRound && CurrentRound->GetChamberApproachCount() > 0)
	{
		return CurrentRound->GetChamberApproachCount() + 1;
	}
	if (IsCurrentRoundTutorial() || (CurrentRound && CurrentRound->bSingleWave))
	{
		return 1;
	}

	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	return RoundDefinition && RoundDefinition->DifficultySchedule
		? RoundDefinition->DifficultySchedule->Waves.Num()
		: 0;
}

int32 ARLGameModeBase::GetRemainingEnemyCount() const
{
	if (!GetWorld())
	{
		return 0;
	}

	int32 ActiveEnemyCount = 0;
	for (TActorIterator<ARLEnemyCharacter> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		if (Iterator->IsPoolActive())
		{
			++ActiveEnemyCount;
		}
	}
	return ActiveEnemyCount;
}

float ARLGameModeBase::GetNextPhaseRemainingSeconds() const
{
	if (RunState != ERLRunState::PlayingRound)
	{
		return -1.0f;
	}

	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	const URLDifficultyScheduleDataAsset* Schedule = RoundDefinition
		? RoundDefinition->DifficultySchedule
		: nullptr;
	if (!Schedule)
	{
		return -1.0f;
	}

	const int32 NextPhaseIndex = CurrentPhaseIndex == INDEX_NONE
		? 0
		: CurrentPhaseIndex + 1;
	if (!Schedule->Phases.IsValidIndex(NextPhaseIndex))
	{
		return -1.0f;
	}

	return FMath::Max(
		0.0f,
		Schedule->Phases[NextPhaseIndex].StartTimeSeconds - RoundElapsedSeconds);
}

float ARLGameModeBase::GetIntermissionRemainingSeconds() const
{
	return RunState == ERLRunState::Intermission && GetWorld()
		? FMath::Max(0.0f, IntermissionEndTimeSeconds - GetWorld()->GetTimeSeconds())
		: 0.0f;
}

float ARLGameModeBase::GetCountdownRemainingSeconds() const
{
	return RunState == ERLRunState::Countdown && GetWorld()
		? FMath::Max(0.0f, CountdownEndTimeSeconds - GetWorld()->GetTimeSeconds())
		: 0.0f;
}

void ARLGameModeBase::BeginRoundCountdown(int32 RoundIndex)
{
	if (!RunDefinition || !RunDefinition->Rounds.IsValidIndex(RoundIndex) || !GetWorld())
	{
		SetRunState(ERLRunState::RunCompleted);
		return;
	}

	CacheEnemySpawners();
	StopEnemySpawners();
	CurrentRoundIndex = RoundIndex;
	if (IsLinearCampaign())
	{
		const FRLRoundDefinition& Round = RunDefinition->Rounds[RoundIndex];
		if (!LinearChamber->PrepareRoom(RoundIndex, bEnterFromChamber) ||
			(Round.GetChamberApproachCount() > 0 && !LinearChamber->PrepareApproachRoom(Round)))
		{
			UE_LOG(LogTemp, Error, TEXT("Campaign entry could not activate round %d."), RoundIndex + 1);
			StopRun();
			return;
		}
		if (!bEnterFromChamber) { ResetPlayerToArenaCenter(); }
		bEnterFromChamber = false;
	}
	else { ResetPlayerToArenaCenter(); }
	SetTutorialEnemyMovementLocked(RunDefinition->Rounds[RoundIndex].bIsTutorial);
	CurrentPhaseIndex = INDEX_NONE;
	CurrentPhaseName = NAME_None;
	CurrentWaveIndex = INDEX_NONE;
	CurrentWaveName = NAME_None;
	bWaveTransitionPending = false;
	NextWaveStartTimeSeconds = 0.0f;
	RoundElapsedSeconds = 0.0f;
	IntermissionEndTimeSeconds = 0.0f;
	const float CountdownDuration = FMath::Max(0.0f, RoundCountdownDuration);
	CountdownEndTimeSeconds = GetWorld()->GetTimeSeconds() + CountdownDuration;
	if (IsLinearCampaign() && RunDefinition->Rounds[RoundIndex].GetChamberApproachCount() == 0)
	{
		LinearChamber->BeginMirrorDeployment(CountdownDuration);
	}
	SetRunState(ERLRunState::Countdown);

	if (CountdownDuration <= KINDA_SMALL_NUMBER)
	{
		FinishRoundCountdown();
		return;
	}

	GetWorldTimerManager().SetTimer(
		CountdownTimerHandle,
		this,
		&ThisClass::FinishRoundCountdown,
		CountdownDuration,
		false);
}

void ARLGameModeBase::ResetPlayerToArenaCenter()
{
	ARLPlayerCharacter* PlayerCharacter = Cast<ARLPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!PlayerCharacter)
	{
		return;
	}

	const FRLRoundDefinition* Round = GetCurrentRoundDefinition();
	const bool bUseApproach = Round && Round->GetChamberApproachCount() > 0;
	FVector TargetLocation = IsLinearCampaign()
		? LinearChamber->GetSpawnTransform(bUseApproach ? Round->ChamberApproach.GetRoomTag(TEXT("PlayerSpawn")) : FName(TEXT("PlayerSpawnPoint"))).GetLocation()
		: ArenaCenterLocation;
	if (bEnterFromChamber && RunDefinition)
	{
		const FVector2D Offset = RunDefinition->ChamberTravel.EntryOffset;
		TargetLocation += FVector(Offset.X, Offset.Y, 0);
	}
	if (!IsLinearCampaign()) { TargetLocation.Z = PlayerCharacter->GetActorLocation().Z; }
	PlayerCharacter->GetDodgeRollComponent()->StopRoll();
	const bool bMoved = PlayerCharacter->TeleportTo(
		TargetLocation,
		PlayerCharacter->GetActorRotation(),
		false,
		false);
	if (!bMoved)
	{
		const AActor* Anchor = IsLinearCampaign()
			? LinearChamber->FindRoomMarker(bUseApproach ? Round->ChamberApproach.GetRoomTag(TEXT("Bounds")) : FName(TEXT("RoomRoot")))
			: nullptr;
		FVector Fallback = Anchor ? Anchor->GetActorLocation() : ArenaCenterLocation;
		Fallback.Z = PlayerCharacter->GetActorLocation().Z;
		PlayerCharacter->TeleportTo(Fallback, PlayerCharacter->GetActorRotation(), false, false);
		UE_LOG(LogTemp, Warning, TEXT("Chamber entry is obstructed; attempted arena-center fallback."));
	}
	bEnterFromChamber = false;

	if (UCharacterMovementComponent* MovementComponent = PlayerCharacter->GetCharacterMovement())
	{
		MovementComponent->StopMovementImmediately();
	}
}

void ARLGameModeBase::FinishRoundCountdown()
{
	GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
	CountdownEndTimeSeconds = 0.0f;
	StartRound(CurrentRoundIndex);
}

void ARLGameModeBase::StartRound(int32 RoundIndex)
{
	if (!RunDefinition || !RunDefinition->Rounds.IsValidIndex(RoundIndex) || !GetWorld())
	{
		SetRunState(ERLRunState::RunCompleted);
		return;
	}

	CacheEnemySpawners();
	CurrentRoundIndex = RoundIndex;
	SetTutorialEnemyMovementLocked(RunDefinition->Rounds[RoundIndex].bIsTutorial);
	CurrentPhaseIndex = INDEX_NONE;
	CurrentPhaseName = NAME_None;
	CurrentWaveIndex = INDEX_NONE;
	CurrentWaveName = NAME_None;
	TutorialEnemy.Reset();
	bWaveTransitionPending = false;
	bWaitingForChamberEntry = false;
	NextWaveStartTimeSeconds = 0.0f;
	RoundElapsedSeconds = 0.0f;
	IntermissionEndTimeSeconds = 0.0f;
	CountdownEndTimeSeconds = 0.0f;
	RoundStartTimeSeconds = GetWorld()->GetTimeSeconds();
	BindPlayerStats();
	if (IsLinearCampaign())
	{
		LinearChamber->MarkActive(RunDefinition->Rounds[RoundIndex].GetChamberApproachCount() == 0);
	}
	SetRunState(ERLRunState::PlayingRound);
	BeginWave(0);
	if (RunState != ERLRunState::PlayingRound) { return; }

	GetWorldTimerManager().SetTimer(
		RoundUpdateTimerHandle,
		this,
		&ThisClass::UpdateRound,
		FMath::Max(0.05f, RunUpdateInterval),
		true);
}

void ARLGameModeBase::UpdateRound()
{
	if (RunState != ERLRunState::PlayingRound || !GetWorld())
	{
		return;
	}

	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	if (!RoundDefinition)
	{
		FinishRound();
		return;
	}

	RoundElapsedSeconds = FMath::Max(
		0.0f,
		GetWorld()->GetTimeSeconds() - RoundStartTimeSeconds);

	const URLDifficultyScheduleDataAsset* Schedule = RoundDefinition->DifficultySchedule;
	if (!Schedule || Schedule->Waves.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("Current round has no wave definitions."));
		FinishRound();
		return;
	}

	const int32 ApproachCount = IsLinearCampaign() ? RoundDefinition->GetChamberApproachCount() : 0;
	if (bWaitingForChamberEntry)
	{
		const int32 NextIndex = CurrentWaveIndex + 1;
		const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		if (NextIndex < ApproachCount)
		{
			if (LinearChamber->TryEnterApproachRoom(*RoundDefinition, NextIndex, Player))
			{
				bWaitingForChamberEntry = false;
				if (LinearChamber->PrepareApproachRoom(*RoundDefinition, NextIndex)) { BeginWave(NextIndex); }
				else { StopRun(); }
			}
		}
		else if (LinearChamber->TryEnterBossRoom(Player))
		{
			bWaitingForChamberEntry = false;
			if (LinearChamber->HasDeployableMirrors())
			{
				constexpr float MirrorIntroSeconds = 1.2f;
				LinearChamber->BeginMirrorDeployment(MirrorIntroSeconds);
				NextWaveStartTimeSeconds = GetWorld()->GetTimeSeconds() + MirrorIntroSeconds;
				bWaveTransitionPending = true;
			}
			else { BeginWave(NextIndex); }
		}
		return;
	}

	if (bWaveTransitionPending)
	{
		if (GetWorld()->GetTimeSeconds() >= NextWaveStartTimeSeconds)
		{
			bWaveTransitionPending = false;
			NextWaveStartTimeSeconds = 0.0f;
			BeginWave(CurrentWaveIndex + 1);
		}
		return;
	}

	if (GetRemainingEnemyCount() > 0)
	{
		return;
	}

	if (CurrentWaveIndex >= 0 && CurrentWaveIndex < ApproachCount)
	{
		const auto& Approach = RoundDefinition->GetChamberApproach(CurrentWaveIndex);
		if (LinearChamber->HasIntactApproachBarrier(Approach)) { return; }
		LinearChamber->SetApproachCombatEnabled(Approach, false);
		LinearChamber->OpenApproachRoute(Approach, CurrentWaveIndex + 1 == ApproachCount);
		ClearActiveProjectiles();
		FadeActiveRingAttacks();
		CombatPacing->ResetPacing();
		bWaitingForChamberEntry = true;
		return;
	}

	ClearActiveProjectiles();
	if (RoundDefinition->bIsTutorial)
	{
		FinishRound();
		return;
	}

	if (ApproachCount > 0 || RoundDefinition->bSingleWave ||
		CurrentWaveIndex + 1 >= Schedule->Waves.Num())
	{
		FinishRound();
		return;
	}

	const FRLWaveDefinition& CompletedWave = Schedule->Waves[CurrentWaveIndex];
	bWaveTransitionPending = true;
	NextWaveStartTimeSeconds = GetWorld()->GetTimeSeconds() +
		FMath::Max(0.0f, CompletedWave.NextWaveDelaySeconds);
}

void ARLGameModeBase::BeginWave(int32 WaveIndex)
{
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	const int32 ApproachCount = IsLinearCampaign() && RoundDefinition ? RoundDefinition->GetChamberApproachCount() : 0;
	const bool bHasApproach = ApproachCount > 0;
	const bool bApproach = WaveIndex < ApproachCount;
	const int32 ScheduleWaveIndex = bHasApproach ? 0 : WaveIndex;
	const URLDifficultyScheduleDataAsset* Schedule = RoundDefinition
		? RoundDefinition->DifficultySchedule
		: nullptr;
	if (!Schedule || !Schedule->Waves.IsValidIndex(ScheduleWaveIndex))
	{
		FinishRound();
		return;
	}

	URLArenaExperimentDataAsset* Experiment = bApproach ? nullptr : GetCurrentArenaExperiment();
	ArenaExperiment->Configure(Experiment, IsLinearCampaign() ? LinearChamber->GetActiveLevel() : nullptr);
	if (!ArenaExperiment->HasActiveExperiment()) { Experiment = nullptr; }
	const FRLChamberApproachDefinition& Approach = RoundDefinition->GetChamberApproach(bApproach ? WaveIndex : 0);
	const bool bAuthoredApproach = bApproach && Approach.bEnabled;
	FRLWaveDefinition WaveDefinition = bAuthoredApproach ? Approach.Wave : RLWaveDefinitionResolver::Resolve(
		Schedule->Waves[ScheduleWaveIndex], *RoundDefinition, GetRoundAttackFrequencyMultiplier(), Experiment);
	TArray<FRLChamberApproachSpawn> ApproachSpawns;
	if (bApproach)
	{
		if (!LinearChamber->GatherApproachSpawns(Approach, ApproachSpawns))
		{
			StopRun();
			return;
		}
		WaveDefinition.EnemyCount = ApproachSpawns.Num();
	}
	else if (bHasApproach)
	{
		WaveDefinition.WaveName = RoundDefinition->RoundName;
		WaveDefinition.DisplayName = RoundDefinition->DisplayName;
	}

	const auto Encounter = RoundDefinition->ChamberEncounter;
	const bool bTwins = !bApproach && IsLinearCampaign() && Encounter == ERLChamberEncounter::CrossReturnTwins;
	const bool bCoverCrossfire = bHasApproach && Encounter == ERLChamberEncounter::Cover;
	if (bCoverCrossfire && !bApproach) { WaveDefinition.EnemyCount = 1; }
	if (bTwins) { WaveDefinition.EnemyCount = 2; }
	if (bHasApproach && !bApproach) { LinearChamber->MarkActive(); }

	const bool bTutorialRound = RoundDefinition->bIsTutorial;
	const bool bChamber = IsLinearCampaign() && !bTutorialRound;
	const int32 RequestedEnemyCount = bApproach ? WaveDefinition.EnemyCount :
		(bTutorialRound ? 1 : FMath::Max(1, WaveDefinition.EnemyCount));
	ApplyWaveDefinition(WaveDefinition, WaveIndex, RequestedEnemyCount);
	TArray<ARLEnemySpawner*> ValidSpawners;
	for (const TWeakObjectPtr<ARLEnemySpawner>& SpawnerPtr : EnemySpawners)
	{
		if (ARLEnemySpawner* Spawner = SpawnerPtr.Get())
		{
			Spawner->ConfigureWave(WaveDefinition);
			Spawner->SetRoundEnemyClass(!bApproach && !RoundDefinition->bIsTutorial
				? RoundDefinition->EnemyClass : TSubclassOf<ARLEnemyCharacter>());
			ValidSpawners.Add(Spawner);
		}
	}

	if (RequestedEnemyCount > 0 && ValidSpawners.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("Cannot begin wave: no enemy spawners are available."));
		if (bHasApproach) { StopRun(); }
		return;
	}

	int32 SpawnedEnemyCount = 0;
	ARLCrossReturnBoss* LeftTwin = nullptr;
	ARLCrossReturnBoss* RightTwinBoss = nullptr;
	TArray<ARLEnemyCharacter*, TInlineAllocator<4>> ApproachEnemies;
	for (int32 EnemyIndex = 0; EnemyIndex < RequestedEnemyCount; ++EnemyIndex)
	{
		const bool bSpecialEnemy = bApproach && ApproachSpawns[EnemyIndex].bUsesSpecialClass;
		bool bSpawned = false;
		for (int32 Attempt = 0; Attempt < ValidSpawners.Num(); ++Attempt)
		{
			const int32 SpawnerIndex = (EnemyIndex + Attempt) % ValidSpawners.Num();
			if (bApproach)
			{
				ValidSpawners[SpawnerIndex]->SetNextSpawnTransform(ApproachSpawns[EnemyIndex].Transform);
			}
			else if (IsLinearCampaign())
			{
				const bool bBoss = bTutorialRound || EnemyIndex == RequestedEnemyCount - 1;
				const FName SpawnTag = bTwins ? (EnemyIndex == 0 ? TEXT("BossSpawnPoint") : TEXT("TwinRightSpawn"))
					: bBoss ? TEXT("BossSpawnPoint") : TEXT("EnemySpawnPoint");
				const int32 MarkerIndex = bBoss || bTwins ? 0 : EnemyIndex;
				ValidSpawners[SpawnerIndex]->SetNextSpawnTransform(
					LinearChamber->GetSpawnTransform(SpawnTag, MarkerIndex));
			}
			else if (Experiment && (Experiment->Type == ERLArenaExperimentType::Crossfire ||
				Experiment->Type == ERLArenaExperimentType::MirrorArena ||
				(Experiment->Type == ERLArenaExperimentType::AccelerationField && Experiment->Acceleration.bEnableReturnBarriers)))
			{
				FTransform ExperimentSpawn;
				if (!ArenaExperiment->FindTeamSpawn(EnemyIndex, RequestedEnemyCount, ExperimentSpawn)) { continue; }
				ValidSpawners[SpawnerIndex]->SetNextSpawnTransform(ExperimentSpawn);
			}
			const bool bSupportSpawn = Experiment && Experiment->Type == ERLArenaExperimentType::SupportNetwork && EnemyIndex == 0;
			if (bSupportSpawn) { ValidSpawners[SpawnerIndex]->SetRoundEnemyClass(Experiment->Support.SupportEnemyClass); }
			if (bSpecialEnemy) { ValidSpawners[SpawnerIndex]->SetRoundEnemyClass(Approach.SpecialEnemyClass); }
			ARLEnemyCharacter* SpawnedEnemy = ValidSpawners[SpawnerIndex]->SpawnEnemy();
			if (bSupportSpawn || bSpecialEnemy) { ValidSpawners[SpawnerIndex]->SetRoundEnemyClass(nullptr); }
			if (SpawnedEnemy)
			{
				if (Experiment) { ArenaExperiment->RegisterEnemy(SpawnedEnemy, EnemyIndex); }
				++SpawnedEnemyCount;
				if (bAuthoredApproach) { ApproachEnemies.Add(SpawnedEnemy); }
				if (bAuthoredApproach && Encounter == ERLChamberEncounter::Mirror)
				{
					SpawnedEnemy->FindComponentByClass<URLEnemyMovementComponent>()->EnablePracticeStrafe();
				}
				if (bSpecialEnemy)
				{
					if (auto* Minion = Cast<ARLRobotMinionCharacter>(SpawnedEnemy)) { Minion->StartWithPracticeLaser(); }
				}
				if (!bAuthoredApproach && !bTutorialRound && (bApproach || !RoundDefinition->EnemyClass) && RoundDefinition->bOverrideEnemyHealth)
				{
					SpawnedEnemy->FindComponentByClass<URLHealthComponent>()->InitializeHealth(
						RoundDefinition->EnemyHealth.GetHealthForSpawn(EnemyIndex, RequestedEnemyCount));
				}
				if (bTutorialRound)
				{
					TutorialEnemy = SpawnedEnemy;
					SpawnedEnemy->SetTutorialCombatControlled(true);
					SpawnedEnemy->SetTutorialInvulnerable(true);
				}
				if (bTwins)
				{
					(EnemyIndex == 0 ? LeftTwin : RightTwinBoss) = Cast<ARLCrossReturnBoss>(SpawnedEnemy);
				}
				else if (bChamber && !bApproach && EnemyIndex == RequestedEnemyCount - 1)
				{
					if (Encounter != ERLChamberEncounter::FinalBoss)
					{
						SpawnedEnemy->FindComponentByClass<URLHealthComponent>()->InitializeHealth(
							FMath::Max(1.0f, RoundDefinition->ChamberBossHealth));
					}
					LinearChamber->BeginEncounter(Encounter, SpawnedEnemy);
					if (bCoverCrossfire) { LinearChamber->BeginCrossfire(RoundDefinition->CoverCrossfire, false); }
				}
				else if (bChamber && !bApproach && Encounter == ERLChamberEncounter::Explosion)
				{
					SpawnedEnemy->SetTutorialMovementLocked(true);
				}
				bSpawned = true;
				break;
			}
		}
		if (!bSpawned)
		{
			break;
		}
	}

	if (bTwins)
	{
		if (LeftTwin && RightTwinBoss)
		{
			LeftTwin->FindComponentByClass<URLHealthComponent>()->InitializeHealth(
				FMath::Max(1.0f, RoundDefinition->ChamberBossHealth));
			LinearChamber->BeginTwinEncounter(*LeftTwin, *RightTwinBoss);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("Twin encounter requires two valid cross-return bosses."));
			StopRun();
			return;
		}
	}

	if (SpawnedEnemyCount != RequestedEnemyCount)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Wave %d requested %d enemies but spawned %d."),
			WaveIndex + 1,
			RequestedEnemyCount,
			SpawnedEnemyCount);
		if (bHasApproach && (bAuthoredApproach || SpawnedEnemyCount == 0))
		{
			StopRun();
			return;
		}
	}
	if (bAuthoredApproach)
	{
		bool bConfigured = true;
		switch (ApproachEnemies.IsEmpty() ? ERLChamberApproachRule::Standard : Approach.Rule)
		{
		case ERLChamberApproachRule::Rally:
			bConfigured = ApproachEnemies.IsValidIndex(0) && URLChamberPracticeComponent::StartRally(
				*ApproachEnemies[0], WaveDefinition.DefaultProjectileDefinition);
			break;
		case ERLChamberApproachRule::CrossReturn:
			bConfigured = ApproachEnemies.IsValidIndex(1) && URLChamberPracticeComponent::StartCrossReturn(
				*ApproachEnemies[0], *ApproachEnemies[1]);
			break;
		default:
			break;
		}
		if (!bConfigured)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not configure required practice in round %d."), CurrentRoundIndex + 1);
			StopRun();
			return;
		}
		LinearChamber->SetApproachCombatEnabled(Approach, true);
	}
	CombatPacing->Configure(RunDefinition->CleanupPacing,
		(bApproach && (!bAuthoredApproach || Approach.Rule == ERLChamberApproachRule::Standard)) ||
		(!bChamber && !bTutorialRound && !RoundDefinition->EnemyClass));
	if (bCoverCrossfire && bApproach && SpawnedEnemyCount > 0)
	{
		LinearChamber->BeginCrossfire(RoundDefinition->CoverCrossfire, true);
	}
}

void ARLGameModeBase::FinishRound()
{
	GetWorldTimerManager().ClearTimer(RoundUpdateTimerHandle);
	bWaveTransitionPending = false;
	NextWaveStartTimeSeconds = 0.0f;
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	if (!RoundDefinition)
	{
		SetRunState(ERLRunState::RunCompleted);
		return;
	}
	if (IsLinearCampaign()) { LinearChamber->MarkCleared(); }
	if (RoundDefinition->bIsTutorial)
	{
		if (IsLinearCampaign()) { RoundsCleared = GetCurrentRoundNumber(); }
		StopEnemySpawners();
		TutorialEnemy.Reset();
		SetTutorialEnemyMovementLocked(false);
		CleanupRoundActors(*RoundDefinition);
		BeginRewardSelection();
		return;
	}

	StopEnemySpawners();
	TutorialEnemy.Reset();
	SetTutorialEnemyMovementLocked(false);
	CleanupRoundActors(*RoundDefinition);
	if (!RoundDefinition->bIsTutorial)
	{
		RoundsCleared = FMath::Max(RoundsCleared, GetCurrentRoundNumber());
		if (IsLinearCampaign() && !IsEndlessRun())
		{
			const int32 Round = GetCurrentRoundNumber();
			if (Round == CampaignClearsThisRun + 1) { ++CampaignClearsThisRun; }
			if (auto* Instance = Cast<URLGameInstance>(GetGameInstance()))
			{
				const bool bFullRun = CampaignClearsThisRun == GetRoundCount();
				Instance->GetPlayerRecord()->RecordClear(Round, bFullRun ? GetTotalRunElapsedSeconds() : 0.0);
			}
		}
		if (ARLPlayerCharacter* Player = Cast<ARLPlayerCharacter>(
			UGameplayStatics::GetPlayerCharacter(this, 0)))
		{
			Player->RestoreHealth(2.0f);
		}
	}

	if (!RunDefinition || (CurrentRoundIndex + 1 >= RunDefinition->Rounds.Num() && !IsEndlessRun()))
	{
		if (IsLinearCampaign()) { LinearChamber->MarkCompleted(); }
		SetRunState(RunDefinition && RunDefinition->bRepeatFinalRound && !bTutorialOnlyMode
			? ERLRunState::CampaignCleared : ERLRunState::RunCompleted);
		return;
	}
	if (!IsLinearCampaign() || RoundDefinition->bOfferChamberReward)
	{
		BeginRewardSelection();
		return;
	}
	BeginIntermission();
}

void ARLGameModeBase::BeginRewardSelection()
{
	BuildRewardChoices();
	if (PendingRewardChoices.Num() < 3)
	{
		UE_LOG(LogTemp, Warning, TEXT("Reward selection skipped: insufficient reward choices."));
		if (IsCurrentRoundTutorial() && !IsLinearCampaign())
		{
			SetRunState(ERLRunState::TutorialCompleted);
			return;
		}
		BeginIntermission();
		return;
	}

	SetRunState(ERLRunState::RewardSelection);
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Round %d cleared. Awaiting reward selection."),
		GetCurrentRoundNumber());
}

void ARLGameModeBase::BeginIntermission()
{
	PendingRewardChoices.Reset();
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	if (!RoundDefinition)
	{
		SetRunState(ERLRunState::RunCompleted);
		return;
	}

	SetRunState(ERLRunState::Intermission);
	// Reward selection already provides a break; open the exit immediately.
	FinishIntermission();
}

void ARLGameModeBase::BuildRewardChoices()
{
	PendingRewardChoices.Reset();
	if (!RunDefinition) { return; }
	TArray<URLRunRewardDataAsset*> AvailableRewards;
	TSet<ERLRunRewardType> RegisteredTypes;
	for (URLRunRewardDataAsset* Reward : RunDefinition->RewardPool)
	{
		if (!IsValid(Reward) || !Reward->bEnabled || Reward->Weight <= 0 || !Reward->HasValidEffect() ||
			Reward->Title.IsEmpty() || RegisteredTypes.Contains(Reward->RewardType)) { continue; }
		RegisteredTypes.Add(Reward->RewardType);
		AvailableRewards.Add(Reward);
	}
	while (!AvailableRewards.IsEmpty() && PendingRewardChoices.Num() < 3)
	{
		int64 TotalWeight = 0;
		for (const URLRunRewardDataAsset* Reward : AvailableRewards) { TotalWeight += Reward->Weight; }
		// Use a cumulative draw instead of allocating Weight copies of each asset.
		int64 Ticket = FMath::RandRange(static_cast<int64>(0), TotalWeight - 1);
		for (int32 Index = 0; Index < AvailableRewards.Num(); ++Index)
		{
			Ticket -= AvailableRewards[Index]->Weight;
			if (Ticket < 0)
			{
				PendingRewardChoices.Add(AvailableRewards[Index]);
				// Remove the whole reward so later cards cannot repeat its effect.
				AvailableRewards.RemoveAtSwap(Index, 1, EAllowShrinking::No);
				break;
			}
		}
	}
}

const URLRunRewardDataAsset* ARLGameModeBase::GetRewardChoiceDefinition(int32 ChoiceIndex) const
{
	return PendingRewardChoices.IsValidIndex(ChoiceIndex) && IsValid(PendingRewardChoices[ChoiceIndex])
		? PendingRewardChoices[ChoiceIndex].Get() : nullptr;
}

FText ARLGameModeBase::GetRewardChoiceTitle(int32 ChoiceIndex) const
{
	const URLRunRewardDataAsset* Reward = GetRewardChoiceDefinition(ChoiceIndex);
	return Reward ? Reward->Title : FText::GetEmpty();
}

FText ARLGameModeBase::GetRewardChoiceDescription(int32 ChoiceIndex) const
{
	const URLRunRewardDataAsset* Reward = GetRewardChoiceDefinition(ChoiceIndex);
	return Reward ? Reward->Description : FText::GetEmpty();
}

TOptional<ERLRunRewardType> ARLGameModeBase::GetRewardChoiceType(int32 ChoiceIndex) const
{
	const URLRunRewardDataAsset* Reward = GetRewardChoiceDefinition(ChoiceIndex);
	return Reward ? TOptional<ERLRunRewardType>(Reward->RewardType) : TOptional<ERLRunRewardType>();
}

bool ARLGameModeBase::SelectReward(int32 ChoiceIndex)
{
	if (IsCurrentRoundTutorial())
	{
		const ARLPlayerController* Controller = Cast<ARLPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
		if (Controller && !Controller->IsTutorialRewardChoiceAllowed()) { return false; }
	}
	if (RunState != ERLRunState::RewardSelection ||
		!PendingRewardChoices.IsValidIndex(ChoiceIndex))
	{
		return false;
	}

	ARLPlayerCharacter* PlayerCharacter = Cast<ARLPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!PlayerCharacter)
	{
		return false;
	}

	const URLRunRewardDataAsset* SelectedReward = GetRewardChoiceDefinition(ChoiceIndex);
	URLRunRewardComponent* Rewards = PlayerCharacter->GetRunRewardComponent();
	if (!IsValid(Rewards) || !Rewards->TryApplyReward(SelectedReward)) { return false; }
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Selected run reward %d after round %d."),
		static_cast<int32>(SelectedReward->RewardType),
		GetCurrentRoundNumber());
	if (IsCurrentRoundTutorial() && bTutorialOnlyMode)
	{
		PendingRewardChoices.Reset();
		SetRunState(ERLRunState::TutorialCompleted);
	}
	else
	{
		BeginIntermission();
	}
	return true;
}

void ARLGameModeBase::FinishIntermission()
{
	GetWorldTimerManager().ClearTimer(IntermissionTimerHandle);
	IntermissionEndTimeSeconds = 0.0f;
	if (RunState != ERLRunState::Intermission) { return; }
	if (IsLinearCampaign() || (RunDefinition && RunDefinition->ChamberTravel.bWalkToExit && !IsCurrentRoundTutorial()))
	{
		ArenaExperiment->ResetExperiment();
		const auto& Travel = RunDefinition->ChamberTravel;
		if (IsLinearCampaign())
		{
			const AActor* Exit = LinearChamber->GetExitThreshold();
			if (!Exit)
			{
				UE_LOG(LogTemp, Error, TEXT("Campaign round %d has no exit threshold."), GetCurrentRoundNumber());
				StopRun();
				return;
			}
			LinearChamber->OpenRoomExit();
			ChamberExit->OpenExit(Exit->GetActorLocation(), FVector2D::ZeroVector,
				LinearChamber->GetGateHalfWidth(Exit), Exit->GetActorForwardVector(), false);
		}
		else { ChamberExit->OpenExit(ArenaCenterLocation, Travel.ExitOffset, Travel.ExitHalfWidth); }
		SetRunState(ERLRunState::AwaitingExit);
		UE_LOG(LogTemp, Display, TEXT("Round %d: awaiting outward chamber exit crossing."), GetCurrentRoundNumber());
		return;
	}
	EnterNextChamber();
}

void ARLGameModeBase::EnterNextChamber()
{
	const bool bUsingExit = RunState == ERLRunState::AwaitingExit;
	if ((!bUsingExit && RunState != ERLRunState::Intermission) || !RunDefinition) { return; }
	if (bUsingExit && IsLinearCampaign() && !bAwaitingChamberEntry)
	{
		const int32 NextIndex = CurrentRoundIndex + 1;
		const AActor* Entrance = LinearChamber->GetEntranceThreshold(NextIndex);
		if (!Entrance || !LinearChamber->BeginConnector(NextIndex))
		{
			UE_LOG(LogTemp, Error, TEXT("Campaign connector after round %d is unavailable."), GetCurrentRoundNumber());
			StopRun();
			return;
		}
		bAwaitingChamberEntry = true;
		ChamberExit->OpenExit(Entrance->GetActorLocation(), FVector2D::ZeroVector,
			LinearChamber->GetGateHalfWidth(Entrance), Entrance->GetActorForwardVector(), false);
		return;
	}
	bAwaitingChamberEntry = false;
	AdvanceFromChamber(bUsingExit);
}

void ARLGameModeBase::AdvanceFromChamber(bool bUsingExit)
{
	bEnterFromChamber = bUsingExit;
	ChamberExit->CloseExit();
	if (bUsingExit) { UE_LOG(LogTemp, Display, TEXT("Chamber exit crossed after round %d."), GetCurrentRoundNumber()); }
	if (IsEndlessRun() && RunDefinition->Rounds.IsValidIndex(CurrentRoundIndex) &&
		CurrentRoundIndex == RunDefinition->Rounds.Num() - 1 && !IsCurrentRoundTutorial())
	{
		if (RepeatedRoundCount >= MAX_int32 - GetRoundCount())
		{
			SetRunState(ERLRunState::RunCompleted);
			return;
		}
		++RepeatedRoundCount;
		BeginRoundCountdown(CurrentRoundIndex);
		return;
	}
	BeginRoundCountdown(CurrentRoundIndex + 1);
}

void ARLGameModeBase::ApplyDifficultyPhase(
	const FRLDifficultyPhase& DifficultyPhase,
	int32 PhaseIndex)
{
	CurrentPhaseIndex = PhaseIndex;
	CurrentPhaseName = DifficultyPhase.PhaseName;
	for (const TWeakObjectPtr<ARLEnemySpawner>& SpawnerPtr : EnemySpawners)
	{
		if (ARLEnemySpawner* Spawner = SpawnerPtr.Get())
		{
			Spawner->ApplyDifficultyPhase(DifficultyPhase);
		}
	}

	OnDifficultyPhaseChanged.Broadcast(
		CurrentRoundIndex,
		CurrentPhaseIndex,
		DifficultyPhase.PhaseName);
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Round %d entered difficulty phase %d (%s)."),
		CurrentRoundIndex + 1,
		CurrentPhaseIndex + 1,
		*DifficultyPhase.PhaseName.ToString());
}

void ARLGameModeBase::ApplyWaveDefinition(
	const FRLWaveDefinition& WaveDefinition,
	int32 WaveIndex,
	int32 RequestedEnemyCount)
{
	CurrentWaveIndex = WaveIndex;
	CurrentWaveName = WaveDefinition.WaveName;
	CurrentWaveDisplayName = WaveDefinition.DisplayName.IsEmpty()
		? FText::FromName(CurrentWaveName) : WaveDefinition.DisplayName;
	OnWaveChanged.Broadcast(CurrentRoundIndex, CurrentWaveIndex, CurrentWaveName);
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Round %d began wave %d (%s) with %d enemies."),
		CurrentRoundIndex + 1,
		CurrentWaveIndex + 1,
		*CurrentWaveName.ToString(),
		RequestedEnemyCount);
}

bool ARLGameModeBase::RequestTutorialProjectile(
	ERLProjectileBehavior ProjectileBehavior)
{
	if (!IsCurrentRoundTutorial() || RunState != ERLRunState::PlayingRound)
	{
		return false;
	}

	ARLEnemyCharacter* Enemy = GetTutorialEnemy();
	URLProjectileDefinitionDataAsset* ProjectileDefinition =
		FindTutorialProjectileDefinition(ProjectileBehavior);
	if (!Enemy || !ProjectileDefinition)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Tutorial projectile request failed. Enemy=%s Definition=%s Behavior=%d."),
			Enemy ? TEXT("valid") : TEXT("missing"),
			ProjectileDefinition ? TEXT("valid") : TEXT("missing"),
			static_cast<int32>(ProjectileBehavior));
		return false;
	}

	const bool bFired = Enemy->FireTutorialProjectile(ProjectileDefinition);
	if (bFired)
	{
		UE_LOG(
			LogTemp,
			Display,
			TEXT("Tutorial enemy fired projectile behavior %d."),
			static_cast<int32>(ProjectileBehavior));
	}
	return bFired;
}

ARLExpandingRingAttack* ARLGameModeBase::RequestTutorialRingAttack()
{
	if (!IsCurrentRoundTutorial() || RunState != ERLRunState::PlayingRound) { return nullptr; }
	ARLEnemyCharacter* Enemy = GetTutorialEnemy();
	if (Enemy) { ClearActiveProjectiles(); }
	return Enemy ? Enemy->PrepareScriptedRingAttack() : nullptr;
}

void ARLGameModeBase::BeginTutorialShieldPractice()
{
	if (!IsCurrentRoundTutorial() || RunState != ERLRunState::PlayingRound) { return; }
	if (ARLEnemyCharacter* Enemy = GetTutorialEnemy())
	{
		ClearActiveProjectiles();
		Enemy->SetTutorialInvulnerable(true);
		Enemy->SetTutorialShieldPractice(true);
	}
}

bool ARLGameModeBase::IsTutorialEnemyShieldActive() const
{
	const ARLEnemyCharacter* Enemy = GetTutorialEnemy();
	return Enemy && Enemy->IsShieldEmitterActive();
}

void ARLGameModeBase::CompleteTutorialCombatIntroduction()
{
	if (!IsCurrentRoundTutorial())
	{
		return;
	}

	if (ARLEnemyCharacter* Enemy = GetTutorialEnemy())
	{
		ClearActiveProjectiles();
		if (Enemy->IsTutorialShieldPracticeActive()) { Enemy->SetRequiresBatHit(true); }
		Enemy->SetTutorialInvulnerable(false);
		Enemy->SetTutorialCombatControlled(false);
		if (IsLinearCampaign())
		{
			if (const auto* Round = GetCurrentRoundDefinition())
			{
				Enemy->FindComponentByClass<URLHealthComponent>()->InitializeHealth(FMath::Max(1.0f, Round->ChamberBossHealth));
			}
			LinearChamber->BeginEncounter(ERLChamberEncounter::Training, Enemy);
		}
		UE_LOG(LogTemp, Display, TEXT("Tutorial enemy is now vulnerable."));
	}
}

ARLEnemyCharacter* ARLGameModeBase::GetTutorialEnemy() const
{
	if (ARLEnemyCharacter* Enemy = TutorialEnemy.Get();
		Enemy && Enemy->IsPoolActive())
	{
		return Enemy;
	}

	if (!GetWorld())
	{
		return nullptr;
	}

	for (TActorIterator<ARLEnemyCharacter> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		if (Iterator->IsPoolActive())
		{
			return *Iterator;
		}
	}
	return nullptr;
}

URLProjectileDefinitionDataAsset* ARLGameModeBase::FindTutorialProjectileDefinition(
	ERLProjectileBehavior ProjectileBehavior) const
{
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	const URLDifficultyScheduleDataAsset* Schedule = RoundDefinition
		? RoundDefinition->DifficultySchedule
		: nullptr;
	auto FindInSchedule = [ProjectileBehavior](const URLDifficultyScheduleDataAsset* CandidateSchedule)
		-> URLProjectileDefinitionDataAsset*
	{
		if (!CandidateSchedule) { return nullptr; }
		for (const FRLWaveDefinition& WaveDefinition : CandidateSchedule->Waves)
		{
			if (WaveDefinition.DefaultProjectileDefinition &&
				WaveDefinition.DefaultProjectileDefinition->Behavior == ProjectileBehavior)
			{
				return WaveDefinition.DefaultProjectileDefinition;
			}
			for (const FRLProjectileSpawnRule& Rule : WaveDefinition.ProjectileRules)
			{
				if (Rule.ProjectileDefinition &&
					Rule.ProjectileDefinition->Behavior == ProjectileBehavior)
				{
					return Rule.ProjectileDefinition;
				}
			}
		}
		return nullptr;
	};
	if (URLProjectileDefinitionDataAsset* Definition = FindInSchedule(Schedule)) { return Definition; }
	// Practice newly introduced shots without changing the tutorial's regular waves.
	if (RunDefinition)
	{
		for (const FRLRoundDefinition& Round : RunDefinition->Rounds)
		{
			if (URLProjectileDefinitionDataAsset* Definition = FindInSchedule(Round.DifficultySchedule))
			{
				return Definition;
			}
		}
	}
	return nullptr;
}

void ARLGameModeBase::ClearActiveProjectiles()
{
	if (!GetWorld())
	{
		return;
	}

	for (TActorIterator<ARLProjectile> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		if (Iterator->IsPoolActive())
		{
			Iterator->ReturnToPool();
		}
	}
}

void ARLGameModeBase::FadeActiveRingAttacks()
{
	for (TActorIterator<ARLExpandingRingAttack> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		if (Iterator->IsPoolActive()) { Iterator->BeginFadeOut(); }
	}
}

void ARLGameModeBase::CacheEnemySpawners()
{
	EnemySpawners.Reset();
	for (TActorIterator<ARLEnemySpawner> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		EnemySpawners.Add(*Iterator);
	}
}

void ARLGameModeBase::StopEnemySpawners()
{
	for (const TWeakObjectPtr<ARLEnemySpawner>& SpawnerPtr : EnemySpawners)
	{
		if (ARLEnemySpawner* Spawner = SpawnerPtr.Get())
		{
			Spawner->StopSpawning();
		}
	}
}

void ARLGameModeBase::CleanupRoundActors(const FRLRoundDefinition& RoundDefinition)
{
	if (IsLinearCampaign())
	{
		for (int32 Index = 0; Index < RoundDefinition.GetChamberApproachCount(); ++Index)
		{
			LinearChamber->SetApproachCombatEnabled(RoundDefinition.GetChamberApproach(Index), false);
		}
	}
	LinearChamber->ClearEncounter();
	ArenaExperiment->ResetExperiment();
	if (RoundDefinition.bClearProjectilesOnComplete)
	{
		FadeActiveRingAttacks();
		for (TActorIterator<ARLProjectile> Iterator(GetWorld()); Iterator; ++Iterator)
		{
			Iterator->ReturnToPool();
		}
	}

	if (RoundDefinition.bClearEnemiesOnComplete)
	{
		for (TActorIterator<ARLEnemyCharacter> Iterator(GetWorld()); Iterator; ++Iterator)
		{
			if (Iterator->IsPoolActive())
			{
				Iterator->ReturnToPool();
			}
		}
	}
}

void ARLGameModeBase::BindPlayerStats()
{
	ARLPlayerCharacter* PlayerCharacter = Cast<ARLPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!PlayerCharacter)
	{
		return;
	}

	PlayerCharacter->OnParryChainChanged.AddUniqueDynamic(
		this,
		&ThisClass::HandleParryChainChanged);
	PlayerCharacter->OnParryComboChanged.AddUniqueDynamic(this, &ThisClass::RecordParry);
	BestParryCombo = FMath::Max(
		BestParryCombo,
		PlayerCharacter->GetParryComboCount());
}

void ARLGameModeBase::HandleParryChainChanged(int32 ParryChainCount)
{
	BestParryCombo = FMath::Max(BestParryCombo, ParryChainCount);
}

void ARLGameModeBase::RecordParry(int32 Combo, int32 MultiCount, int32 Enhancement, bool bPerfect, bool bClose)
{
	// Combo resets, level changes and perfect rolls also broadcast, with no parried shots.
	if (RunState != ERLRunState::PlayingRound || MultiCount <= 0) { return; }
	if (auto* Instance = Cast<URLGameInstance>(GetGameInstance()))
	{
		auto* Record = Instance->GetPlayerRecord();
		++Record->SuccessfulParries;
		if (bPerfect) { ++Record->PerfectParries; }
	}
}

void ARLGameModeBase::SaveRoundStats()
{
	if (auto* Instance = Cast<URLGameInstance>(GetGameInstance()))
	{
		if (auto* Record = Instance->GetPlayerRecord())
		{
			Record->PlaySeconds += FMath::Max(0.0, GetWorld()->GetTimeSeconds() - RoundStartTimeSeconds);
			Record->BestCombo = FMath::Max(Record->BestCombo, BestParryCombo);
			Instance->SavePlayerRecord();
		}
	}
}

void ARLGameModeBase::ResetRunRecord()
{
	CampaignClearsThisRun = 0;
	RunStartTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	RunEndTimeSeconds = 0.0f;
	RoundsCleared = 0;
	BestParryCombo = 0;
}

void ARLGameModeBase::SetRunState(ERLRunState NewState)
{
	if (RunState == NewState)
	{
		return;
	}

	if (RunState == ERLRunState::PlayingRound) { SaveRoundStats(); }
	RunState = NewState;
	if (RunState != ERLRunState::PlayingRound) { bWaitingForChamberEntry = false; }
	if (RunState != ERLRunState::AwaitingExit) { ChamberExit->CloseExit(); }
	if (RunState != ERLRunState::PlayingRound) { CombatPacing->ResetPacing(); }
	if ((RunState == ERLRunState::TutorialCompleted ||
		RunState == ERLRunState::RunCompleted || RunState == ERLRunState::GameOver) &&
		RunEndTimeSeconds <= 0.0f && GetWorld())
	{
		RunEndTimeSeconds = GetWorld()->GetTimeSeconds();
	}
	OnRunStateChanged.Broadcast(RunState, CurrentRoundIndex);
}

const FRLRoundDefinition* ARLGameModeBase::GetCurrentRoundDefinition() const
{
	return RunDefinition && RunDefinition->Rounds.IsValidIndex(CurrentRoundIndex)
		? &RunDefinition->Rounds[CurrentRoundIndex]
		: nullptr;
}

int32 ARLGameModeBase::ResolveStartingRoundIndex() const
{
	if (!RunDefinition)
	{
		return INDEX_NONE;
	}

#if WITH_EDITOR
	if (IsLinearCampaign() && RunDefinition->Rounds.IsValidIndex(PIEStartingRoundIndex))
	{
		return PIEStartingRoundIndex;
	}
#endif
	if (!bTutorialOnlyMode && RunDefinition->StartingRoundNumber > 0)
	{
		int32 MainRoundNumber = 0;
		for (int32 RoundIndex = 0; RoundIndex < RunDefinition->Rounds.Num(); ++RoundIndex)
		{
			if ((IsLinearCampaign() || !RunDefinition->Rounds[RoundIndex].bIsTutorial) &&
				++MainRoundNumber == RunDefinition->StartingRoundNumber)
			{
				return RoundIndex;
			}
		}
		UE_LOG(LogTemp, Warning, TEXT("Starting round %d does not exist; using normal entry."),
			RunDefinition->StartingRoundNumber);
	}

	if (IsLinearCampaign()) { return 0; }

	for (int32 RoundIndex = 0; RoundIndex < RunDefinition->Rounds.Num(); ++RoundIndex)
	{
		if (RunDefinition->Rounds[RoundIndex].bIsTutorial == bTutorialOnlyMode)
		{
			return RoundIndex;
		}
	}
	return INDEX_NONE;
}
