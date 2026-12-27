#include "Framework/RLGameInstance.h"
#include "UI/RLVeraCaption.h"
#include "Framework/RLPlayerSaveGame.h"
#include "Engine/World.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "SceneViewExtensionContext.h"
#include "Kismet/GameplayStatics.h"

#include "GameFramework/GameUserSettings.h"
#include "HAL/PlatformMisc.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	// Run after camera and volume blending, scoped to this game instance across map travel.
	class FRLGraphicsView final : public FSceneViewExtensionBase
	{
	public:
		FRLGraphicsView(const FAutoRegister& Register, URLGameInstance* Game)
			: FSceneViewExtensionBase(Register), Owner(Game) {}

		virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override
		{
			const UWorld* World = Context.GetWorld();
			return World && Owner.IsValid() && World->GetGameInstance() == Owner.Get();
		}

		virtual void SetupView(FSceneViewFamily&, FSceneView& View) override
		{
			if (Owner.IsValid() && !View.bIsSceneCapture && !View.bIsReflectionCapture)
			{
				Owner->Options.ScalePostProcess(View.FinalPostProcessSettings);
			}
		}
	private:
		TWeakObjectPtr<URLGameInstance> Owner;
	};

	const TCHAR* LanguageSettingsSection = TEXT("Internationalization");
}

void URLGameInstance::OnWorldChanged(UWorld* OldWorld, UWorld* NewWorld)
{
	Super::OnWorldChanged(OldWorld, NewWorld);
	FRLUserOptions::ForgetAudio(OldWorld);
	Options.PublishAudio(NewWorld);
}

void URLGameInstance::Init()
{
	Super::Init();
	Options.Load();
	if (!IsRunningDedicatedServer())
	{
		GraphicsView = FSceneViewExtensions::NewExtension<FRLGraphicsView>(this);
		// Older saves can contain the engine's 50% preset. Zero means automatic.
		if (auto* User = UGameUserSettings::GetGameUserSettings(); User && !GIsEditor &&
			User->ScalabilityQuality.ResolutionQuality > 0.f &&
			User->ScalabilityQuality.ResolutionQuality < FRLUserOptions::MinRenderPercent)
		{
			User->SetResolutionScaleValueEx(FRLUserOptions::MinRenderPercent);
			Scalability::SetQualityLevels(User->ScalabilityQuality);
		}
	}
	Options.PublishAudio(GetWorld());
	if (GConfig)
	{
		GConfig->GetBool(TEXT("ReflectionLab.Subtitles"), TEXT("Enabled"), bSubtitles, GGameUserSettingsIni);
		GConfig->GetInt(TEXT("ReflectionLab.Subtitles"), TEXT("Size"), SubtitleSize, GGameUserSettingsIni);
		SubtitleSize = FMath::Clamp(SubtitleSize, 0, 2);
	}
	FString SavedLanguage;
	if (GConfig) { GConfig->GetString(LanguageSettingsSection, TEXT("Language"), SavedLanguage, GGameUserSettingsIni); }
	if (ApplyGameLanguage(SavedLanguage)) { return; }
	const FCulturePtr SystemCulture = FInternationalization::Get().GetCulture(FPlatformMisc::GetDefaultLanguage());
	if (!SystemCulture || !ApplyGameLanguage(SystemCulture->GetTwoLetterISOLanguageName()))
	{
		ApplyGameLanguage(TEXT("en"));
	}
}

void URLGameInstance::Shutdown()
{
	GraphicsView.Reset();
	if (bRetrySave) { SavePlayerRecord(); }
#if WITH_EDITOR
	if (GIsEditor) { FTextLocalizationManager::Get().DisableGameLocalizationPreview(); }
#endif
	FRLUserOptions::ForgetAudio(GetWorld());
	Super::Shutdown();
}

URLPlayerSaveGame* URLGameInstance::GetPlayerRecord()
{
	if (PlayerRecord || !GetWorld()) { return PlayerRecord; }
	const bool bPIE = GetWorld()->WorldType == EWorldType::PIE;
	RecordSlot = bPIE ? TEXT("PlayerRecord_PIE") : TEXT("PlayerRecord");
	if (UGameplayStatics::DoesSaveGameExist(RecordSlot, 0))
	{
		PlayerRecord = Cast<URLPlayerSaveGame>(UGameplayStatics::LoadGameFromSlot(RecordSlot, 0));
		if (PlayerRecord) { return PlayerRecord; }
		UE_LOG(LogTemp, Error, TEXT("Cannot read %s. Preserving file and using session-only records."), *RecordSlot);
		RecordSlot.Reset();
	}

	PlayerRecord = NewObject<URLPlayerSaveGame>(this);
	// Legacy numbers started at 0001. Once a slot exists it is the sole source of truth.
	int32 Number = 1;
	const TCHAR* Section = bPIE ? TEXT("ReflectionLab.Subject.PIE") : TEXT("ReflectionLab.Subject");
	if (GConfig && GConfig->GetInt(Section, TEXT("Number"), Number, GGameUserSettingsIni))
	{
		PlayerRecord->TotalDeaths = FMath::Clamp(Number, 1, 9999) - 1;
		SavePlayerRecord();
	}
	return PlayerRecord;
}

void URLGameInstance::SavePlayerRecord()
{
	if (!PlayerRecord || RecordSlot.IsEmpty()) { return; }
	bRetrySave = !UGameplayStatics::SaveGameToSlot(PlayerRecord, RecordSlot, 0);
	if (bRetrySave) { UE_LOG(LogTemp, Warning, TEXT("Failed to save %s. Will retry."), *RecordSlot); }
}

bool URLGameInstance::SetGameLanguage(const FString& Language)
{
	if (!ApplyGameLanguage(Language)) { return false; }
	if (GConfig)
	{
		GConfig->SetString(LanguageSettingsSection, TEXT("Language"), *Language, GGameUserSettingsIni);
		GConfig->SetString(LanguageSettingsSection, TEXT("Locale"), *Language, GGameUserSettingsIni);
		// A language-only ini is discarded on a packaged game's next startup because it has no settings version.
		if (!GIsEditor)
		{
			if (UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings()) { Settings->SaveSettings(); }
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	return true;
}

bool URLGameInstance::ApplyGameLanguage(const FString& Language)
{
	if (Language != TEXT("en") && Language != TEXT("ko")) { return false; }
#if WITH_EDITOR
	if (GIsEditor)
	{
		FTextLocalizationManager::Get().EnableGameLocalizationPreview(Language);
	}
	else
#endif
	if (!FInternationalization::Get().SetCurrentLanguageAndLocale(Language)) { return false; }
	GameLanguage = Language;
	RefreshVeraCaption();
	return true;
}

void URLGameInstance::RefreshVeraCaption()
{
	if (VeraCaption.IsValid()) { VeraCaption->Refresh(); }
}

void URLGameInstance::SetSubtitleOptions(bool bEnabled, int32 Size)
{
	bSubtitles = bEnabled;
	SubtitleSize = FMath::Clamp(Size, 0, 2);
	RefreshVeraCaption();
	if (!GConfig) { return; }
	GConfig->SetBool(TEXT("ReflectionLab.Subtitles"), TEXT("Enabled"), bSubtitles, GGameUserSettingsIni);
	GConfig->SetInt(TEXT("ReflectionLab.Subtitles"), TEXT("Size"), SubtitleSize, GGameUserSettingsIni);
	if (!GIsEditor)
	{
		if (auto* Settings = UGameUserSettings::GetGameUserSettings()) { Settings->SaveSettings(); }
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}
