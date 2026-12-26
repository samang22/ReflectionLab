#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/RLGameInstance.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "UI/RLOptionsWidget.h"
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
	auto* Settings = PauseMenu ? Cast<UButton>(PauseMenu->GetWidgetFromName(TEXT("OptionsButton"))) : nullptr;
	if (Settings) { Settings->OnClicked.Broadcast(); }
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, URLOptionsWidget::StaticClass(), true);
	auto* Options = Widgets.IsEmpty() ? nullptr : Cast<URLOptionsWidget>(Widgets[0]);
	auto* Title = PauseMenu ? Cast<UTextBlock>(PauseMenu->GetWidgetFromName(TEXT("Title"))) : nullptr;
	if (TestNotNull(TEXT("Pause title"), Title) && TestNotNull(TEXT("Shared settings"), Options))
	{
		Options->TestPage(0, TEXT("en"));
		FTextLocalizationManager::Get().WaitForAsyncTasks();
		TestEqual(TEXT("Existing pause title in English"), Title->GetText().ToString(), FString(TEXT("PAUSED")));
		TestEqual(TEXT("English selected"),Instance->GetGameLanguage(), FString(TEXT("en")));

		Options->TestPage(0,TEXT("ko"));
		FTextLocalizationManager::Get().WaitForAsyncTasks();
		TestEqual(TEXT("Existing pause title in Korean"), Title->GetText().ToString(),
			FString(TEXT("\uC77C\uC2DC\uC815\uC9C0")));
		TestEqual(TEXT("Korean selected"),Instance->GetGameLanguage(), FString(TEXT("ko")));
		TestTrue(TEXT("Run still paused"), UGameplayStatics::IsGamePaused(World));
		TestTrue(TEXT("Same run, round and state"), World->GetAuthGameMode() == Mode
			&& Mode->GetCurrentRoundNumber() == Round && Mode->GetRunState() == RunState);
	}

	if (Options) { Options->TestPage(-1); }
	Instance->SetGameLanguage(InitialLanguage);
	Controller->ResumeFromPauseMenu();
	TestFalse(TEXT("Pause menu closed"), Controller->IsPauseMenuVisible());
	return !HasAnyErrors();
}

#endif
