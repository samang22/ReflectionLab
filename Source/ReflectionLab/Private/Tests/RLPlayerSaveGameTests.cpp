#if WITH_DEV_AUTOMATION_TESTS
#include "Framework/RLPlayerSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLPlayerSaveGameTest, "ReflectionLab.Record.RoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLPlayerSaveGameTest::RunTest(const FString& Parameters)
{
	auto* Record = NewObject<URLPlayerSaveGame>();
	TestEqual(TEXT("First subject"), Record->GetSubjectNumber(), 1);
	Record->TotalDeaths = 12345;
	Record->PlaySeconds = 128.25;
	Record->SuccessfulParries = 10;
	Record->PerfectParries = 4;
	Record->BestCombo = 7;
	Record->BossDeaths.Add(2, 3);
	Record->RecordClear(5, 0.0);
	TestEqual(TEXT("Partial run has no best time"), Record->BestCampaignSeconds, 0.0);
	Record->RecordClear(5, 900.0);
	Record->RecordClear(5, 800.0);
	Record->RecordClear(5, 850.0);

	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Serialize record"), UGameplayStatics::SaveGameToMemory(Record, Bytes))) { return false; }
	const auto* Loaded = Cast<URLPlayerSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("Load record"), Loaded)) { return false; }
	TestEqual(TEXT("Number capped"), Loaded->GetSubjectNumber(), 9999);
	TestEqual(TEXT("Deaths uncapped"), Loaded->TotalDeaths, int64(12345));
	TestEqual(TEXT("Time"), Loaded->PlaySeconds, 128.25);
	TestEqual(TEXT("Parries"), Loaded->SuccessfulParries, int64(10));
	TestEqual(TEXT("Perfect"), Loaded->PerfectParries, int64(4));
	TestEqual(TEXT("Combo"), Loaded->BestCombo, 7);
	TestEqual(TEXT("Boss deaths"), Loaded->BossDeaths.FindRef(2), 3);
	TestEqual(TEXT("Round clears"), Loaded->RoundClears.FindRef(5), 4);
	TestEqual(TEXT("Fastest complete run"), Loaded->BestCampaignSeconds, 800.0);
	return true;
}
#endif
