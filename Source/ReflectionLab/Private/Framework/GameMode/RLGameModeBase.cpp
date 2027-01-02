#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLRunStatsComponent.h"
#include "Enemies/RLFixedTurret.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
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
#include "Framework/RLTutorialFlowComponent.h"
#include "Framework/RLCampaignVera.h"
#include "Combat/RLImpactMarks.h"
#include "Framework/RLWaveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLSubjectDisposalComponent.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "Player/Components/RLDodgeRollComponent.h"
#if WITH_EDITOR
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLParryProgressionComponent.h"
#endif
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void ScheduleNextApproach(URLWaveComponent& Waves, URLLinearChamberComponent& Chamber,
		const FRLChamberApproachDefinition& Next)
	{
		constexpr float Delay = 1.5f;
		if (Next.Rule == ERLChamberApproachRule::CrossReturnRelay) { Chamber.PreviewTwinRelay(Next, Delay); }
		Waves.Schedule(Delay);
	}
}

ARLGameModeBase::ARLGameModeBase()
{
	Waves = CreateDefaultSubobject<URLWaveComponent>(TEXT("Waves"));
	CampaignVera = CreateDefaultSubobject<URLCampaignVera>(TEXT("CampaignVera"));
	RunStats = CreateDefaultSubobject<URLRunStatsComponent>(TEXT("RunStats"));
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
	if (bTutorialOnlyMode)
	{
		const auto* Controller = GetWorld()->GetFirstPlayerController();
		if (const auto* Flow = Controller ? Controller->FindComponentByClass<URLTutorialFlowComponent>() : nullptr)
		{
			return Flow->GetTrainingArea();
		}
	}
	return IsLinearCampaign() ? LinearChamber->GetProjectilePlayArea() : FBox2D(ForceInit);
}

bool ARLGameModeBase::TryGetExitGuideTarget(const FVector& PlayerLocation, FVector& OutTarget) const
{
	if (bWaitingForChamberEntry)
	{
		const auto* Round = GetCurrentRoundDefinition();
		const int32 NextIndex = Waves->GetIndex() + 1;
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
		if (ApproachCount > 0 && Waves->GetIndex() < ApproachCount)
		{
			if (bWaitingForChamberEntry)
			{
				return Waves->GetIndex() + 1 == ApproachCount
					? NSLOCTEXT("ReflectionLab", "ChamberBossEntryOpen", "ENTER THE BOSS ROOM")
					: NSLOCTEXT("ReflectionLab", "LeaveLinearChamber", "EXIT UNLOCKED");
			}
			if (Waves->IsPending())
			{
				if (Round->ContinuesInSameRoom(Waves->GetIndex()))
				{
					return Round->GetChamberApproach(Waves->GetIndex() + 1).Wave.DisplayName;
				}
				return NSLOCTEXT("ReflectionLab", "ChamberMirrorDeployment", "REFLECTION WALLS DEPLOYING");
			}
			const auto& Approach = Round->GetChamberApproach(FMath::Max(0, Waves->GetIndex()));
			if (Approach.bEnabled) { return Approach.Briefing; }
			if (Round->ChamberEncounter != ERLChamberEncounter::Cover) { return FText::GetEmpty(); }
		}
		switch (Round->ChamberEncounter)
		{
		case ERLChamberEncounter::Explosion:
			if (LinearChamber->IsExplosiveBossRecovering()) { return FText::GetEmpty(); }
			if (LinearChamber->IsExplosiveBossExposed() || LinearChamber->IsExplosiveBossFinal())
			{
				return NSLOCTEXT("ReflectionLab", "ExplosiveChamberExposed", "CORE EXPOSED  /  GET CLOSE AND SWING");
			}
			return NSLOCTEXT("ReflectionLab", "ExplosiveChamber", "EXPLOSION  /  PARRY THE BOSS'S BOMBS INTO ITS PARTS");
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
	bTutorialOnlyMode = RunMode.Equals(TEXT("Tutorial"), ESearchCase::IgnoreCase) ||
		MapName.EndsWith(TEXT("T00_Orientation"));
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
	Waves->CacheEnemySpawners();

	if (bAutoStartRun && !IsRoomPreview())
	{
		CountdownTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartRun);
	}
}

void ARLGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RunState == ERLRunState::PlayingRound) { RunStats->EndAttempt(TEXT("interrupted")); RunStats->SaveSegment(); }
	Super::EndPlay(EndPlayReason);
}

