#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLExplosionAudio.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundWave.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLExplosionAudioTest, "ReflectionLab.Combat.ExplosionAudio",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLExplosionAudioTest::RunTest(const FString& Parameters)
{
	const auto* Mode = LoadClass<ARLGameModeBase>(nullptr,
		TEXT("/Game/ReflectionLab/Framework/GameModes/BP_RLGameMode.BP_RLGameMode_C"));
	if (!TestNotNull(TEXT("Campaign game mode"), Mode)) { return false; }
	FRLExplosionAudio Mix = Mode->GetDefaultObject<ARLGameModeBase>()->ExplosionAudio;
	if (!TestNotNull(TEXT("Original detonation"), Mix.Source.Get())) { return false; }
	for (const TCHAR* Name : {TEXT("Explosive"), TEXT("DelayedExplosive"), TEXT("Normal")})
	{
		const FString Path = FString::Printf(TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_%s.DA_Projectile_%s"), Name, Name);
		const auto* Definition = LoadObject<URLProjectileDefinitionDataAsset>(nullptr, *Path);
		TestTrue(TEXT("Shared sound is mapped"), Definition && Definition->ExplosionSound == Mix.Source);
	}
	TSet<USoundBase*> Clips;
	for (USoundBase* Clip : Mix.Variations)
	{
		if (!TestNotNull(TEXT("Short detonation"), Clip)) { return false; }
		TestTrue(TEXT("Single fireball blast with full decay"), FMath::IsNearlyEqual(Clip->GetDuration(), 1.04f, .01f));
		Clips.Add(Clip);
	}
	if (!TestEqual(TEXT("Four distinct bursts"), Clips.Num(), 4)) { return false; }
	auto* Limit = Mix.GetLimit(GetTransientPackage());
	TestEqual(TEXT("Two voices"), Limit->Concurrency.GetMaxCount(), 2);
	TestTrue(TEXT("Independent of emitter"), !Limit->Concurrency.bLimitToOwner && Mix.GetLimit(GetTransientPackage()) == Limit);

	USoundBase* Last = nullptr;
	auto Check = [&](double Now, float Expected, float Scale = 1.f)
	{
		float Volume = .8f * Scale;
		float Pitch = 1.f;
		USoundBase* Clip = Mix.Resolve(Now, Mix.Source, Volume, Pitch);
		if (!Expected) { TestNull(TEXT("No duplicate start"), Clip); return; }
		TestTrue(TEXT("Configured explosion variation"), Clips.Contains(Clip));
		TestTrue(FString::Printf(TEXT("No immediate repeat at %.3f s (%s)"), Now, *GetNameSafe(Clip)), Clip != Last);
		TestTrue(TEXT("Pitch bounds"), FMath::IsWithinInclusive(Pitch, .94f, 1.06f));
		TestTrue(TEXT("Gain with five percent variation"), FMath::IsWithinInclusive(Volume / (.8f * Scale * Expected), .9499f, 1.0501f));
		Last = Clip;
	};
	Check(0., 1.f);
	Check(0., 0.f);
	Check(.079, 0.f);
	Check(.080, .4f);
	Check(.279, .4f);
	Check(.479, .65f);
	Check(.878, .65f);
	Check(1.278, 1.f, .2f);
	for (int32 I = 0; I < 32; ++I) { Check(2. + .15 * I, .4f + (I == 0 ? .6f : 0.f)); }
	float Gain = 1.f, Pitch = 1.f;
	auto* Other = NewObject<USoundWave>();
	// Custom clips also become the last audible sound, even when the clock rolls back.
	Last = Mix.Resolve(10., Other, Gain, Pitch);
	TestTrue(TEXT("Custom audio remains assigned"), Last == Other);
	TestTrue(TEXT("Custom audio replaces previous clip"), Mix.Previous.Get() == Other);
	Check(0., 1.f);
	// With two choices, excluding the last clip must always select the other one.
	USoundBase* First = Last;
	USoundBase* Second = nullptr;
	for (USoundBase* Candidate : Clips)
	{
		if (Candidate != First) { Second = Candidate; break; }
	}
	Mix.Variations = {First, Second};
	for (int32 I = 1; I <= 32; ++I)
	{
		Check(.15 * I, .4f);
		TestTrue(TEXT("Two variations alternate"), Last == (I % 2 ? Second : First));
	}
	return true;
}
#endif
