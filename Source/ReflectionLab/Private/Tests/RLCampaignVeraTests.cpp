#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Data/RLVeraDialogue.h"
#include "Data/RLVeraNumbers.h"
#include "Framework/RLPlayerSaveGame.h"
#include "Editor.h"
#include "../Framework/RLVeraDeath.h"
#include "../Framework/RLVeraVictory.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLCampaignVera.h"
#include "Framework/RLGameInstance.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/RLVeraCaption.h"

namespace
{
class FCheckCampaignVera : public IAutomationLatentCommand
{
public:
	explicit FCheckCampaignVera(FAutomationTestBase* InTest) : Test(InTest) {}
	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 40.)
		{
			Test->AddError(TEXT("Expected voiced campaign intro and first corridor. Enable audio and disable Start From Boss."));
			return true;
		}
		UWorld* World = GEditor->PlayWorld;
		auto* Mode = World ? World->GetAuthGameMode<ARLGameModeBase>() : nullptr;
		auto* Game = World ? World->GetGameInstance<URLGameInstance>() : nullptr;
		if (!Mode || !Game || Mode->GetRunState() != ERLRunState::PlayingRound) { return false; }
		if (!Test->TestNotNull(TEXT("Campaign table on game mode"), Mode->CampaignDialogue.Get())) { return true; }
		const int32 Round = Mode->GetCurrentRoundNumber();
		if (!Test->TestTrue(TEXT("Voiced campaign chambers"), Round == 1 || Round == 2 || Round == 4)) { return true; }
		const FString Prefix = Mode->CampaignDialogue->GetPathName() + TEXT(":");
		const TCHAR* Intro = Round == 1 ? TEXT("R01Intake") : Round == 4 ? TEXT("R02Entry") : TEXT("R03Entry");
		const TCHAR* Route = Round == 1 ? TEXT("R01Contact") : Round == 4 ? TEXT("R02Sniper") : TEXT("R03Ring");
		if (!bCleared)
		{
			// Long subject numbers can still be playing when the countdown ends.
			if (!Game->VeraCooldowns.Contains(Prefix + Intro)) { return false; }
			if (Game->VeraCaption.IsValid() || !Mode->CanDebugWave()) { return false; }
			Test->TestFalse(TEXT("Replay blocked"), URLVeraDialogue::PlayVeraLine(Mode, Mode->CampaignDialogue, Intro));
			URLCampaignVera::Cue(Mode, Round == 1 ? TEXT("R03Stagger") : TEXT("R01Stagger"));
			Test->TestFalse(TEXT("Foreign encounter ignored"), Game->VeraCaption.IsValid());
			Mode->DebugWave(true);
			bCleared = true;
			return false;
		}
		if (!Game->VeraCooldowns.Contains(Prefix + Route)) { return false; }
		Test->TestTrue(TEXT("Corridor widget in viewport"), Game->VeraCaption.IsValid() && Game->VeraCaption->IsInViewport());
		return true;
	}