void ARLGameModeBase::StartRun()
{
	if (bTutorialOnlyMode)
	{
		GetWorld()->GetSubsystem<URLImpactMarks>()->BeginRoom(GetLevel());
	}
	bTutorialPairDeployed = false;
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
	RunStats->BindPlayer(Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)));
	if (ARLPlayerCharacter* PlayerCharacter = Cast<ARLPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
#if WITH_EDITOR
		if (GetWorld()->WorldType == EWorldType::PIE && RunDefinition->bStartInvincible != PlayerCharacter->IsInvincibilityEnabled())
		{
			PlayerCharacter->ToggleInvincibility();
		}
#endif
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
		int32 FirstWaveIndex = 0;
#if WITH_EDITOR
		if (GetWorld()->WorldType == EWorldType::PIE && RunDefinition->bStartFromBoss &&
			RunDefinition->Rounds.IsValidIndex(RoundIndex) && !RunDefinition->Rounds[RoundIndex].bIsTutorial)
		{
			FirstWaveIndex = RunDefinition->Rounds[RoundIndex].GetChamberApproachCount();
		}
#endif
		BeginRoundCountdown(RoundIndex, FirstWaveIndex);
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
	Waves->StopEnemySpawners();
	SetTutorialEnemyMovementLocked(false);
	CurrentRoundIndex = INDEX_NONE;
	CurrentPhaseIndex = INDEX_NONE;
	Waves->ResetWave();
	RoundElapsedSeconds = 0.0f;
	IntermissionEndTimeSeconds = 0.0f;
	CountdownEndTimeSeconds = 0.0f;
	CurrentPhaseName = NAME_None;
	PendingRewardChoices.Reset();
	SetRunState(ERLRunState::Waiting);
}

