#include "Framework/RLCampaignVera.h"
#include "RLVeraDeath.h"
#include "RLVeraVictory.h"
#include "Data/RLRunDefinitionDataAsset.h"
#include "Data/RLVeraDialogue.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLGameInstance.h"
#include "Framework/RLPlayerSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/RLPlayerCharacter.h"
#include "UI/RLVeraCaption.h"
#include "TimerManager.h"

void URLCampaignVera::Cue(const UObject* Context, FName Row)
{
	UWorld* World = Context ? Context->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ARLGameModeBase>() : nullptr;
	if (Mode && Mode->CampaignDialogue && (Mode->GetRunState() == ERLRunState::PlayingRound || Row == TEXT("R02Retry")))
	{
		if (auto* Vera = Mode->FindComponentByClass<URLCampaignVera>()) { Vera->Receive(Row); }
	}
}

void URLCampaignVera::EnterRound(int32 Number, ERLChamberEncounter Encounter, bool bBossStart)
{
	ClearPending();
	if (Number <= Round)
	{
		GetWorld()->GetTimerManager().ClearTimer(VictoryTimer);
		bExitWaiting = false;
	}
	NextTrial = NAME_None;
	bFighting = false;
	bBossFight = false;
	bReaction = false;
	if (Round != Number)
	{
		LastBossDeathLine = NAME_None;
		RoundDeaths = BossDeaths = BlastDeaths = 0;
		PreviousRemaining = MAX_flt;
	}
	// Only the first entry in this campaign gets a greeting, never a checkpoint or room transition.
	const bool bFirstEntry = Round == 0;
	Round = Number;
	// VERA row prefixes identify authored encounters, independent of their position in the run.
	switch (Encounter)
	{
	case ERLChamberEncounter::Explosion: ScriptId = 1; break;
	case ERLChamberEncounter::Mirror: ScriptId = 2; break;
	case ERLChamberEncounter::OverloadRally: ScriptId = 3; break;
	case ERLChamberEncounter::CrossReturnTwins: ScriptId = 4; break;
	case ERLChamberEncounter::FinalBoss: ScriptId = 5; break;
	default: ScriptId = 0; break;
	}
	if (bBossStart) { return; }
	float EntryWait = 2.f;
	if (bFirstEntry)
	{
		const auto* Mode = CastChecked<ARLGameModeBase>(GetOwner());
		auto* Game = GetWorld()->GetGameInstance<URLGameInstance>();
		const auto* Record = Game ? Game->GetPlayerRecord() : nullptr;
		if (Record && URLVeraDialogue::PlaySubjectGreeting(this, Mode->DeathCountDialogue, Record->GetSubjectNumber()))
		{
			EntryWait = 8.f;
			LastLine = GetWorld()->GetTimeSeconds();
			UE_LOG(LogTemp, Display, TEXT("VERA subject: %04d"), Record->GetSubjectNumber());
		}
	}
	switch (ScriptId)
	{
	case 1: Say(TEXT("R01Intake"), EntryWait); break;
	case 2: Say(TEXT("R02Entry"), EntryWait); break;
	case 3: Say(TEXT("R03Entry"), EntryWait); break;
	}
}

void URLCampaignVera::BeginWave(int32 Index, bool bBoss)
{
	if (Round < 1 || Round > 5) { return; }
	WaveStart = GetWorld()->GetTimeSeconds();
	bFighting = true;
	bReaction = bFloor = bHit = false;
	QuietSince = -1.;
	bBossFight = bBoss;
	if (bBoss)
	{
		if (auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			PreviousPlayerHealth = Player->GetCurrentHealth();
			Player->OnHealthChanged.AddUniqueDynamic(this, &ThisClass::TrackBossHealth);
		}
		if (!NextTrial.IsNone())
		{
			// Use a one-time boss hint as the comment, not a second broadcast.
			FName Hint;
			if (ScriptId == 1 && BlastDeaths >= 2 && bBlastDeath) { Hint = TEXT("R01Retry"); }
			if (ScriptId == 2 && bMirrorDeath) { Hint = TEXT("R02Retry"); }
			if (ScriptId == 3 && bLateDeath) { Hint = TEXT("R03RetryLate"); }
			else if (ScriptId == 3 && bImproving) { Hint = TEXT("R03Retry"); }
			if (!Hint.IsNone() && !Heard.Contains(Hint)) { NextTrial = Hint; }
			ResumeCheckpoint();
		}
		bBlastDeath = bMirrorDeath = bLateDeath = false;
		FinalFail = -100.;
	}
	else if (ScriptId == 3 && Index == 2) { Say(TEXT("R03Succession")); }
}

