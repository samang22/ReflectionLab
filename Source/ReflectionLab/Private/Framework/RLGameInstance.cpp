#include "Framework/RLGameInstance.h"

#include "GameFramework/GameUserSettings.h"
#include "HAL/PlatformMisc.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* LanguageSettingsSection = TEXT("Internationalization");
}

void URLGameInstance::Init()
{
	Super::Init();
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
#if WITH_EDITOR
	if (GIsEditor) { FTextLocalizationManager::Get().DisableGameLocalizationPreview(); }
#endif
	Super::Shutdown();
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
	return true;
}