void ARLGameModeBase::RestartRun()
{
	if (!GetWorld())
	{
		return;
	}

	// A result-screen retry keeps the current campaign and its earned rewards.
	// Explicit restarts from the pause menu still reload the whole run.
	const auto* Round = GetCurrentRoundDefinition();
	if (RunState == ERLRunState::GameOver && IsLinearCampaign() && Round && !Round->bIsTutorial &&
		Waves->GetIndex() >= 0 && Waves->GetIndex() < Round->GetChamberApproachCount())
	{
		auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
		int32 Start = Round->GetRoomStartWave(Waves->GetIndex());
		const auto* Entry = LinearChamber->FindRoomMarker(Round->GetChamberApproach(Start).GetRoomTag(TEXT("PlayerSpawn")));
		if (!Entry && Start > 0)
		{
			// Older levels only authored the round entrance.
			Start = 0;
			Entry = LinearChamber->FindRoomMarker(Round->ChamberApproach.GetRoomTag(TEXT("PlayerSpawn")));
		}
		if (!Player || !Entry || !Player->ReviveAtCheckpoint(Entry->GetActorTransform(), Player->GetMaxHealth()))
		{
			UE_LOG(LogTemp, Error, TEXT("Cannot restore campaign checkpoint for round %d."), CurrentRoundIndex + 1);
			return;
		}
		RunStats->ResumeClock();
		bEnterFromChamber = false;
		BeginRoundCountdown(CurrentRoundIndex, Start);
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
	if (bTutorialOnlyMode)
	{
		UGameplayStatics::OpenLevel(this, TEXT("/Game/ReflectionLab/Maps/Main"), true, TEXT("RunMode=Main"));
		return;
	}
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
	CampaignVera->PlayerDied(RunStats->GetAttemptPeakCombo());
	RunStats->EndAttempt(TEXT("death"));
	Waves->StopEnemySpawners();
	if (const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition())
	{
		if (IsLinearCampaign() && !RoundDefinition->bIsTutorial &&
			Waves->GetIndex() == RoundDefinition->GetChamberApproachCount())
		{
			RunStats->RecordBossDeath(GetCurrentRoundNumber());
			if (BossEntryHealth > 0.f)
			{
				RunStats->SaveSegment();
				RunStats->StartSegment();
				CleanupRoundActors(*RoundDefinition, true);
				CombatPacing->ResetPacing();
				// Exit the damage callback before reusing pooled actors. StopRun cancels this timer.
				GetWorldTimerManager().SetTimer(RoundUpdateTimerHandle, this, &ThisClass::RetryBoss,
					URLSubjectDisposalComponent::LossDuration, false);
				return;
			}
		}
		CleanupRoundActors(*RoundDefinition, IsLinearCampaign() && !RoundDefinition->bIsTutorial);
	}
	SetRunState(ERLRunState::GameOver);
}

#if WITH_EDITOR
bool ARLGameModeBase::CanDebugWave() const
{
	const auto* Round = GetCurrentRoundDefinition();
	return GetWorld() && GetWorld()->WorldType == EWorldType::PIE && IsLinearCampaign() &&
		RunState == ERLRunState::PlayingRound && Round && !Round->bIsTutorial &&
		!bWaitingForChamberEntry && !Waves->IsPending() && Waves->GetIndex() >= 0;
}

bool ARLGameModeBase::CanDebugStagger() const
{
	return CanDebugWave() && Waves->GetIndex() == GetCurrentRoundDefinition()->GetChamberApproachCount() &&
		LinearChamber->CanDebugStagger();
}

void ARLGameModeBase::DebugStaggerBoss()
{
	if (CanDebugStagger()) { FRLPlaytest::Event(this, TEXT("debug_stagger")); LinearChamber->DebugStaggerBoss(); }
}

void ARLGameModeBase::DebugWave(bool bClear)
{
	if (!CanDebugWave()) { return; }
	auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player || Player->IsDead()) { return; }
	const auto& Round = *GetCurrentRoundDefinition();
	const int32 Index = Waves->GetIndex();
	RunStats->EndAttempt(bClear ? TEXT("forced_clear") : TEXT("debug_restart"));
	Waves->StopEnemySpawners();
	CleanupRoundActors(Round, true);
	CombatPacing->ResetPacing();
	if (Index < Round.GetChamberApproachCount())
	{
		const auto& Stage = Round.GetChamberApproach(Index);
		LinearChamber->DebugApproachWall(Stage, !bClear);
		if (bClear)
		{
			if (Round.ContinuesInSameRoom(Index))
			{
				ScheduleNextApproach(*Waves, *LinearChamber, Round.GetChamberApproach(Index + 1));
				return;
			}
			LinearChamber->OpenApproachRoute(Stage, Index + 1 == Round.GetChamberApproachCount());
			CampaignVera->OpenRoute(Index, Index + 1 == Round.GetChamberApproachCount());
			bWaitingForChamberEntry = true;
			return;
		}
		if (!LinearChamber->PrepareApproachRoom(Round, Index)) { StopRun(); return; }
	}
	else if (bClear)
	{
		FinishRound();
		return;
	}
	Player->GetDodgeRollComponent()->StopRoll();
	Player->GetDodgeRollComponent()->ResetCooldown();
	Player->GetParryComponent()->ResetForRetry();
	Player->GetParryProgressionComponent()->ResetForRetry();
	Player->TeleportTo(DebugWaveEntry.GetLocation(), DebugWaveEntry.Rotator(), false, true);
	Player->GetCharacterMovement()->StopMovementImmediately();
	RoundElapsedSeconds = 0.f;
	StartWaveAndUpdates(Index);
}
#endif

void ARLGameModeBase::RetryBoss()
{
	const auto* Round = GetCurrentRoundDefinition();
	if (RunState != ERLRunState::PlayingRound || !Round || Waves->GetIndex() != Round->GetChamberApproachCount()) { return; }
	auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player || !Player->ReviveAtCheckpoint(BossEntryTransform, BossEntryHealth))
	{
		SetRunState(ERLRunState::GameOver);
		return;
	}
	RunStats->StartSegment();
	RoundElapsedSeconds = 0.f;
	StartWaveAndUpdates(Waves->GetIndex());
}

float ARLGameModeBase::GetRoundRemainingSeconds() const
{
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	return RoundDefinition
		? FMath::Max(0.0f, RoundDefinition->DurationSeconds - RoundElapsedSeconds)
		: 0.0f;
}

int32 ARLGameModeBase::GetBestParryCombo() const
{
	return RunStats->GetBestCombo();
}