bool URLCampaignVera::IsDueling() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const auto* Focus = Player ? Player->FindComponentByClass<URLRallyFocusComponent>() : nullptr;
	return Focus && Focus->IsDueling();
}

void URLCampaignVera::TrackBossHealth(float Health, float MaxHealth)
{
	if (!bBossFight || !bFighting) { return; }
	bHit |= Health < PreviousPlayerHealth;
	PreviousPlayerHealth = Health;
}

void URLCampaignVera::Update(ARLGameModeBase& Mode)
{
	if (!bFighting || !Mode.CampaignDialogue) { return; }
	if (ScriptId == 1 && !bBossFight && !Heard.Contains(TEXT("R01Knock")) && !Heard.Contains(TEXT("R01Reply")))
	{
		CheckKnock(Mode);
	}
}

void URLCampaignVera::OpenRoute(int32 Index, bool bNextIsBoss)
{
	bFighting = false;
	if (ScriptId == 1)
	{
		if (bNextIsBoss) { Say(TEXT("R01Boss"), 4.f); }
		else if (!Index) { Say(TEXT("R01Contact"), 5.f); }
		else if (bFloor && !bReaction) { Say(TEXT("R01Floor")); }
	}
	if (ScriptId == 2 && bNextIsBoss)
	{
		Say(Heard.Contains(TEXT("R01Contact")) ? TEXT("R02Notice") : TEXT("R02NoticeAlt"), 4.f);
	}
	if (ScriptId == 3)
	{
		if (bNextIsBoss) { Say(TEXT("R03Boss"), 4.f); }
		else if (!Index) { Say(TEXT("R03Ring"), 4.f); }
	}
}

void URLCampaignVera::PlayerDied(int32 PeakCombo)
{
	ClearPending();
	if (!bFighting) { return; }
	bFighting = false;
	bool bClose = false;
	if (bBossFight)
	{
		++BossDeaths;
		LastBossDeathLine = NAME_None;
		bLateDeath = GetWorld()->GetTimeSeconds() - FinalFail < 6.;
		if (auto* Boss = CastChecked<ARLGameModeBase>(GetOwner())->GetChamberBoss())
		{
			if (auto* Health = Boss->FindComponentByClass<URLHealthComponent>())
			{
				const float Remaining = Health->GetCurrentHealth();
				bClose = Remaining > 0.f && Remaining <= Health->GetMaxHealth() * .1f;
				bImproving = BossDeaths >= 2 && Remaining < PreviousRemaining;
				PreviousRemaining = FMath::Min(PreviousRemaining, Remaining);
			}
		}
	}
	int64 DeathCount = 0;
	if (auto* Game = GetWorld()->GetGameInstance<URLGameInstance>())
	{
		if (const auto* Record = Game->GetPlayerRecord()) { DeathCount = Record->TotalDeaths; }
		if (auto* Caption = Game->VeraCaption.Get()) { Caption->RemoveFromParent(); }
	}
	const RLVeraDeath::FAttempt Attempt{Round, ++RoundDeaths, bBossFight ? BossDeaths : 0,
		PeakCombo, GetWorld()->GetTimeSeconds() - WaveStart, bClose};
	const FName Row = RLVeraDeath::Select(Attempt, RecentDeaths, FMath::FRand());
	NextTrial = RLVeraDeath::RetryComment(Attempt, RecentTrials, FMath::FRand());
	if (DeathCount > 0 || !Row.IsNone())
	{
		GetWorld()->GetTimerManager().SetTimer(PendingTimer,
			FTimerDelegate::CreateUObject(this, &ThisClass::PlayDeathLine, Row, DeathCount), .6f, false);
	}
}

void URLCampaignVera::ResumeCheckpoint()
{
	ClearPending();
	if (NextTrial.IsNone()) { return; }
	const FName Comment = NextTrial;
	NextTrial = NAME_None;
	PlayTrial(Comment);
}

