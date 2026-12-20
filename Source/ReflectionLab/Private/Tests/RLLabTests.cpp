#include "Framework/PlayerController/RLLabTuning.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLLabPresetTest, "ReflectionLab.Lab.Presets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLLabPresetTest::RunTest(const FString&)
{
	FRLLabTuning Lab;
	const auto Defaults = Lab.Encode();
	for (int32 Index = 0; Index < FRLLabTuning::Count; ++Index)
	{
		const auto Key = static_cast<FRLLabTuning::EKey>(Index);
		TestEqual(TEXT("Default multiplier"), Lab.Get(Key), 100);
		Lab.Set(Key, -1);
		TestEqual(TEXT("Minimum"), Lab.Get(Key), Lab.Specs[Index].Min);
		Lab.Set(Key, 999);
		TestEqual(TEXT("Maximum"), Lab.Get(Key), Lab.Specs[Index].Max);
	}
	const auto High = Lab.Encode();
	Lab.Reset();
	TestEqual(TEXT("Defaults restored"), Lab.Encode(), Defaults);
	TestTrue(TEXT("Valid preset"), Lab.Decode(High));
	TestFalse(TEXT("Bad version"), Lab.Decode(Defaults.Replace(TEXT("/1 "), TEXT("/2 "))));
	TestFalse(TEXT("Truncated"), Lab.Decode(Defaults.LeftChop(4)));
	TestFalse(TEXT("Out of bounds"), Lab.Decode(Defaults.LeftChop(3) + TEXT("999")));
	TestFalse(TEXT("Trailing junk"), Lab.Decode(Defaults + TEXT(" 1")));
	TestEqual(TEXT("Rejected loads are atomic"), Lab.Encode(), High);
	TestEqual(TEXT("No runtime session"), FRLLabTuning::Scale(nullptr, FRLLabTuning::ShotSpeed), 1.f);
	return true;
}
#endif