private:
	FAutomationTestBase* Test;
	double Started = FPlatformTime::Seconds();
	bool bCleared = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLCampaignVeraTest, "RLEditor.CampaignVera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLCampaignVeraTest::RunTest(const FString&)
{
	const FString Map = GEditor->GetEditorWorldContext().World()->GetName();
	if (!FApp::IsUnattended() || GEditor->PlayWorld ||
		(Map != TEXT("R01_Explosion") && Map != TEXT("R02_Reflection") && Map != TEXT("R03_OverloadRally")))
	{
		AddWarning(TEXT("Run on an R01..R03 campaign map in an isolated editor with audio."));
		return true;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckCampaignVera(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLDeathSelectionTest, "ReflectionLab.VERA.Death",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLDeathSelectionTest::RunTest(const FString&)
{
	using namespace RLVeraDeath;
	const FAttempt Normal{1, 1, 0, 2, 11., false};
	TestTrue(TEXT("Ordinary cutoff"), Select(Normal, {}, .4f).IsNone());
	TestFalse(TEXT("Ordinary speech"), Select(Normal, {}, .39f).IsNone());
	TestTrue(TEXT("Early"), Select({1,1,0,0,10.,false}, {}, .99f) == TEXT("DeathWarmup"));
	TestTrue(TEXT("No parry"), Select({1,1,0,0,11.,false}, {}, .99f) == TEXT("DeathNoParry"));
	TestTrue(TEXT("Combo"), Select({3,1,0,10,21.,false}, {}, .99f) == TEXT("DeathCombo"));
	TestTrue(TEXT("Near win"), Select({2,1,1,10,21.,true}, {}, .99f) == TEXT("DeathClose"));
	TestTrue(TEXT("Third"), Select({2,3,3,0,5.,true}, {}, .99f) == TEXT("DeathThird"));
	TestTrue(TEXT("Fifth"), Select({3,5,5,0,5.,true}, {}, .99f) == TEXT("DeathFifth"));
	TestTrue(TEXT("Tenth"), Select({3,10,10,0,5.,true}, {}, .99f) == TEXT("DeathTenth"));
	TArray<FName> Recent;
	for (int32 Index = 1; Index <= 15; ++Index)
	{
		const FName Line = Select({5,Index,0,0,5.,false}, Recent, .25f);
		TestTrue(TEXT("Non-repeating encouragement"), !Line.IsNone() && !Recent.Contains(Line));
		Recent.Add(Line);
		if (Recent.Num() > 5) { Recent.RemoveAt(0); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLDeathNumbersTest, "ReflectionLab.VERA.DeathNumbers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLDeathNumbersTest::RunTest(const FString&)
{
	using namespace RLVeraNumbers;
	TestTrue(TEXT("Ignore unavailable totals"), NumberParts(0).IsEmpty() && NumberParts(-1).IsEmpty());
	TestTrue(TEXT("Single digit"), NumberParts(7) == TArray<int32>{7});
	TestTrue(TEXT("Unbroken pair"), NumberParts(37) == TArray<int32>{37});
	TestTrue(TEXT("Exact hundred"), NumberParts(100) == TArray<int32>{100});
	TestTrue(TEXT("Hundreds and units"), NumberParts(137) == TArray<int32>{100, 37});
	TestTrue(TEXT("Exact thousand"), NumberParts(1000) == TArray<int32>{1, 1000});
	TestTrue(TEXT("No spurious zero"), NumberParts(1007) == TArray<int32>{1, 1000, 7});
	TestTrue(TEXT("Two groups"), NumberParts(999999) == TArray<int32>{900, 99, 1000, 900, 99});
	TestTrue(TEXT("Digit fallback"), NumberParts(1000023) == TArray<int32>{1, 0, 0, 0, 0, 2, 3});
	TestEqual(TEXT("No overflow"), NumberParts(MAX_int64).Num(), 19);

	const UClass* Mode = LoadClass<ARLGameModeBase>(nullptr, TEXT("/Game/ReflectionLab/Framework/GameModes/BP_RLGameMode.BP_RLGameMode_C"));
	const auto* Counts = Mode ? Mode->GetDefaultObject<ARLGameModeBase>()->DeathCountDialogue.Get() : nullptr;
	if (!TestNotNull(TEXT("Campaign death count table"), Counts)) { return false; }
	auto CheckVoice = [this, Counts](FName Key)
	{
		const auto* Row = Counts->FindRow<FRLVeraLine>(Key, TEXT("DeathNumbers"));
		const auto* Voice = Row ? Row->Voice.LoadSynchronous() : nullptr;
		TestTrue(Key.ToString(), Voice && Voice->GetDuration() > 0.f);
	};
	CheckVoice(TEXT("DeathCount"));
	CheckVoice(TEXT("SubjectWelcome"));
	CheckVoice(TEXT("SubjectReturn"));
	for (int32 Part = 0; Part < 100; ++Part) { CheckVoice(NumberRow(Part)); }
	for (int32 Part = 100; Part <= 1000; Part += 100) { CheckVoice(NumberRow(Part)); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLRetryTrialTest, "ReflectionLab.VERA.RetryTrial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLRetryTrialTest::RunTest(const FString&)
{
	using namespace RLVeraDeath;
	using namespace RLVeraNumbers;
	TestTrue(TEXT("New arrival"), RetryComment({1,1,0,0,7.,false}, {}, .5f) == TEXT("TrialWelcome"));
	TestTrue(TEXT("Near victory"), RetryComment({4,1,1,10,3.,true}, {}, .5f) == TEXT("TrialNearly"));
	TestTrue(TEXT("Good combo"), RetryComment({2,1,0,10,15.,false}, {}, .5f) == TEXT("TrialPromising"));
	TArray<FName> Recent;
	for (int32 Death = 1; Death < 15; ++Death)
	{
		const FName Tail = RetryComment({1,Death,0,0,5.,false}, Recent, 1.f);
		TestFalse(TEXT("No immediate repeat"), Recent.Contains(Tail));
		if (Death >= 5)
		{
			TestTrue(TEXT("Encourage after repeated losses"), Tail == TEXT("TrialRelief") || Tail == TEXT("TrialPleased")
				|| Tail == TEXT("TrialTogether") || Tail == TEXT("TrialFaith"));
		}
		Recent.Add(Tail);
		if (Recent.Num() > 2) { Recent.RemoveAt(0); }
	}
	TestTrue(TEXT("Whole short number"), TrialRows(99) == TArray<FName>{NumberRow(99)});
	TestTrue(TEXT("Preserve zeroes"), TrialRows(1002) == TArray<FName>{
		TEXT("TrialDigit1"), TEXT("TrialDigit0"), TEXT("TrialDigit0"), TEXT("TrialDigit2")});

	const UClass* Mode = LoadClass<ARLGameModeBase>(nullptr, TEXT("/Game/ReflectionLab/Framework/GameModes/BP_RLGameMode.BP_RLGameMode_C"));
	const auto* Defaults = Mode ? Mode->GetDefaultObject<ARLGameModeBase>() : nullptr;
	const auto* Counts = Defaults ? Defaults->DeathCountDialogue.Get() : nullptr;
	if (!TestNotNull(TEXT("Number table"), Counts)) { return false; }
	auto Duration = [this, Counts](FName Key)
	{
		const auto* Row = Counts->FindRow<FRLVeraLine>(Key, TEXT("RetryTrial"));
		const auto* Sound = Row ? Row->Voice.LoadSynchronous() : nullptr;
		TestTrue(Key.ToString(), Sound && Sound->GetDuration() > 0.f && !Row->English.IsEmpty() && !Row->Korean.IsEmpty());
		return Sound ? Sound->GetDuration() : 0.f;
	};
	float MaxTail = 0.f;
	for (const TCHAR* Key : {TEXT("TrialWelcome"), TEXT("TrialMissed"), TEXT("TrialStill"), TEXT("TrialSurprise"),
		TEXT("TrialPromising"), TEXT("TrialTogether"), TEXT("TrialPleased"), TEXT("TrialRelief"), TEXT("TrialFaith"), TEXT("TrialNearly")})
	{
		MaxTail = FMath::Max(MaxTail, Duration(Key));
	}
	float MaxDigit = 0.f;
	for (int32 Digit = 0; Digit < 10; ++Digit) { MaxDigit = FMath::Max(MaxDigit, Duration(TrialRows(100 + Digit).Last())); }
	float MaxShort = 0.f;
	for (int32 Value = 1; Value < 100; ++Value) { MaxShort = FMath::Max(MaxShort, Duration(NumberRow(Value))); }
	TestTrue(TEXT("Leave time for clip handoffs in a 3s countdown"), Duration(TEXT("Trial")) + FMath::Max(MaxDigit * 4, MaxShort) + MaxTail < 2.8f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLSubjectGreetingTest, "ReflectionLab.VERA.SubjectGreeting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLSubjectGreetingTest::RunTest(const FString&)
{
	using namespace RLVeraNumbers;
	auto* Record = NewObject<URLPlayerSaveGame>();
	TestTrue(TEXT("First subject"), SubjectGreeting(Record->GetSubjectNumber()) == TEXT("SubjectWelcome"));
	TestTrue(TEXT("One, no leading zero clips"), NumberParts(Record->GetSubjectNumber()) == TArray<int32>{1});
	Record->TotalDeaths = 137;
	TestTrue(TEXT("Returning subject"), SubjectGreeting(Record->GetSubjectNumber()) == TEXT("SubjectReturn"));
	TestTrue(TEXT("Read the badge, not deaths"), NumberParts(Record->GetSubjectNumber()) == TArray<int32>{100, 38});
	Record->TotalDeaths = 12000;
	TestTrue(TEXT("Respect four-digit badge limit"), NumberParts(Record->GetSubjectNumber()) == TArray<int32>{9, 1000, 900, 99});
	return true;
}

class FCheckDeathBroadcast : public IAutomationLatentCommand
{
public:
	explicit FCheckDeathBroadcast(FAutomationTestBase* InTest) : Test(InTest) {}
	bool Update() override
	{
		if (FPlatformTime::Seconds() - Start > 40.)
		{
			Test->AddError(TEXT("Timed out waiting for the first wave"));
			return true;
		}
		UWorld* World = GEditor->PlayWorld;
		auto* Mode = World ? World->GetAuthGameMode<ARLGameModeBase>() : nullptr;
		auto* Game = World ? World->GetGameInstance<URLGameInstance>() : nullptr;
		if (!Mode || !Game) { return false; }
		if (DeathTime < 0.)
		{
			if (!Mode->CanDebugWave()) { return false; }
			DeathTime = World->GetTimeSeconds();
			Mode->NotifyPlayerDied();
			Test->TestTrue(TEXT("Game over"), Mode->GetRunState() == ERLRunState::GameOver);
			return false;
		}
		const double Elapsed = World->GetTimeSeconds() - DeathTime;
		auto* Caption = Game->VeraCaption.Get();
		const bool bShowing = Caption && Caption->IsInViewport();
		if (Elapsed < .5 && bShowing) { Test->AddError(TEXT("Premature death caption")); return true; }
		if (Elapsed < 1.4) { return false; }
		Test->TestTrue(TEXT("Voiced caption after death"), bShowing);
		return true;
	}
private:
	FAutomationTestBase* Test;
	double Start = FPlatformTime::Seconds();
	double DeathTime = -1.;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLCampaignDeathTest, "RLEditor.DeathBroadcast",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLCampaignDeathTest::RunTest(const FString&)
{
	if (!FApp::IsUnattended() || GEditor->PlayWorld ||
		GEditor->GetEditorWorldContext().World()->GetName() != TEXT("R01_Explosion"))
	{
		AddWarning(TEXT("Requires isolated R01 editor with audio and Start From Boss disabled."));
		return true;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckDeathBroadcast(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLVictorySelectionTest, "ReflectionLab.VERA.Victory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLVictorySelectionTest::RunTest(const FString&)
{
	using RLVeraVictory::Select;
	TSet<FName> Lines;
	for (int32 Round = 1; Round <= 5; ++Round)
	{
		for (int32 Losses = 0; Losses <= 12; ++Losses)
		{
			Lines.Add(Select(Round, Losses, false, false, NAME_None));
			Lines.Add(Select(Round, Losses, true, false, NAME_None));
			Lines.Add(Select(Round, Losses, true, true, NAME_None));
		}
	}
	for (const int32 Losses : {3, 5, 10})
	{
		const FString Suffix = Losses == 3 ? TEXT("Third") : (Losses == 5 ? TEXT("Fifth") : TEXT("Tenth"));
		const FName Row = Select(1, Losses, true, false, FName(*(TEXT("Death") + Suffix)));
		TestEqual(TEXT("Earlier broadcast"), Row.ToString(), TEXT("VictoryAfter") + Suffix);
		TestTrue(TEXT("No callback without its setup"), Row != Select(1, Losses, true, false, NAME_None));
		Lines.Add(Row);
	}
	TestEqual(TEXT("Distinct lines"), Lines.Num(), 27);
	TestFalse(TEXT("Valid names"), Lines.Contains(NAME_None));
	TestTrue(TEXT("First no hit"), Select(5,0,false,false,NAME_None) == TEXT("Victory05Perfect"));
	TestTrue(TEXT("Overload victory in slot two"), Select(2,0,true,false,NAME_None,3) == TEXT("Victory03First"));
	TestTrue(TEXT("Reflection victory in slot four"), Select(4,1,true,false,NAME_None,2) == TEXT("Victory02Standard"));
	TestTrue(TEXT("Close calls follow progress"), Select(4,1,true,true,NAME_None,2) == TEXT("VictoryCloseLate"));
	TestTrue(TEXT("Close call"), Select(2,0,true,true,NAME_None) == TEXT("VictoryCloseMid"));
	TestTrue(TEXT("Support after repeated attempts"), Select(1,11,true,true,NAME_None) == TEXT("VictoryRetryStay"));
	return true;
}

class FCheckVeraVictory : public IAutomationLatentCommand
{
public:
	explicit FCheckVeraVictory(FAutomationTestBase* InTest) : Test(InTest) {}
	bool Update() override
	{
		if (FPlatformTime::Seconds() - Start > 45.)
		{
			Test->AddError(TEXT("Victory or exit broadcast timed out"));
			return true;
		}
		UWorld* World = GEditor->PlayWorld;
		auto* Mode = World ? World->GetAuthGameMode<ARLGameModeBase>() : nullptr;
		auto* Game = World ? World->GetGameInstance<URLGameInstance>() : nullptr;
		if (!Mode || !Game || !Mode->CanDebugWave()) { return false; }
		if (Defeat < 0.)
		{
			if (Game->VeraCaption.IsValid()) { return false; }
			auto* Director = Mode->FindComponentByClass<URLCampaignVera>();
			if (!Test->TestNotNull(TEXT("Director"), Director)) { return true; }
			Defeat = World->GetTimeSeconds();
			Director->BeginWave(3, true);
			Director->BossDefeated();
			Director->ExitOpened();
			return false;
		}
		const double Elapsed = World->GetTimeSeconds() - Defeat;
		if (Elapsed < 1.1 && Game->VeraCaption.IsValid())
		{
			Test->AddError(TEXT("Caption before victory delay"));
			return true;
		}
		const bool bExit = Game->VeraCooldowns.Contains(Mode->CampaignDialogue->GetPathName() + TEXT(":R03ContactAlt"));
		if (!bExit && Elapsed > 1.2 && Game->VeraCaption.IsValid()) { bVictory = true; }
		if (!bExit) { return false; }
		Test->TestTrue(TEXT("Victory preceded exit"), bVictory);
		return true;
	}
private:
	FAutomationTestBase* Test;
	double Start = FPlatformTime::Seconds();
	double Defeat = -1.;
	bool bVictory = false;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLVeraVictoryPIE, "RLEditor.VictoryBroadcast",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLVeraVictoryPIE::RunTest(const FString&)
{
	if (!FApp::IsUnattended() || GEditor->PlayWorld ||
		GEditor->GetEditorWorldContext().World()->GetName() != TEXT("R03_OverloadRally"))
	{
		AddWarning(TEXT("Requires isolated R03 editor with audio."));
		return true;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckVeraVictory(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