float ARLGameModeBase::GetTotalRunElapsedSeconds() const
{
	return RunStats->GetElapsedSeconds();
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
	const auto* Round = GetCurrentRoundDefinition();
	const int32 Tier = Round && Round->AttackFrequencyRound > 0 ? Round->AttackFrequencyRound : GetCurrentRoundNumber();
	const double Steps = FMath::Max(0, Tier - 1);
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

ERLChamberEncounter ARLGameModeBase::GetCurrentChamberEncounter() const
{
	const auto* Round = GetCurrentRoundDefinition();
	return Round ? Round->ChamberEncounter : ERLChamberEncounter::Legacy;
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

int32 ARLGameModeBase::GetCurrentWaveIndex() const { return Waves->GetIndex(); }
FName ARLGameModeBase::GetCurrentWaveName() const { return Waves->GetWaveName(); }
FText ARLGameModeBase::GetCurrentWaveDisplayName() const { return Waves->GetDisplayName(); }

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

void ARLGameModeBase::BeginRoundCountdown(int32 RoundIndex, int32 FirstWaveIndex)
{
	if (!RunDefinition || !RunDefinition->Rounds.IsValidIndex(RoundIndex) || !GetWorld())
	{
		SetRunState(ERLRunState::RunCompleted);
		return;
	}

	Waves->CacheEnemySpawners();
	Waves->StopEnemySpawners();
	CurrentRoundIndex = RoundIndex;
	CountdownStartWave = FirstWaveIndex;
	if (IsLinearCampaign())
	{
		const FRLRoundDefinition& Round = RunDefinition->Rounds[RoundIndex];
		const bool bBoss = FirstWaveIndex == Round.GetChamberApproachCount();
		if (!LinearChamber->PrepareRoom(RoundIndex, bEnterFromChamber) ||
			(Round.GetChamberApproachCount() > 0 &&
			 !LinearChamber->PrepareApproachRoom(Round, bBoss ? 0 : FirstWaveIndex, bBoss, true)))
		{
			UE_LOG(LogTemp, Error, TEXT("Campaign entry could not activate round %d."), RoundIndex + 1);
			StopRun();
			return;
		}
		if (!bEnterFromChamber) { ResetPlayerToArenaCenter(); }
		bEnterFromChamber = false;
	}
	else { ResetPlayerToArenaCenter(); }
	// Restore immediately for the countdown, before the first wave starts.
	if (auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		Player->RestoreHealth(Player->GetMaxHealth() - Player->GetCurrentHealth());
	}
	SetTutorialEnemyMovementLocked(RunDefinition->Rounds[RoundIndex].bIsTutorial);
	CurrentPhaseIndex = INDEX_NONE;
	CurrentPhaseName = NAME_None;
	Waves->ResetWave();
	RoundElapsedSeconds = 0.0f;
	IntermissionEndTimeSeconds = 0.0f;
	const float CountdownDuration = FMath::Max(0.0f, RoundCountdownDuration);
	CountdownEndTimeSeconds = GetWorld()->GetTimeSeconds() + CountdownDuration;
	if (IsLinearCampaign() && FirstWaveIndex == RunDefinition->Rounds[RoundIndex].GetChamberApproachCount())
	{
		LinearChamber->BeginMirrorDeployment(CountdownDuration);
	}
	const bool bCheckpointRetry = IsLinearCampaign() && RunState == ERLRunState::GameOver && !RunDefinition->Rounds[RoundIndex].bIsTutorial;
	SetRunState(ERLRunState::Countdown);
	if (bCheckpointRetry) { CampaignVera->ResumeCheckpoint(); }
	else if (IsLinearCampaign() && (FirstWaveIndex == 0 || FirstWaveIndex == RunDefinition->Rounds[RoundIndex].GetChamberApproachCount()))
	{
		CampaignVera->EnterRound(GetCurrentRoundNumber(), GetCurrentChamberEncounter(), FirstWaveIndex > 0);
	}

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
	const bool bUseApproach = Round && CountdownStartWave < Round->GetChamberApproachCount();
	FVector TargetLocation = IsLinearCampaign()
		? LinearChamber->GetSpawnTransform(bUseApproach ? Round->GetChamberApproach(CountdownStartWave).GetRoomTag(TEXT("PlayerSpawn")) : FName(TEXT("PlayerSpawnPoint"))).GetLocation()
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
			? LinearChamber->FindRoomMarker(bUseApproach ? Round->GetChamberApproach(CountdownStartWave).GetRoomTag(TEXT("Bounds")) : FName(TEXT("RoomRoot")))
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

	Waves->CacheEnemySpawners();
	CurrentRoundIndex = RoundIndex;
	BossEntryHealth = 0.f;
	SetTutorialEnemyMovementLocked(RunDefinition->Rounds[RoundIndex].bIsTutorial);
	CurrentPhaseIndex = INDEX_NONE;
	CurrentPhaseName = NAME_None;
	Waves->ResetWave();
	TutorialEnemy.Reset();
	bWaitingForChamberEntry = false;
	RoundElapsedSeconds = 0.0f;
	IntermissionEndTimeSeconds = 0.0f;
	CountdownEndTimeSeconds = 0.0f;
	RunStats->StartSegment();
	RunStats->BindPlayer(Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)));
	if (IsLinearCampaign())
	{
		LinearChamber->MarkActive(CountdownStartWave == RunDefinition->Rounds[RoundIndex].GetChamberApproachCount());
	}
	SetRunState(ERLRunState::PlayingRound);
	StartWaveAndUpdates(CountdownStartWave);
}