void URLCampaignVera::PlayTrial(FName Comment)
{
	const auto* Mode = CastChecked<ARLGameModeBase>(GetOwner());
	auto* Game = GetWorld()->GetGameInstance<URLGameInstance>();
	const auto* Record = Game ? Game->GetPlayerRecord() : nullptr;
	auto* Counts = Mode->DeathCountDialogue.Get();
	if (!Record || !Counts) { return; }
	if (bBossFight)
	{
		// Boss retries skip the countdown. Finish the loss announcement without delaying combat.
		if (!bFighting || Mode->GetRunState() != ERLRunState::PlayingRound) { return; }
		if (Game->VeraCaption.IsValid())
		{
			if (GetWorld()->GetTimeSeconds() - WaveStart < 6.)
			{
				GetWorld()->GetTimerManager().SetTimer(PendingTimer,
					FTimerDelegate::CreateUObject(this, &ThisClass::PlayTrial, Comment), .15f, false);
			}
			return;
		}
	}
	const auto* Tail = Counts->FindRow<FRLVeraLine>(Comment, TEXT("Trial"), false);
	const bool bHint = !Tail && Mode->CampaignDialogue;
	if (bHint) { Tail = Mode->CampaignDialogue->FindRow<FRLVeraLine>(Comment, TEXT("Trial hint"), false); }
	if (!URLVeraDialogue::PlayRetryTrial(this, Counts, Record->GetSubjectNumber(), Tail)) { return; }
	LastLine = GetWorld()->GetTimeSeconds();
	if (bHint && Tail) { Heard.Add(Comment); }
	else
	{
		RecentTrials.Add(Comment);
		if (RecentTrials.Num() > 2) { RecentTrials.RemoveAt(0); }
	}
	UE_LOG(LogTemp, Display, TEXT("VERA trial: %d, comment=%s, boss=%d"), Record->GetSubjectNumber(), *Comment.ToString(), bBossFight);
}

void URLCampaignVera::PlayDeathLine(FName Row, int64 DeathCount)
{
	auto* Mode = CastChecked<ARLGameModeBase>(GetOwner());
	if (bFighting || (Mode->GetRunState() != ERLRunState::GameOver &&
		Mode->GetRunState() != ERLRunState::PlayingRound)) { return; }
	const auto* Reaction = Mode->CampaignDialogue && !Row.IsNone()
		? Mode->CampaignDialogue->FindRow<FRLVeraLine>(Row, TEXT("Death reaction"), false) : nullptr;
	// Let a quick checkpoint retry skip the old quip instead of cutting it off mid-word.
	const bool bWaitForResults = !bBossFight && DeathCount > 0 && DeathCount <= 9999 && Reaction;
	const bool bCounted = URLVeraDialogue::PlayDeathCount(this, Mode->DeathCountDialogue, DeathCount,
		bWaitForResults ? nullptr : Reaction);
	if (bCounted && bWaitForResults)
	{
		GetWorld()->GetTimerManager().SetTimer(PendingTimer,
			FTimerDelegate::CreateUObject(this, &ThisClass::PlayDeathLine, Row, int64(0)), 3.3f, false);
		Reaction = nullptr;
	}
	if (!bCounted && (!Reaction || !URLVeraDialogue::PlayVeraLine(this, Mode->CampaignDialogue, Row))) { return; }
	if (Reaction && Reaction->Voice.IsValid())
	{
		if (bBossFight) { LastBossDeathLine = Row; }
		RecentDeaths.Add(Row);
		if (RecentDeaths.Num() > 5) { RecentDeaths.RemoveAt(0); }
	}
	LastLine = GetWorld()->GetTimeSeconds();
	if (DeathCount > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("VERA death: %s, total=%lld, counted=%d"), *Row.ToString(), DeathCount, bCounted);
	}
	else { UE_LOG(LogTemp, Display, TEXT("VERA death reaction: %s"), *Row.ToString()); }
}

void URLCampaignVera::BossDefeated()
{
	if (!bBossFight || !bFighting) { return; }
	bFighting = bBossFight = false;
	ClearPending();
	// FinishRound restores health immediately after this callback.
	const auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bClose = Player && Player->GetCurrentHealth() <= .1f * Player->GetMaxHealth();
	const FName Row = RLVeraVictory::Select(Round, BossDeaths, bHit, bClose, LastBossDeathLine, ScriptId);
	bExitWaiting = false;
	GetWorld()->GetTimerManager().SetTimer(VictoryTimer,
		FTimerDelegate::CreateUObject(this, &ThisClass::PlayVictory, Row), 1.2f, false);
}

