#include "Data/RLVeraDialogue.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "Framework/RLGameInstance.h"
#include "UI/RLVeraCaption.h"

bool URLVeraDialogue::PlayVeraLine(const UObject* WorldContextObject, UDataTable* Table, FName RowName)
{
	const FRLVeraLine* Line = Table ? Table->FindRow<FRLVeraLine>(RowName, TEXT("PlayVeraLine"), false) : nullptr;
	if (!WorldContextObject || !Line || Line->English.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}
	if (USoundWave* Sound = Line->Voice.LoadSynchronous())
	{
		auto* Game = Cast<URLGameInstance>(UGameplayStatics::GetGameInstance(WorldContextObject));
		auto* Controller = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
		if (!Game || !Controller || !Controller->IsLocalController()) { return false; }
		const FString Key = Table->GetPathName() + TEXT(":") + RowName.ToString();
		const double Now = FPlatformTime::Seconds();
		if (Now < Game->VeraCooldowns.FindRef(Key)) { return false; }
		auto* Caption = Game->VeraCaption.Get();
		if (!Caption || !Caption->IsInViewport() || Caption->GetWorld() != Controller->GetWorld())
		{
			Caption = CreateWidget<URLVeraCaption>(Controller);
			if (!Caption) { return false; }
			if (!Caption->StartLine(*Line, Sound)) { return false; }
			Game->VeraCaption = Caption;
			Caption->AddToViewport(10);
		}
		else if (!Caption->StartLine(*Line, Sound)) { return false; }
		if (Line->RepeatCooldown > 0.f) { Game->VeraCooldowns.Add(Key, Now + Line->RepeatCooldown); }
		return true;
	}
	return false;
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