void ARLGameModeBase::StartWaveAndUpdates(int32 WaveIndex)
{
	BeginWave(WaveIndex);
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
		RunStats->GetSegmentSeconds());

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
		const int32 NextIndex = Waves->GetIndex() + 1;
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
				Waves->Schedule(MirrorIntroSeconds);
			}
			else { BeginWave(NextIndex); }
		}
		return;
	}

	if (Waves->IsPending())
	{
		if (Waves->ConsumeIfReady())
		{
			BeginWave(Waves->GetIndex() + 1);
		}
		return;
	}

	CampaignVera->Update(*this);
	const int32 Alive = GetRemainingEnemyCount();
	if (Waves->GetIndex() >= 0 && Waves->GetIndex() < ApproachCount && RoundDefinition->ChamberEncounter == ERLChamberEncounter::Mirror &&
		RoundDefinition->GetChamberApproach(Waves->GetIndex()).bEnabled)
	{
		LinearChamber->UpdateMirrorPressure(Alive);
	}
	if (Waves->GetIndex() >= 0 && Waves->GetIndex() < ApproachCount &&
		LinearChamber->AwaitReinforcements(RoundDefinition->GetChamberApproach(Waves->GetIndex()), Alive, Waves->GetSpawners())) { return; }
	if (Alive > 0)
	{
		return;
	}

	const int32 ClearedWave = Waves->GetIndex();
	const bool bApproachCleared = ClearedWave >= 0 && ClearedWave < ApproachCount;
	if (bApproachCleared && LinearChamber->HasIntactApproachBarrier(RoundDefinition->GetChamberApproach(ClearedWave))) { return; }
	if (auto* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		if (auto* Disposal = Player->FindComponentByClass<URLSubjectDisposalComponent>())
		{
			Disposal->ClearEncounter(GetCurrentRoundNumber(), ClearedWave);
		}
	}
	if (bApproachCleared)
	{
		const auto& Approach = RoundDefinition->GetChamberApproach(ClearedWave);
		RunStats->EndAttempt(TEXT("clear"));
		LinearChamber->SetApproachCombatEnabled(Approach, false);
		ClearActiveProjectiles();
		FadeActiveRingAttacks();
		CombatPacing->ResetPacing();
		if (RoundDefinition->ContinuesInSameRoom(Waves->GetIndex()))
		{
			ScheduleNextApproach(*Waves, *LinearChamber, RoundDefinition->GetChamberApproach(ClearedWave + 1));
			return;
		}
		LinearChamber->OpenApproachRoute(Approach, Waves->GetIndex() + 1 == ApproachCount);
		CampaignVera->OpenRoute(ClearedWave, ClearedWave + 1 == ApproachCount);
		bWaitingForChamberEntry = true;
		return;
	}

	RunStats->EndAttempt(TEXT("clear"));
	ClearActiveProjectiles();
	if (RoundDefinition->bIsTutorial)
	{
		if (!bTutorialPairDeployed && bTutorialOnlyMode && !Waves->GetSpawners().IsEmpty())
		{
			bTutorialPairDeployed = true;
			if (auto* Spawner = Waves->GetSpawners()[0].Get())
			{
				SetTutorialEnemyMovementLocked(false);
				Spawner->SetMaxAliveEnemies(2);
				for (FName Tag : {FName("TrainFinal0"), FName("TrainFinal1")})
				{
					TArray<AActor*> Points;
					UGameplayStatics::GetAllActorsWithTag(this, Tag, Points);
					if (Points.IsEmpty()) { continue; }
					Spawner->SetNextSpawnTransform(Points[0]->GetActorTransform());
					Spawner->SpawnEnemy();
				}
				if (GetRemainingEnemyCount() > 0) { return; }
			}
		}
		FinishRound();
		return;
	}

	if (ApproachCount > 0 || RoundDefinition->bSingleWave ||
		Waves->GetIndex() + 1 >= Schedule->Waves.Num())
	{
		FinishRound();
		return;
	}

	const FRLWaveDefinition& CompletedWave = Schedule->Waves[Waves->GetIndex()];
	Waves->Schedule(FMath::Max(0.0f, CompletedWave.NextWaveDelaySeconds));
}

