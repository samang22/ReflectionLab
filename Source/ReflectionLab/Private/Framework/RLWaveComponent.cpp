#include "Framework/RLWaveComponent.h"

#include "Data/RLArenaExperimentDataAsset.h"
#include "Data/RLDifficultyScheduleDataAsset.h"
#include "Data/RLRunDefinitionDataAsset.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemySpawner.h"
#include "Enemies/RLRobotMinionCharacter.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/RLArenaExperimentComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Player/Components/RLHealthComponent.h"

FRLWaveLayout::FRLWaveLayout(const FRLRoundDefinition& Round, int32 WaveIndex, bool bLinear)
{
	const auto Encounter = Round.ChamberEncounter;
	ApproachCount = bLinear ? Round.GetChamberApproachCount() : 0;
	bApproach = WaveIndex < ApproachCount;
	bAuthoredApproach = bApproach && Round.GetChamberApproach(WaveIndex).bEnabled;
	bBankRoom = bAuthoredApproach && Encounter == ERLChamberEncounter::Mirror;
	bAssault = bAuthoredApproach && Encounter == ERLChamberEncounter::Explosion;
	bTwins = !bApproach && bLinear && Encounter == ERLChamberEncounter::CrossReturnTwins;
	bCoverCrossfire = ApproachCount > 0 && Encounter == ERLChamberEncounter::Cover;
	bChamber = bLinear && !Round.bIsTutorial;
}

void URLWaveComponent::CacheEnemySpawners()
{
	EnemySpawners.Reset();
	for (TActorIterator<ARLEnemySpawner> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		EnemySpawners.Add(*Iterator);
	}
}

void URLWaveComponent::StopEnemySpawners()
{
	for (const TWeakObjectPtr<ARLEnemySpawner>& SpawnerPtr : EnemySpawners)
	{
		if (ARLEnemySpawner* Spawner = SpawnerPtr.Get())
		{
			Spawner->StopSpawning();
		}
	}
}

void URLWaveComponent::ApplyDifficulty(const FRLDifficultyPhase& DifficultyPhase)
{
	for (const TWeakObjectPtr<ARLEnemySpawner>& SpawnerPtr : EnemySpawners)
	{
		if (ARLEnemySpawner* Spawner = SpawnerPtr.Get())
		{
			Spawner->ApplyDifficultyPhase(DifficultyPhase);
		}
	}
}

void URLWaveComponent::ResetWave()
{
	CurrentIndex = INDEX_NONE;
	WaveName = NAME_None;
	CancelTransition();
}

void URLWaveComponent::SetWave(const FRLWaveDefinition& Wave, int32 Index)
{
	CurrentIndex = Index;
	WaveName = Wave.WaveName;
	DisplayName = Wave.DisplayName.IsEmpty() ? FText::FromName(WaveName) : Wave.DisplayName;
}

void URLWaveComponent::Schedule(float Delay)
{
	PendingStart = static_cast<float>(GetWorld()->GetTimeSeconds() + Delay);
}

bool URLWaveComponent::ConsumeIfReady()
{
	if (!IsPending() || GetWorld()->GetTimeSeconds() < PendingStart.GetValue()) { return false; }
	CancelTransition();
	return true;
}

