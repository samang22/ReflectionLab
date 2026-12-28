#include "Data/RLVeraDialogue.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "Framework/RLGameInstance.h"
#include "UI/RLVeraCaption.h"
#include "Data/RLVeraNumbers.h"

namespace
{
	bool PlayLine(const UObject* WorldContextObject, const UDataTable* Table, FName RowName,
		const FRLVeraLine& Line, USoundWave* Sound, TConstArrayView<USoundWave*> FollowUps = {})
	{
		if (!WorldContextObject || !Sound || Line.English.TrimStartAndEnd().IsEmpty()) { return false; }
		auto* Game = Cast<URLGameInstance>(UGameplayStatics::GetGameInstance(WorldContextObject));
		auto* Controller = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
		if (!Game || !Controller || !Controller->IsLocalController()) { return false; }
		const FString Key = Table->GetPathName() + TEXT(":") + RowName.ToString();
		const double Now = FPlatformTime::Seconds();
		if (Now < Game->VeraCooldowns.FindRef(Key)) { return false; }
		const bool bTimeFragments = RowName == TEXT("Trial") || RowName == TEXT("DeathCount");
		auto* Caption = Game->VeraCaption.Get();
		if (!Caption || !Caption->IsInViewport() || Caption->GetWorld() != Controller->GetWorld())
		{
			Caption = CreateWidget<URLVeraCaption>(Controller);
			if (!Caption) { return false; }
			if (!Caption->StartLine(Line, Sound, FollowUps, bTimeFragments)) { return false; }
			Game->VeraCaption = Caption;
			Caption->AddToViewport(10);
		}
		else if (!Caption->StartLine(Line, Sound, FollowUps, bTimeFragments)) { return false; }
		if (Line.RepeatCooldown > 0.f) { Game->VeraCooldowns.Add(Key, Now + Line.RepeatCooldown); }
		return true;
	}

	bool PlayNumberedLine(const UObject* Context, UDataTable* Counts, FName Intro, TConstArrayView<FName> Parts,
		const FString& DisplayNumber, const FRLVeraLine* Reaction)
	{
		if (!Counts || Parts.IsEmpty()) { return false; }
		const auto* Prefix = Counts->FindRow<FRLVeraLine>(Intro, TEXT("VERA number"));
		if (!Prefix) { return false; }

		// Resolve every fragment before starting so a missing clip can never change the spoken number.
		TArray<USoundWave*> Clips;
		for (FName Part : Parts)
		{
			const auto* Number = Counts->FindRow<FRLVeraLine>(Part, TEXT("VERA number"));
			auto* Voice = Number ? Number->Voice.LoadSynchronous() : nullptr;
			if (!Voice) { return false; }
			Clips.Add(Voice);
		}
		FRLVeraLine Line = *Prefix;
		Line.English = FString::Format(*Line.English, {DisplayNumber});
		Line.Korean = FString::Format(*Line.Korean, {DisplayNumber});
		if (USoundWave* Tail = Reaction ? Reaction->Voice.LoadSynchronous() : nullptr)
		{
			Clips.Add(Tail);
			Line.English += TEXT(" ") + Reaction->English;
			Line.Korean += TEXT(" ") + (Reaction->Korean.IsEmpty() ? Reaction->English : Reaction->Korean);
		}
		return PlayLine(Context, Counts, Intro, Line, Prefix->Voice.LoadSynchronous(), Clips);
	}
}

bool URLVeraDialogue::PlayVeraLine(const UObject* WorldContextObject, UDataTable* Table, FName RowName)
{
	const FRLVeraLine* Line = Table ? Table->FindRow<FRLVeraLine>(RowName, TEXT("PlayVeraLine"), false) : nullptr;
	return Line && PlayLine(WorldContextObject, Table, RowName, *Line, Line->Voice.LoadSynchronous());
}

bool URLVeraDialogue::PlaySubjectGreeting(const UObject* Context, UDataTable* Counts, int32 SubjectNumber)
{
	return PlayNumberedLine(Context, Counts, RLVeraNumbers::SubjectGreeting(SubjectNumber), RLVeraNumbers::NumberRows(SubjectNumber),
		FString::Printf(TEXT("%04d"), SubjectNumber), nullptr);
}

bool URLVeraDialogue::PlayRetryTrial(const UObject* Context, UDataTable* Counts, int32 SubjectNumber,
	const FRLVeraLine* Comment)
{
	return SubjectNumber > 0 && PlayNumberedLine(Context, Counts, TEXT("Trial"),
		RLVeraNumbers::TrialRows(SubjectNumber), LexToString(SubjectNumber), Comment);
}

bool URLVeraDialogue::PlayDeathCount(const UObject* Context, UDataTable* Counts, int64 DeathCount,
	const FRLVeraLine* Reaction)
{
	const auto Parts = DeathCount >= 100 && DeathCount <= 9999
		? RLVeraNumbers::TrialRows(static_cast<int32>(DeathCount)) : RLVeraNumbers::NumberRows(DeathCount);
	return PlayNumberedLine(Context, Counts, TEXT("DeathCount"), Parts, LexToString(DeathCount), Reaction);
}

#if WITH_EDITOR
bool URLVeraDialogue::BindGeneratedVoice(UDataTable* Table, FName RowName, const FString& English, float Expression, USoundWave* Voice)
{
	FRLVeraLine* Line = Table ? Table->FindRow<FRLVeraLine>(RowName, TEXT("BindGeneratedVoice"), false) : nullptr;
	if (!Line || Line->English != English || !FMath::IsNearlyEqual(Line->Expression, Expression) || !Voice)
	{
		return false;
	}
	Table->Modify();
	Line->Voice = Voice;
	Table->HandleDataTableChanged(RowName);
	return true;
}
#endif