void ARLGameModeBase::BeginWave(int32 WaveIndex)
{
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	if (!RoundDefinition) { FinishRound(); return; }
	const FRLWaveLayout Layout(*RoundDefinition, WaveIndex, IsLinearCampaign());
	const bool bHasApproach = Layout.ApproachCount > 0;
	const int32 ScheduleWaveIndex = bHasApproach ? 0 : WaveIndex;
	const URLDifficultyScheduleDataAsset* Schedule = RoundDefinition->DifficultySchedule;
	if (!Schedule || !Schedule->Waves.IsValidIndex(ScheduleWaveIndex))
	{
		FinishRound();
		return;
	}

	URLArenaExperimentDataAsset* Experiment = Layout.bApproach ? nullptr : GetCurrentArenaExperiment();
	ArenaExperiment->Configure(Experiment, IsLinearCampaign() ? LinearChamber->GetActiveLevel() : nullptr);
	if (!ArenaExperiment->HasActiveExperiment()) { Experiment = nullptr; }
	const FRLChamberApproachDefinition& Approach = RoundDefinition->GetChamberApproach(Layout.bApproach ? WaveIndex : 0);
	FRLWaveDefinition WaveDefinition = Layout.bAuthoredApproach ? Approach.Wave : RLWaveDefinitionResolver::Resolve(
		Schedule->Waves[ScheduleWaveIndex], *RoundDefinition, GetRoundAttackFrequencyMultiplier(), Experiment);
	TArray<FRLChamberApproachSpawn> ApproachSpawns;
	if (Layout.bApproach)
	{
		if (!LinearChamber->GatherApproachSpawns(Approach, ApproachSpawns))
		{
			StopRun();
			return;
		}
		WaveDefinition.EnemyCount = ApproachSpawns.Num();
		if (Approach.Rule == ERLChamberApproachRule::CrossReturnRelay)
		{
			const int32 ReserveCount = LinearChamber->PrepareTwinRelay(Approach);
			if (ReserveCount < 2 || ApproachSpawns.Num() < 2) { StopRun(); return; }
			WaveDefinition.EnemyCount += ReserveCount;
		}
	}
	else if (bHasApproach)
	{
		WaveDefinition.WaveName = RoundDefinition->RoundName;
		WaveDefinition.DisplayName = RoundDefinition->DisplayName;
	}

	// Keep the complete wave capacity on spawners while only deploying the opening group.
	if (Layout.bBankRoom)
	{
		LinearChamber->PrepareBankRoom(ApproachSpawns);
		if (WaveIndex == 1) { WaveDefinition.EnemyCount = FMath::Min(10, WaveDefinition.EnemyCount); }
	}
	if (Layout.bAssault || (Layout.bAuthoredApproach && RoundDefinition->ChamberEncounter == ERLChamberEncounter::FinalBoss))
	{
		LinearChamber->SplitReinforcements(ApproachSpawns, RoundDefinition->ChamberEncounter == ERLChamberEncounter::FinalBoss ? WaveIndex : INDEX_NONE);
		WaveDefinition.RingAttack.ShotInterval = 0;
		WaveDefinition.RingAttack.Weight = 0;
		WaveDefinition.ProjectileRules.Reset();
	}
	if (Layout.bCoverCrossfire && !Layout.bApproach) { WaveDefinition.EnemyCount = 1; }
	if (Layout.bTwins) { WaveDefinition.EnemyCount = 2; }
	if (bHasApproach && !Layout.bApproach) { LinearChamber->MarkActive(); }

	const bool bTutorialRound = RoundDefinition->bIsTutorial;
	if (auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		Player->GetRunRewardComponent()->ResetCoreCharges();
		// Reinforcements stay in the current wave. Capture boss retry HP after healing.
		Player->RestoreHealth(Player->GetMaxHealth() - Player->GetCurrentHealth());
#if WITH_EDITOR
		if (GetWorld()->WorldType == EWorldType::PIE) { DebugWaveEntry = Player->GetActorTransform(); }
#endif
		if (Layout.bChamber && WaveIndex == Layout.ApproachCount && BossEntryHealth <= 0.f)
		{
			BossEntryTransform = Player->GetActorTransform();
			BossEntryHealth = Player->GetCurrentHealth();
		}
	}
	const int32 RequestedEnemyCount = Layout.bApproach ? ApproachSpawns.Num() :
		(bTutorialRound ? 1 : FMath::Max(1, WaveDefinition.EnemyCount));
	ApplyWaveDefinition(WaveDefinition, WaveIndex, RequestedEnemyCount);
	if (IsLinearCampaign() && !bTutorialRound) { CampaignVera->BeginWave(WaveIndex, !Layout.bApproach); }
	const FRLWaveDeployment Plan{Layout, *RoundDefinition, WaveDefinition, ApproachSpawns, *LinearChamber, *ArenaExperiment,
		Experiment, CurrentRoundIndex, WaveIndex, RequestedEnemyCount, IsLinearCampaign()};
	const auto Result = Waves->Deploy(Plan, TutorialEnemy);
	if (Result == ERLDeploymentResult::AbortRun) { StopRun(); return; }
	if (Result == ERLDeploymentResult::NoSpawner) { return; }

	if (IsLinearCampaign() && !bTutorialRound)
	{
		RunStats->BeginAttempt(GetCurrentRoundNumber(), WaveIndex + 1, !Layout.bApproach);
	}
	CombatPacing->Configure(RunDefinition->CleanupPacing,
		(Layout.bApproach && !Layout.bBankRoom &&
			(!Layout.bAuthoredApproach || Approach.Rule == ERLChamberApproachRule::Standard)) ||
		(!Layout.bChamber && !bTutorialRound && !RoundDefinition->EnemyClass));
	if (Layout.bCoverCrossfire && Layout.bApproach && RequestedEnemyCount > 0)
	{
		LinearChamber->BeginCrossfire(RoundDefinition->CoverCrossfire, true);
	}
}

