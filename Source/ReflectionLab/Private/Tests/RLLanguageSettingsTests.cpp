#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/RLGameInstance.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "UI/RLLanguageSettingsWidget.h"
#include "UI/RLPauseMenuWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLLanguageSettingsRuntimeTest, "ReflectionLab.Localization.PauseMenu",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FRLLanguageSettingsRuntimeTest::RunTest(const FString& Parameters)
{
	const FWorldContext* GameContext = GEngine->GetWorldContextFromGameViewport(GEngine->GameViewport);
	UWorld* World = GameContext ? GameContext->World() : nullptr;
	auto* Controller = World ? Cast<ARLPlayerController>(World->GetFirstPlayerController()) : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ARLGameModeBase>() : nullptr;
	auto* Instance = World ? World->GetGameInstance<URLGameInstance>() : nullptr;
	if (!TestNotNull(TEXT("Gameplay controller"), Controller) || !TestNotNull(TEXT("Run game mode"), Mode)
		|| !TestNotNull(TEXT("Game language settings"), Instance))
	{
		return false;
	}

	const FString InitialLanguage = Instance->GetGameLanguage();
	const int32 Round = Mode->GetCurrentRoundNumber();
	const ERLRunState RunState = Mode->GetRunState();
	Controller->TogglePauseMenu();
	if (!TestTrue(TEXT("Run paused"), Controller->IsPauseMenuVisible()))
	{
		return false;
	}

	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, URLPauseMenuWidget::StaticClass(), true);
	auto* PauseMenu = Widgets.IsEmpty() ? nullptr : Cast<URLPauseMenuWidget>(Widgets[0]);
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, URLLanguageSettingsWidget::StaticClass(), false);
	auto* LanguageMenu = Widgets.IsEmpty() ? nullptr : Cast<URLLanguageSettingsWidget>(Widgets[0]);
	auto* Title = PauseMenu ? Cast<UTextBlock>(PauseMenu->GetWidgetFromName(TEXT("Title"))) : nullptr;
	auto* English = LanguageMenu ? Cast<UButton>(LanguageMenu->GetWidgetFromName(TEXT("EnglishButton"))) : nullptr;
	auto* Korean = LanguageMenu ? Cast<UButton>(LanguageMenu->GetWidgetFromName(TEXT("KoreanButton"))) : nullptr;
	if (TestNotNull(TEXT("Pause title"), Title) && TestNotNull(TEXT("English button"), English)
		&& TestNotNull(TEXT("Korean button"), Korean))
	{
		English->OnClicked.Broadcast();
		FTextLocalizationManager::Get().WaitForAsyncTasks();
		TestEqual(TEXT("Existing pause title in English"), Title->GetText().ToString(), FString(TEXT("PAUSED")));
		TestFalse(TEXT("English shown as selected"), English->GetIsEnabled());

		Korean->OnClicked.Broadcast();
		FTextLocalizationManager::Get().WaitForAsyncTasks();
		TestEqual(TEXT("Existing pause title in Korean"), Title->GetText().ToString(),
			FString(TEXT("\uC77C\uC2DC\uC815\uC9C0")));
		TestFalse(TEXT("Korean shown as selected"), Korean->GetIsEnabled());
		TestTrue(TEXT("Run still paused"), UGameplayStatics::IsGamePaused(World));
		TestTrue(TEXT("Same run, round and state"), World->GetAuthGameMode() == Mode
			&& Mode->GetCurrentRoundNumber() == Round && Mode->GetRunState() == RunState);
	}

	Instance->SetGameLanguage(InitialLanguage);
	Controller->ResumeFromPauseMenu();
	TestFalse(TEXT("Pause menu closed"), Controller->IsPauseMenuVisible());
	return !HasAnyErrors();
}

#endif
