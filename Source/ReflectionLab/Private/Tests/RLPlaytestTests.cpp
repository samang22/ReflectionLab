#include "Framework/RLPlaytest.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLPlaytestTest, "ReflectionLab.Lab.Playtest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLPlaytestTest::RunTest(const FString&)
{
	FRLPlaytest Stats;
	TestTrue(TEXT("Undefined rates are blank"), Stats.Summary().EndsWith(TEXT(",,,,,,,")));
	Stats.Record(0., TEXT("parry_attempt"), 3);
	Stats.Record(1., TEXT("bat_only"), 1);
	Stats.Record(2., TEXT("parry_success"), 1);
	Stats.Record(3., TEXT("rally_fail"), 0);
	Stats.Record(4., TEXT("rally_fail"), 5);
	Stats.Record(5., TEXT("rally_win"), 1);
	Stats.Record(6., TEXT("stagger"), 2);
	Stats.Record(7., TEXT("stagger_damage"), 15);
	Stats.Record(8., TEXT("hit_ring"), 1);
	TestTrue(TEXT("Last damage source"), Stats.Summary().StartsWith(TEXT("hit_ring,1.000,")));
	TestTrue(TEXT("Exclude melee, count failures regardless of stage, average stagger"),
		Stats.Summary().EndsWith(TEXT(",0.5000,0.0000,,,,0.3333,7.5000")));
	return true;
}
#endif