void ARLGameModeBase::FinishRound()
{
	GetWorldTimerManager().ClearTimer(RoundUpdateTimerHandle);
	Waves->CancelTransition();
	const FRLRoundDefinition* RoundDefinition = GetCurrentRoundDefinition();
	if (!RoundDefinition)
	{
		SetRunState(ERLRunState::RunCompleted);
		return;
	}
	if (IsLinearCampaign())
	{
		CampaignVera->BossDefeated();
		LinearChamber->MarkCleared();
	}
	if (RoundDefinition->bIsTutorial)
	{
		if (IsLinearCampaign()) { RoundsCleared = GetCurrentRoundNumber(); }
		Waves->StopEnemySpawners();
		TutorialEnemy.Reset();
		SetTutorialEnemyMovementLocked(false);
		CleanupRoundActors(*RoundDefinition);
		BeginRewardSelection();
		return;
	}

	Waves->StopEnemySpawners();
	TutorialEnemy.Reset();
	SetTutorialEnemyMovementLocked(false);
	CleanupRoundActors(*RoundDefinition);
	if (!RoundDefinition->bIsTutorial)
	{
		RoundsCleared = FMath::Max(RoundsCleared, GetCurrentRoundNumber());
		if (IsLinearCampaign() && !IsEndlessRun())
		{
			const int32 Round = GetCurrentRoundNumber();
			RunStats->RecordCampaignClear(Round, GetRoundCount());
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
		// The fight and cleanup are complete. Leave the last blast visible before the cards cover it.
		const float RevealDelay = IsLinearCampaign() && RoundDefinition->ChamberEncounter == ERLChamberEncounter::Explosion
			? LinearChamber->GetReactorBreakupTimeLeft() : 0.f;
		if (RevealDelay > 0.f)
		{
			GetWorldTimerManager().SetTimer(RoundUpdateTimerHandle, this, &ThisClass::BeginRewardSelection, RevealDelay, false);
			return;
		}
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
	const FRLRoundDefinition* Round = GetCurrentRoundDefinition();
	if (IsLinearCampaign() && Round && !Round->bIsTutorial && Round->FixedRewards.Num() == 3)
	{
		TSet<ERLRunRewardType> Types;
		for (URLRunRewardDataAsset* Card : Round->FixedRewards)
		{
			if (!IsValid(Card) || !Card->bEnabled || !Card->HasValidEffect() || Card->Title.IsEmpty() ||
				Types.Contains(Card->RewardType)) { break; }
			Types.Add(Card->RewardType);
			PendingRewardChoices.Add(Card);
		}
		if (PendingRewardChoices.Num() == 3) { return; }
		PendingRewardChoices.Reset();
	}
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
		CampaignVera->ExitOpened();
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
	Waves->ApplyDifficulty(DifficultyPhase);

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
	Waves->SetWave(WaveDefinition, WaveIndex);
	OnWaveChanged.Broadcast(CurrentRoundIndex, Waves->GetIndex(), Waves->GetWaveName());
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Round %d began wave %d (%s) with %d enemies."),
		CurrentRoundIndex + 1,
		Waves->GetIndex() + 1,
		*Waves->GetWaveName().ToString(),
		RequestedEnemyCount);
}

bool ARLGameModeBase::FireTutorialBomb(ARLFixedTurret& Turret)
{
	if (!IsCurrentRoundTutorial() || RunState != ERLRunState::PlayingRound) { return false; }
	auto* Definition = FindTutorialProjectileDefinition(ERLProjectileBehavior::Explosive);
	// Reach the entrance along the diagonal lane before the five-second fuse expires.
	constexpr float TutorialBombSpeed = 400.f;
	return Definition && Turret.FireManualVolley(Definition, TutorialBombSpeed);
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
		Iterator->ReturnForCleanup();
	}
}

