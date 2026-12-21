#include "Framework/RLPlaytest.h"

#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
#include "Framework/RLRunStatsComponent.h"
#include "Framework/PlayerController/RLLabTuning.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	const TCHAR* const Metrics[] = {
		TEXT("hits"), TEXT("damage_taken"), TEXT("ring_cast"), TEXT("hit_ring"), TEXT("hazard_cast"), TEXT("hit_laser_lane"), TEXT("parry_attempt"), TEXT("bat_only"),
		TEXT("parry_success"), TEXT("parry_perfect"), TEXT("roll"), TEXT("roll_perfect"),
		TEXT("explosive_return"), TEXT("explosive_part_hit"), TEXT("part_broken"),
		TEXT("ricochet_attempt"), TEXT("ricochet_hit"), TEXT("mirror_reclaimed"),
		TEXT("rally_start"), TEXT("rally_win"), TEXT("rally_fail"), TEXT("successor"),
		TEXT("stagger"), TEXT("stagger_damage"), TEXT("assisted"), TEXT("tuned")
	};

	void AppendStats(const FString& Path, const FString& Header, const FString& Rows)
	{
		const FString Data = IFileManager::Get().FileExists(*Path) ? Rows : Header + TEXT("\n") + Rows;
		if (!FFileHelper::SaveStringToFile(Data, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(), FILEWRITE_Append))
		{
			UE_LOG(LogTemp, Warning, TEXT("Cannot append playtest data to %s"), *Path);
		}
	}
}

void FRLPlaytest::Event(const UObject* Context, const TCHAR* Name, float Value)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	const auto* Mode = World ? World->GetAuthGameMode() : nullptr;
	auto* Stats = Mode ? Mode->FindComponentByClass<URLRunStatsComponent>() : nullptr;
	if (Stats && !Stats->Playtest.Prefix.IsEmpty())
	{
		auto& Recorder = Stats->Playtest;
		Recorder.Record(World->GetAudioTimeSeconds() - Recorder.Start, Name, Value);
	}
}

void FRLPlaytest::Begin(const UObject* Context, int32 Round, int32 Wave, bool bBoss, float Health)
{
	const auto* World = Context->GetWorld();
	if (!World || World->GetNetMode() != NM_Standalone ||
		(World->WorldType != EWorldType::PIE && World->WorldType != EWorldType::Game)) { return; }
	if (Folder.IsEmpty())
	{
		const FString Id = FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S-")) + FGuid::NewGuid().ToString();
		// Automation builds transient worlds and can force several zero-time deaths and clears.
		Folder = FPaths::ProjectSavedDir() / (GIsAutomationTesting ? TEXT("Lab/AutomationStats") : TEXT("Lab/Playtests")) / Id;
		IFileManager::Get().MakeDirectory(*Folder, true);
		UE_LOG(LogTemp, Display, TEXT("Playtest CSV: %s"), *Folder);
	}
	Start = World->GetAudioTimeSeconds();
	Totals.Reset();
	LastHit.Reset();
	Events.Reset();
	const int32 Attempt = ++Attempts.FindOrAdd(FIntPoint(Round, Wave));
	Prefix = FString::Printf(TEXT("%d,%d,%d,%s,%d,%.2f"), ++Sequence, Round, Wave,
		bBoss ? TEXT("boss") : TEXT("wave"), Attempt, Health);
	Record(0, TEXT("begin"), Health);
	if (const auto* Lab = FRLLabTuning::Find(World))
	{
		for (int32 Index = 0; Index < FRLLabTuning::Count; ++Index)
		{
			const int32 Percent = Lab->Get(static_cast<FRLLabTuning::EKey>(Index));
			if (Percent != 100) { Record(0, *FString::Printf(TEXT("tune_%d"), Index), Percent); }
		}
	}
}

void FRLPlaytest::Record(double Seconds, const TCHAR* Name, float Value)
{
	const FString Key(Name);
	if (Key.StartsWith(TEXT("hit_")))
	{
		LastHit = Key;
		++Totals.FindOrAdd(TEXT("hits"));
	}
	if (Key.StartsWith(TEXT("debug_"))) { Totals.Add(TEXT("assisted"), 1.f); }
	if (Key.StartsWith(TEXT("tune_"))) { Totals.Add(TEXT("tuned"), 1.f); }
	Totals.FindOrAdd(Key) += Key == TEXT("rally_fail") ? 1.f : Value;
	Events.Appendf(TEXT("%d,%.3f,%s,%.3f\n"), Sequence, Seconds, Name, Value);
}

FString FRLPlaytest::Summary() const
{
	FString Row = LastHit;
	for (const auto* Key : Metrics) { Row.Appendf(TEXT(",%.3f"), Totals.FindRef(Key)); }
	auto Ratio = [&](const TCHAR* Key, float Denominator)
	{
		Row += TEXT(",");
		if (Denominator > 0) { Row.Appendf(TEXT("%.4f"), Totals.FindRef(Key) / Denominator); }
	};
	Ratio(TEXT("hit_ring"), Totals.FindRef(TEXT("ring_cast")));
	Ratio(TEXT("hit_laser_lane"), Totals.FindRef(TEXT("hazard_cast")));
	Ratio(TEXT("parry_success"), Totals.FindRef(TEXT("parry_attempt")) - Totals.FindRef(TEXT("bat_only")));
	Ratio(TEXT("parry_perfect"), Totals.FindRef(TEXT("parry_success")));
	Ratio(TEXT("roll_perfect"), Totals.FindRef(TEXT("roll")));
	Ratio(TEXT("explosive_part_hit"), Totals.FindRef(TEXT("explosive_return")));
	Ratio(TEXT("ricochet_hit"), Totals.FindRef(TEXT("ricochet_attempt")));
	Ratio(TEXT("rally_win"), Totals.FindRef(TEXT("rally_win")) + Totals.FindRef(TEXT("rally_fail")));
	Ratio(TEXT("stagger_damage"), Totals.FindRef(TEXT("stagger")));
	return Row;
}

void FRLPlaytest::End(const UObject* Context, const TCHAR* Result, float Health)
{
	if (Prefix.IsEmpty()) { return; }
	const auto* World = Context->GetWorld();
	const double Seconds = World ? World->GetAudioTimeSeconds() - Start : 0.;
	Record(Seconds, Result, Health);
	FString Header = TEXT("id,round,wave,kind,attempt,start_hp,result,seconds,end_hp,last_hit");
	for (const auto* Key : Metrics) { Header += TEXT(","); Header += Key; }
	Header += TEXT(",ring_hit_rate,hazard_hit_rate,parry_rate,perfect_parry_rate,perfect_roll_rate,part_rate,bank_rate,rally_rate,damage_per_stagger");
	AppendStats(Folder / TEXT("events.csv"), TEXT("id,seconds,event,value"), Events);
	AppendStats(Folder / TEXT("attempts.csv"), Header,
		Prefix + FString::Printf(TEXT(",%s,%.3f,%.2f,"), Result, Seconds, Health) + Summary() + TEXT("\n"));
	Prefix.Reset();
	Events.Reset();
}
#endif
