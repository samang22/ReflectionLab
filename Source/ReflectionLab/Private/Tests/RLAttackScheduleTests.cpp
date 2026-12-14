#if WITH_DEV_AUTOMATION_TESTS

#include "Enemies/Components/RLEnemyAttackSchedule.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLAttackScheduleTest, "ReflectionLab.Combat.AttackSchedule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLAttackScheduleTest::RunTest(const FString& Parameters)
{
	FRLEnemyAttackSchedule Schedule;
	Schedule.SetOpeningDelay(0.25f);
	TestEqual(TEXT("Opening delay overrides jitter"), Schedule.Start(1.f, 0.5f), 0.25f);
	Schedule.BeginInterval(10., 3.f);
	Schedule.SetChamberBurst(3, 0.18f);
	Schedule.BeginShots(1);
	TestEqual(TEXT("Fixed chamber gap"), Schedule.ShotDelay(1.f, 0.3f), 0.18f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		TestTrue(TEXT("Three shots scheduled"), Schedule.HasShots());
		Schedule.ConsumeShot();
	}
	TestFalse(TEXT("Burst exhausted"), Schedule.HasShots());
	TestEqual(TEXT("Burst duration counts towards cadence"), Schedule.NextBurstDelay(10.5), 2.5f);
	TestEqual(TEXT("Long bursts preserve minimum wait"), Schedule.NextBurstDelay(14.), 0.1f);

	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Timer world"), World)) { return false; }
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto& Timers = World->GetTimerManager();
	Schedule.BeginShots(3);
	Schedule.QueueBurst(Timers, FTimerDelegate::CreateLambda([] {}), 1.f);
	Schedule.QueueShot(Timers, FTimerDelegate::CreateLambda([] {}), 0.2f);
	TestTrue(TEXT("Shorten long waits"), Schedule.NeedsEarlierBurst(Timers, 0.4f));
	TestFalse(TEXT("Do not postpone imminent shots"), Schedule.NeedsEarlierBurst(Timers, 1.5f));
	Schedule.Stop(World);
	Schedule.ResetOverrides();
	TestFalse(TEXT("Stop cancels outstanding burst"), Schedule.NeedsEarlierBurst(Timers, 0.f));
	TestFalse(TEXT("No active shots after release"), Schedule.HasShots() || Schedule.IsFiring());
	TestFalse(TEXT("No chamber settings on reuse"), Schedule.HasChamberBurst());
	TestEqual(TEXT("Reuse honors regular opening delay"), Schedule.Start(1.f, 0.5f), 1.5f);
	return true;
}
#endif