void URLCampaignVera::PlayVictory(FName Row)
{
	GetWorld()->GetTimerManager().ClearTimer(VictoryTimer);
	auto* Mode = CastChecked<ARLGameModeBase>(GetOwner());
	if (URLVeraDialogue::PlayVeraLine(this, Mode->CampaignDialogue.Get(), Row))
	{
		LastLine = GetWorld()->GetTimeSeconds();
		UE_LOG(LogTemp, Display, TEXT("VERA victory: %s"), *Row.ToString());
	}
	if (bExitWaiting)
	{
		bExitWaiting = false;
		ExitOpened();
	}
}

void URLCampaignVera::ExitOpened()
{
	if (ScriptId == 3)
	{
		if (GetWorld()->GetTimerManager().TimerExists(VictoryTimer))
		{
			bExitWaiting = true;
			return;
		}
		Say(Heard.Contains(TEXT("R01Contact")) ? TEXT("R03Contact") : TEXT("R03ContactAlt"), 7.f);
	}
}

void URLCampaignVera::Receive(FName Row)
{
	if (ScriptId < 1 || ScriptId > 3 || !Row.ToString().StartsWith(FString::Printf(TEXT("R%02d"), ScriptId))) { return; }
	// Death may arrive inside TakeDamage, before the projectile callback returns.
	if (Row == TEXT("R02Retry")) { bMirrorDeath = bBossFight; return; }
	if (Row == TEXT("R01Retry"))
	{
		if (bBossFight && !bBlastDeath) { ++BlastDeaths; bBlastDeath = true; }
		return;
	}
	if (!bFighting) { return; }
	if (Row == TEXT("R03RetryLate")) { FinalFail = GetWorld()->GetTimeSeconds(); return; }
	if (Row == TEXT("R01Floor")) { bFloor = true; return; }
	if (Row == TEXT("R01Reply") && Heard.Contains(TEXT("R01Knock"))) { return; }
	if (Row == TEXT("R03Stagger")) { FinalFail = -100.; }
	// Misplays arrive before the duel releases focus on this frame.
	const bool bAfterDuel = Row == TEXT("R03Hold") || Row == TEXT("R03Feint");
	Say(Row, Row == TEXT("R02Sniper") ? 3.f : (bAfterDuel ? 1.5f : 0.f));
}

void URLCampaignVera::ClearPending()
{
	GetWorld()->GetTimerManager().ClearTimer(PendingTimer);
	Pending = NAME_None;
}

void URLCampaignVera::TryPending()
{
	if (GetWorld()->GetTimeSeconds() >= Expires) { ClearPending(); return; }
	Say(Pending);
}

void URLCampaignVera::Say(FName Row, float WaitSeconds)
{
	if (Row.IsNone() || Heard.Contains(Row)) { return; }
	auto* Table = CastChecked<ARLGameModeBase>(GetOwner())->CampaignDialogue.Get();
	const auto* Line = Table ? Table->FindRow<FRLVeraLine>(Row, TEXT("CampaignVera"), false) : nullptr;
	if (!Line) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bReactionLine = Line->Priority == 10;
	const bool bUrgent = Row == TEXT("R03Punish") || Row == TEXT("R03Stagger") || Row == TEXT("R01Stagger");
	if (bReactionLine && (bReaction || !Pending.IsNone() || Now - LastLine < 6.)) { return; }
	const bool bWaitForFocus = ScriptId == 3 && !bUrgent && IsDueling();
	auto* Game = GetWorld()->GetGameInstance<URLGameInstance>();
	if (!Game) { return; }
	if (!bUrgent && (bWaitForFocus || Game->VeraCaption.IsValid() || Now - LastLine < 2.))
	{
		if (WaitSeconds > 0.f && (Pending.IsNone() || Row != TEXT("R03Feint")))
		{
			Pending = Row;
			Expires = Now + WaitSeconds;
			GetWorld()->GetTimerManager().SetTimer(PendingTimer, this, &ThisClass::TryPending, .2f, true);
		}
		return;
	}
	if (Pending == Row) { ClearPending(); }
	if (URLVeraDialogue::PlayVeraLine(this, Table, Row))
	{
		Heard.Add(Row);
		LastLine = Now;
		bReaction |= bReactionLine;
		UE_LOG(LogTemp, Display, TEXT("VERA campaign: %s"), *Row.ToString());
	}
}