ERLDeploymentResult URLWaveComponent::Deploy(const FRLWaveDeployment& Plan, TWeakObjectPtr<ARLEnemyCharacter>& TutorialEnemy)
{
	const auto* RoundDefinition = &Plan.Round;
	const auto& WaveDefinition = Plan.Wave;
	const auto ApproachSpawns = Plan.Spawns;
	const int32 WaveIndex = Plan.WaveIndex;
	const int32 RequestedEnemyCount = Plan.Count;
	auto* Experiment = Plan.Experiment;
	const auto Encounter = RoundDefinition->ChamberEncounter;
	const auto& Layout = Plan.Layout;
	const auto& Approach = RoundDefinition->GetChamberApproach(Layout.bApproach ? WaveIndex : 0);
	const bool bHasApproach = Layout.ApproachCount > 0;
	const bool bTutorialRound = RoundDefinition->bIsTutorial;
	TArray<ARLEnemySpawner*> ValidSpawners;
	for (const TWeakObjectPtr<ARLEnemySpawner>& SpawnerPtr : EnemySpawners)
	{
		if (ARLEnemySpawner* Spawner = SpawnerPtr.Get())
		{
			Spawner->ConfigureWave(WaveDefinition);
			Spawner->SetRoundEnemyClass(!Layout.bApproach && !RoundDefinition->bIsTutorial
				? RoundDefinition->EnemyClass : TSubclassOf<ARLEnemyCharacter>());
			ValidSpawners.Add(Spawner);
		}
	}

	if (RequestedEnemyCount > 0 && ValidSpawners.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("Cannot begin wave: no enemy spawners are available."));
		return bHasApproach ? ERLDeploymentResult::AbortRun : ERLDeploymentResult::NoSpawner;
	}

	int32 SpawnedEnemyCount = 0;
	ARLCrossReturnBoss* LeftTwin = nullptr;
	ARLCrossReturnBoss* RightTwinBoss = nullptr;
	TArray<ARLEnemyCharacter*, TInlineAllocator<4>> ApproachEnemies;
	for (int32 EnemyIndex = 0; EnemyIndex < RequestedEnemyCount; ++EnemyIndex)
	{
		const bool bSpecialEnemy = Layout.bApproach && ApproachSpawns[EnemyIndex].bUsesSpecialClass;
		bool bSpawned = false;
		for (int32 Attempt = 0; Attempt < ValidSpawners.Num(); ++Attempt)
		{
			const int32 SpawnerIndex = (EnemyIndex + Attempt) % ValidSpawners.Num();
			if (Layout.bApproach)
			{
				// Rally leaders and successors share mesh-only scaling in StartRally.
				ValidSpawners[SpawnerIndex]->SetNextSpawnTransform(ApproachSpawns[EnemyIndex].Transform);
			}
			else if (bTutorialRound && !Plan.bLinear)
			{
				for (TActorIterator<AActor> It(GetWorld()); It; ++It)
				{
					if (!It->ActorHasTag(TEXT("TrainShooter1"))) { continue; }
					ValidSpawners[SpawnerIndex]->SetNextSpawnTransform(It->GetActorTransform());
					break;
				}
			}
			else if (Plan.bLinear)
			{
				const bool bBoss = bTutorialRound || EnemyIndex == RequestedEnemyCount - 1;
				const FName SpawnTag = Layout.bTwins ? (EnemyIndex == 0 ? TEXT("BossSpawnPoint") : TEXT("TwinRightSpawn"))
					: bBoss ? TEXT("BossSpawnPoint") : TEXT("EnemySpawnPoint");
				const int32 MarkerIndex = bBoss || Layout.bTwins ? 0 : EnemyIndex;
				ValidSpawners[SpawnerIndex]->SetNextSpawnTransform(
					Plan.Chamber.GetSpawnTransform(SpawnTag, MarkerIndex));
			}
			else if (Experiment && (Experiment->Type == ERLArenaExperimentType::Crossfire ||
				Experiment->Type == ERLArenaExperimentType::MirrorArena ||
				(Experiment->Type == ERLArenaExperimentType::AccelerationField && Experiment->Acceleration.bEnableReturnBarriers)))
			{
				FTransform ExperimentSpawn;
				if (!Plan.Arena.FindTeamSpawn(EnemyIndex, RequestedEnemyCount, ExperimentSpawn)) { continue; }
				ValidSpawners[SpawnerIndex]->SetNextSpawnTransform(ExperimentSpawn);
			}
			const bool bSupportSpawn = Experiment && Experiment->Type == ERLArenaExperimentType::SupportNetwork && EnemyIndex == 0;
			if (bSupportSpawn) { ValidSpawners[SpawnerIndex]->SetRoundEnemyClass(Experiment->Support.SupportEnemyClass); }
			if (bSpecialEnemy) { ValidSpawners[SpawnerIndex]->SetRoundEnemyClass(Approach.SpecialEnemyClass); }
			ARLEnemyCharacter* SpawnedEnemy = ValidSpawners[SpawnerIndex]->SpawnEnemy();
			if (bSupportSpawn || bSpecialEnemy) { ValidSpawners[SpawnerIndex]->SetRoundEnemyClass(nullptr); }
			if (SpawnedEnemy)
			{
				if (Experiment) { Plan.Arena.RegisterEnemy(SpawnedEnemy, EnemyIndex); }
				++SpawnedEnemyCount;
				if (Layout.bApproach) { ApproachEnemies.Add(SpawnedEnemy); }
				if (Layout.bAuthoredApproach && Encounter == ERLChamberEncounter::FinalBoss)
				{
					const auto* Marker = ApproachSpawns[EnemyIndex].Marker.Get();
					if (Marker && Marker->ActorHasTag(TEXT("RL.LaserGuard")))
					{
						SpawnedEnemy->FindComponentByClass<URLEnemyShieldComponent>()->InitLaserGuard();
						SpawnedEnemy->SetTutorialMovementLocked(true);
					}
					else if (Marker && Marker->ActorHasTag(TEXT("RL.Armored")))
					{
						SpawnedEnemy->FindComponentByClass<URLEnemyShieldComponent>()->Reinforce();
					}
				}
				if (Layout.bAssault) { Plan.Chamber.ConfigureAssaultEnemy(*SpawnedEnemy, ApproachSpawns[EnemyIndex].Marker.Get(), EnemyIndex); }
				if (Layout.bBankRoom)
				{
					Plan.Chamber.ConfigureBankEnemy(*SpawnedEnemy, ApproachSpawns[EnemyIndex].Marker.Get(),
						WaveDefinition.DefaultProjectileDefinition);
				}
				if (bSpecialEnemy)
				{
					if (auto* Minion = Cast<ARLRobotMinionCharacter>(SpawnedEnemy)) { Minion->StartWithPracticeLaser(ApproachSpawns.IsValidIndex(EnemyIndex) ? ApproachSpawns[EnemyIndex].Marker.Get() : nullptr); }
				}
				if (!Layout.bAuthoredApproach && !bTutorialRound && (Layout.bApproach || !RoundDefinition->EnemyClass) && RoundDefinition->bOverrideEnemyHealth)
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
				if (Layout.bTwins)
				{
					(EnemyIndex == 0 ? LeftTwin : RightTwinBoss) = Cast<ARLCrossReturnBoss>(SpawnedEnemy);
				}
				else if (Layout.bChamber && !Layout.bApproach && EnemyIndex == RequestedEnemyCount - 1)
				{
					if (Encounter != ERLChamberEncounter::FinalBoss)
					{
						SpawnedEnemy->FindComponentByClass<URLHealthComponent>()->InitializeHealth(
							FMath::Max(1.0f, RoundDefinition->ChamberBossHealth));
					}
					Plan.Chamber.BeginEncounter(Encounter, SpawnedEnemy);
					if (Layout.bCoverCrossfire) { Plan.Chamber.BeginCrossfire(RoundDefinition->CoverCrossfire, false); }
				}
				else if (Layout.bChamber && !Layout.bApproach && Encounter == ERLChamberEncounter::Explosion)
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

	if (Layout.bTwins)
	{
		if (LeftTwin && RightTwinBoss)
		{
			LeftTwin->FindComponentByClass<URLHealthComponent>()->InitializeHealth(
				FMath::Max(1.0f, RoundDefinition->ChamberBossHealth));
			Plan.Chamber.BeginTwinEncounter(*LeftTwin, *RightTwinBoss);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("Twin encounter requires two valid cross-return bosses."));
			return ERLDeploymentResult::AbortRun;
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
		if (bHasApproach && (Layout.bAuthoredApproach || SpawnedEnemyCount == 0))
		{
			return ERLDeploymentResult::AbortRun;
		}
	}
	if (Layout.bAuthoredApproach)
	{
		bool bConfigured = true;
		switch (ApproachEnemies.IsEmpty() ? ERLChamberApproachRule::Standard : Approach.Rule)
		{
		case ERLChamberApproachRule::Rally:
			bConfigured = URLChamberPracticeComponent::StartRallyGroup(
				MakeArrayView(ApproachEnemies), WaveDefinition.DefaultProjectileDefinition, WaveIndex > 0,
				RoundDefinition->ContinuesInSameRoom(WaveIndex - 1), Approach.RoomTagPrefix == TEXT("RallyReactor"));
			break;
		case ERLChamberApproachRule::CrossReturn:
		case ERLChamberApproachRule::CrossReturnRelay:
		{
			using EGroup = URLChamberPracticeComponent::ECrossGroup;
			EGroup Group = Approach.Rule == ERLChamberApproachRule::CrossReturnRelay ? EGroup::RelayOpening : EGroup::Standard;
			if (Approach.RoomTagPrefix == TEXT("TwinSync"))
			{
				Group = RoundDefinition->ContinuesInSameRoom(WaveIndex - 1) ? EGroup::Synchronized : EGroup::Asymmetric;
			}
			bConfigured = ApproachEnemies.IsValidIndex(1) && URLChamberPracticeComponent::StartCrossReturn(
				*ApproachEnemies[0], *ApproachEnemies[1], WaveIndex > 0, Plan.Chamber.GetChargeMaterial(),
				MakeArrayView(ApproachEnemies), Group);
			break;
		}
		default:
			break;
		}
		if (!bConfigured)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not configure required practice in round %d."), Plan.RoundIndex + 1);
			return ERLDeploymentResult::AbortRun;
		}
		Plan.Chamber.SetApproachCombatEnabled(Approach, true);
	}
	if (Layout.bApproach) { Plan.Chamber.TrackApproachEnemies(ApproachEnemies); }
	return ERLDeploymentResult::Ready;
}
