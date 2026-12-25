#include "Framework/RLRunStatsComponent.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLGameInstance.h"
#include "Framework/RLPlayerSaveGame.h"
#include "Player/RLPlayerCharacter.h"
#include "Engine/World.h"

void URLRunStatsComponent::BindPlayer(ARLPlayerCharacter* Player)
{
	if (BoundPlayer.Get() != Player)
	{
		if (auto* Previous = BoundPlayer.Get())
		{
			Previous->OnParryChainChanged.RemoveDynamic(this, &ThisClass::HandleParryChainChanged);
			Previous->OnParryComboChanged.RemoveDynamic(this, &ThisClass::RecordParry);
		}
		BoundPlayer = Player;
		if (Player)
		{
			Player->OnParryChainChanged.AddUniqueDynamic(this, &ThisClass::HandleParryChainChanged);
			Player->OnParryComboChanged.AddUniqueDynamic(this, &ThisClass::RecordParry);
		}
	}
	if (Player) { HandleParryChainChanged(Player->GetParryComboCount()); }
}

void URLRunStatsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndAttempt(TEXT("interrupted"));
	BindPlayer(nullptr);
	Super::EndPlay(EndPlayReason);
}

void URLRunStatsComponent::HandleParryChainChanged(int32 Count)
{
	BestCombo = FMath::Max(BestCombo, Count);
}

void URLRunStatsComponent::RecordParry(int32 Combo, int32 MultiCount, int32 Enhancement, bool bPerfect, bool bClose)
{
	// Combo resets, level changes and perfect rolls also broadcast, with no parried shots.
	const auto* Mode = GetOwner<ARLGameModeBase>();
	if (MultiCount <= 0 || !Mode || Mode->GetRunState() != ERLRunState::PlayingRound) { return; }
	AttemptPeakCombo = FMath::Max(AttemptPeakCombo, FMath::Max(1, Combo));
	if (auto* Instance = GetWorld()->GetGameInstance<URLGameInstance>())
	{
		auto* Record = Instance->GetPlayerRecord();
		++Record->SuccessfulParries;
		if (bPerfect) { ++Record->PerfectParries; }
	}
}

void URLRunStatsComponent::RecordBossDeath(int32 Round)
{
	if (auto* Instance = GetWorld()->GetGameInstance<URLGameInstance>())
	{
		++Instance->GetPlayerRecord()->BossDeaths.FindOrAdd(Round);
	}
}

void URLRunStatsComponent::RecordCampaignClear(int32 Round, int32 RoundCount)
{
	if (Round == CampaignClears + 1) { ++CampaignClears; }
	if (auto* Instance = GetWorld()->GetGameInstance<URLGameInstance>())
	{
		Instance->GetPlayerRecord()->RecordClear(Round, CampaignClears == RoundCount ? GetElapsedSeconds() : 0.0);
	}
}

void URLRunStatsComponent::StartSegment()
{
	SegmentStartTimeSeconds = GetWorld()->GetTimeSeconds();
}

float URLRunStatsComponent::GetSegmentSeconds() const
{
	return GetWorld()->GetTimeSeconds() - SegmentStartTimeSeconds;
}

void URLRunStatsComponent::SaveSegment()
{
	if (auto* Instance = GetWorld()->GetGameInstance<URLGameInstance>())
	{
		if (auto* Record = Instance->GetPlayerRecord())
		{
			Record->PlaySeconds += FMath::Max(0.0, GetWorld()->GetTimeSeconds() - SegmentStartTimeSeconds);
			Record->BestCombo = FMath::Max(Record->BestCombo, BestCombo);
			Instance->SavePlayerRecord();
		}
	}
}

void URLRunStatsComponent::BeginAttempt(int32 Round, int32 Wave, bool bBoss)
{
	AttemptPeakCombo = 0;
	EndAttempt(TEXT("interrupted"));
	if (const auto* Player = BoundPlayer.Get())
	{
		Playtest.Begin(this, Round, Wave, bBoss, Player->GetCurrentHealth());
		if (Player->IsInvincibilityEnabled()) { FRLPlaytest::Event(this, TEXT("debug_invincible")); }
	}
}

void URLRunStatsComponent::EndAttempt(const TCHAR* Result)
{
	Playtest.End(this, Result, BoundPlayer.IsValid() ? BoundPlayer->GetCurrentHealth() : -1.f);
}

void URLRunStatsComponent::ResetRun()
{
	EndAttempt(TEXT("interrupted"));
	Playtest = FRLPlaytest{};
	CampaignClears = 0;
	RunStartTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	RunEndTimeSeconds = 0.f;
	BestCombo = 0;
}

void URLRunStatsComponent::StopClock()
{
	if (RunEndTimeSeconds <= 0.f && GetWorld()) { RunEndTimeSeconds = GetWorld()->GetTimeSeconds(); }
}

void URLRunStatsComponent::ResumeClock()
{
	if (RunEndTimeSeconds > 0.f)
	{
		RunStartTimeSeconds += GetWorld()->GetTimeSeconds() - RunEndTimeSeconds;
		RunEndTimeSeconds = 0.f;
	}
}

float URLRunStatsComponent::GetElapsedSeconds() const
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