void ARLGameModeBase::FadeActiveRingAttacks()
{
	for (TActorIterator<ARLExpandingRingAttack> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		if (Iterator->IsPoolActive()) { Iterator->BeginFadeOut(); }
	}
}

void ARLGameModeBase::CleanupRoundActors(const FRLRoundDefinition& RoundDefinition, bool bForceClear)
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
	if (bForceClear || RoundDefinition.bClearProjectilesOnComplete)
	{
		FadeActiveRingAttacks();
		ClearActiveProjectiles();
	}

	if (bForceClear || RoundDefinition.bClearEnemiesOnComplete)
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

void ARLGameModeBase::ResetRunRecord()
{
	RunStats->ResetRun();
	RoundsCleared = 0;
}

void ARLGameModeBase::SetRunState(ERLRunState NewState)
{
	if (RunState == NewState)
	{
		return;
	}

	if (RunState == ERLRunState::PlayingRound) { RunStats->EndAttempt(TEXT("interrupted")); RunStats->SaveSegment(); }
	RunState = NewState;
	if (RunState != ERLRunState::PlayingRound) { bWaitingForChamberEntry = false; }
	if (RunState != ERLRunState::AwaitingExit) { ChamberExit->CloseExit(); }
	if (RunState != ERLRunState::PlayingRound) { CombatPacing->ResetPacing(); }
	if (RunState == ERLRunState::TutorialCompleted ||
		RunState == ERLRunState::RunCompleted || RunState == ERLRunState::GameOver)
	{
		RunStats->StopClock();
	}
	OnRunStateChanged.Broadcast(RunState, CurrentRoundIndex);
}

bool ARLGameModeBase::CanAimParry() const
{
	const auto* Round = GetCurrentRoundDefinition();
	return RunState == ERLRunState::PlayingRound && Round != nullptr;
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
