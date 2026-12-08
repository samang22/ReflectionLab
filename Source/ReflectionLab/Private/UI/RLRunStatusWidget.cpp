#include "UI/RLRunStatusWidget.h"
#include "UI/RLRewardSelectionWidget.h"
#include "Data/RLRunRewardDataAsset.h"

#include "Kismet/KismetSystemLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Combat/RLProjectile.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "Player/RLPlayerCharacter.h"

void URLRunStatusWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
	RefreshDisplay();
}

void URLRunStatusWidget::NativeDestruct()
{
	BindToGameMode(nullptr);
	Super::NativeDestruct();
}

void URLRunStatusWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RoundClearMessageRemaining = FMath::Max(
		0.0f,
		RoundClearMessageRemaining - InDeltaTime);
	StartMessageRemaining = FMath::Max(0.0f, StartMessageRemaining - InDeltaTime);
	UpdateTimerText();
	UpdateWaveText();
	UpdateStateText();
	UpdateExplosiveWarning(InDeltaTime);
	UpdateInvincibilityDisplay();
}

void URLRunStatusWidget::BindToGameMode(ARLGameModeBase* GameMode)
{
	if (BoundGameMode)
	{
		BoundGameMode->OnRunStateChanged.RemoveDynamic(
			this,
			&ThisClass::HandleRunStateChanged);
		BoundGameMode->OnWaveChanged.RemoveDynamic(
			this,
			&ThisClass::HandleWaveChanged);
	}

	BoundGameMode = GameMode;
	if (RewardSelection) { RewardSelection->BindToGameMode(GameMode); }
	if (BoundGameMode)
	{
		BoundGameMode->OnRunStateChanged.AddUniqueDynamic(
			this,
			&ThisClass::HandleRunStateChanged);
		BoundGameMode->OnWaveChanged.AddUniqueDynamic(
			this,
			&ThisClass::HandleWaveChanged);
	}

	RefreshDisplay();
}

void URLRunStatusWidget::HandleRunStateChanged(
	ERLRunState NewState,
	int32 RoundIndex)
{
	(void)RoundIndex;
	bConfirmingClearExit = false;
	RoundClearMessageRemaining =
		NewState == ERLRunState::Intermission || NewState == ERLRunState::RunCompleted
			? RoundClearMessageDuration
			: 0.0f;
	StartMessageRemaining = NewState == ERLRunState::PlayingRound
		? StartMessageDuration
		: 0.0f;
	RefreshDisplay();
	UpdateInputMode();
}

void URLRunStatusWidget::HandleWaveChanged(
	int32 RoundIndex,
	int32 WaveIndex,
	FName WaveName)
{
	(void)RoundIndex;
	(void)WaveIndex;
	(void)WaveName;
	if (PhaseText)
	{
		UpdateWaveText();
	}
}

void URLRunStatusWidget::HandleInvincibilityClicked()
{
	if (ARLPlayerController* Controller = GetOwningPlayer<ARLPlayerController>())
	{
		Controller->TogglePlayerInvincibility();
		UpdateInvincibilityDisplay();
		UWidgetBlueprintLibrary::SetFocusToGameViewport();
	}
}

void URLRunStatusWidget::UpdateInvincibilityDisplay()
{
	if (!InvincibilityButton || !InvincibilityText) { return; }
	const ARLPlayerCharacter* Character = Cast<ARLPlayerCharacter>(GetOwningPlayerPawn());
	const bool bPlaying = Character && !Character->IsDead() && BoundGameMode &&
		BoundGameMode->GetRunState() == ERLRunState::PlayingRound;
	InvincibilityButton->SetVisibility(bPlaying ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	const bool bEnabled = Character && Character->IsInvincibilityEnabled();
	const FText Label = bEnabled
		? NSLOCTEXT("ReflectionLab", "InvincibilityOn", "INVINCIBILITY: ON [P]")
		: NSLOCTEXT("ReflectionLab", "InvincibilityOff", "INVINCIBILITY: OFF [P]");
	if (!InvincibilityText->GetText().EqualTo(Label)) { InvincibilityText->SetText(Label); }
	InvincibilityText->SetColorAndOpacity(bEnabled
		? FLinearColor(0.1f, 1.0f, 0.5f) : FLinearColor::White);
}

void URLRunStatusWidget::BuildWidgetTree()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(),
		TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;
	TutorialObjectiveText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TutorialObjectiveText"));
	TutorialObjectiveText->SetColorAndOpacity(FLinearColor(0.78f, 0.94f, 1.0f));
	TutorialObjectiveText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	TutorialObjectiveText->SetShadowColorAndOpacity(FLinearColor::Black);
	TutorialObjectiveText->SetWrapTextAt(290.0f);
	TutorialObjectiveText->SetVisibility(ESlateVisibility::Collapsed);
	FSlateFontInfo ObjectiveFont = TutorialObjectiveText->GetFont();
	ObjectiveFont.Size = 18;
	TutorialObjectiveText->SetFont(ObjectiveFont);
	auto* ObjectiveSlot = RootCanvas->AddChildToCanvas(TutorialObjectiveText);
	ObjectiveSlot->SetAnchors(FAnchors(0.0f, 0.0f));
	ObjectiveSlot->SetPosition(FVector2D(24.0f, 24.0f));
	ObjectiveSlot->SetAutoSize(true);

	InvincibilityButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("InvincibilityButton"));
	InvincibilityButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleInvincibilityClicked);
	InvincibilityText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("InvincibilityText"));
	InvincibilityText->SetJustification(ETextJustify::Center);
	FSlateFontInfo InvincibilityFont = InvincibilityText->GetFont();
	InvincibilityFont.Size = 18;
	InvincibilityText->SetFont(InvincibilityFont);
	InvincibilityButton->AddChild(InvincibilityText);
	UCanvasPanelSlot* InvincibilitySlot = RootCanvas->AddChildToCanvas(InvincibilityButton);
	InvincibilitySlot->SetAnchors(FAnchors(1.0f, 0.0f));
	InvincibilitySlot->SetAlignment(FVector2D(1.0f, 0.0f));
	InvincibilitySlot->SetPosition(FVector2D(-24.0f, 24.0f));
	InvincibilitySlot->SetSize(FVector2D(260.0f, 44.0f));
	UpdateInvincibilityDisplay();

	StatusContainer = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(),
		TEXT("StatusContainer"));
	UCanvasPanelSlot* StatusSlot = RootCanvas->AddChildToCanvas(StatusContainer);
	StatusSlot->SetAnchors(FAnchors(0.5f, 0.025f));
	StatusSlot->SetAlignment(FVector2D(0.5f, 0.0f));
	StatusSlot->SetAutoSize(true);

	RoundText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("RoundText"));
	RoundText->SetJustification(ETextJustify::Center);
	RoundText->SetColorAndOpacity(FLinearColor(0.55f, 0.85f, 1.0f));
	RoundText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	FSlateFontInfo RoundFont = RoundText->GetFont();
	RoundFont.Size = 20;
	RoundText->SetFont(RoundFont);
	UVerticalBoxSlot* RoundSlot = StatusContainer->AddChildToVerticalBox(RoundText);
	RoundSlot->SetHorizontalAlignment(HAlign_Center);

	TimerText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("TimerText"));
	TimerText->SetJustification(ETextJustify::Center);
	TimerText->SetColorAndOpacity(FLinearColor::White);
	TimerText->SetShadowOffset(FVector2D(3.0f, 3.0f));
	TimerText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
	FSlateFontInfo TimerFont = TimerText->GetFont();
	TimerFont.Size = 36;
	TimerText->SetFont(TimerFont);
	UVerticalBoxSlot* TimerSlot = StatusContainer->AddChildToVerticalBox(TimerText);
	TimerSlot->SetHorizontalAlignment(HAlign_Center);

	PhaseText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("PhaseText"));
	PhaseText->SetJustification(ETextJustify::Center);
	PhaseText->SetColorAndOpacity(FLinearColor(0.7f, 0.75f, 0.85f));
	FSlateFontInfo PhaseFont = PhaseText->GetFont();
	PhaseFont.Size = 14;
	PhaseText->SetFont(PhaseFont);
	UVerticalBoxSlot* PhaseSlot = StatusContainer->AddChildToVerticalBox(PhaseText);
	PhaseSlot->SetHorizontalAlignment(HAlign_Center);

	NextPhaseText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("NextPhaseText"));
	NextPhaseText->SetJustification(ETextJustify::Center);
	NextPhaseText->SetColorAndOpacity(FLinearColor(0.5f, 0.65f, 0.8f));
	FSlateFontInfo NextPhaseFont = NextPhaseText->GetFont();
	NextPhaseFont.Size = 12;
	NextPhaseText->SetFont(NextPhaseFont);
	UVerticalBoxSlot* NextPhaseSlot = StatusContainer->AddChildToVerticalBox(NextPhaseText);
	NextPhaseSlot->SetHorizontalAlignment(HAlign_Center);

	StateText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("StateText"));
	StateText->SetJustification(ETextJustify::Center);
	StateText->SetColorAndOpacity(FLinearColor(1.0f, 0.75f, 0.15f));
	StateText->SetShadowOffset(FVector2D(4.0f, 4.0f));
	StateText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.95f));
	FSlateFontInfo StateFont = StateText->GetFont();
	StateFont.Size = 48;
	StateText->SetFont(StateFont);
	UCanvasPanelSlot* CenterSlot = RootCanvas->AddChildToCanvas(StateText);
	CenterSlot->SetAnchors(FAnchors(0.5f, 0.42f));
	CenterSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	CenterSlot->SetAutoSize(true);

	ExplosiveWarningText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("ExplosiveWarningText"));
	ExplosiveWarningText->SetJustification(ETextJustify::Center);
	ExplosiveWarningText->SetColorAndOpacity(FLinearColor(1.0f, 0.08f, 0.02f));
	ExplosiveWarningText->SetShadowOffset(FVector2D(3.0f, 3.0f));
	ExplosiveWarningText->SetShadowColorAndOpacity(
		FLinearColor(0.0f, 0.0f, 0.0f, 0.95f));
	FSlateFontInfo WarningFont = ExplosiveWarningText->GetFont();
	WarningFont.Size = 28;
	ExplosiveWarningText->SetFont(WarningFont);
	ExplosiveWarningText->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* WarningSlot = RootCanvas->AddChildToCanvas(ExplosiveWarningText);
	WarningSlot->SetAnchors(FAnchors(0.5f, 0.78f));
	WarningSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	WarningSlot->SetAutoSize(true);

	ResultsContainer = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(),
		TEXT("ResultsContainer"));
	UCanvasPanelSlot* ResultsSlot = RootCanvas->AddChildToCanvas(ResultsContainer);
	ResultsSlot->SetAnchors(FAnchors(0.5f, 0.58f));
	ResultsSlot->SetAlignment(FVector2D(0.5f, 0.0f));
	ResultsSlot->SetAutoSize(true);
	ResultsContainer->SetVisibility(ESlateVisibility::Collapsed);

	ResultsText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("ResultsText"));
	ResultsText->SetJustification(ETextJustify::Center);
	ResultsText->SetColorAndOpacity(FLinearColor::White);
	ResultsText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	FSlateFontInfo ResultsFont = ResultsText->GetFont();
	ResultsFont.Size = 24;
	ResultsText->SetFont(ResultsFont);
	UVerticalBoxSlot* ResultsTextSlot = ResultsContainer->AddChildToVerticalBox(ResultsText);
	ResultsTextSlot->SetHorizontalAlignment(HAlign_Center);
	ResultsTextSlot->SetPadding(FMargin(8.0f, 4.0f, 8.0f, 16.0f));

	RestartButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(),
		TEXT("RestartButton"));
	RestartButtonLabel = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("RestartLabel"));
	RestartButtonLabel->SetText(FText::FromString(TEXT("RETRY")));
	RestartButtonLabel->SetJustification(ETextJustify::Center);
	RestartButton->AddChild(RestartButtonLabel);
	RestartButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRestartClicked);
	UVerticalBoxSlot* RestartSlot = ResultsContainer->AddChildToVerticalBox(RestartButton);
	RestartSlot->SetHorizontalAlignment(HAlign_Fill);
	RestartSlot->SetPadding(FMargin(24.0f, 4.0f));

	MainMenuButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(),
		TEXT("MainMenuButton"));
	UTextBlock* MainMenuLabel = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("MainMenuLabel"));
	MainMenuButtonLabel = MainMenuLabel;
	MainMenuLabel->SetText(FText::FromString(TEXT("MAIN MENU")));
	MainMenuLabel->SetJustification(ETextJustify::Center);
	MainMenuButton->AddChild(MainMenuLabel);
	MainMenuButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleMainMenuClicked);
	UVerticalBoxSlot* MainMenuSlot = ResultsContainer->AddChildToVerticalBox(MainMenuButton);
	MainMenuSlot->SetHorizontalAlignment(HAlign_Fill);
	MainMenuSlot->SetPadding(FMargin(24.0f, 4.0f));

	RewardSelection = CreateWidget<URLRewardSelectionWidget>(GetOwningPlayer(), URLRewardSelectionWidget::StaticClass());
	if (RewardSelection)
	{
		RewardSelection->OnSelectionFinished.AddUniqueDynamic(this, &ThisClass::HandleRewardSelectionFinished);
		UCanvasPanelSlot* RewardSlot = RootCanvas->AddChildToCanvas(RewardSelection);
		RewardSlot->SetAnchors(FAnchors(0, 0, 1, 1));
		RewardSlot->SetOffsets(FMargin(0));
	}
}

void URLRunStatusWidget::RefreshDisplay()
{
	if (!BoundGameMode)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const ERLRunState RunState = BoundGameMode->GetRunState();
	const bool bShowingResults =
		RunState == ERLRunState::TutorialCompleted ||
		RunState == ERLRunState::CampaignCleared ||
		RunState == ERLRunState::RunCompleted || RunState == ERLRunState::GameOver;
	const bool bChoosingReward = RunState == ERLRunState::RewardSelection;
	SetVisibility((bShowingResults || bChoosingReward)
		? ESlateVisibility::Visible
		: ESlateVisibility::HitTestInvisible);
	const int32 RoundCount = BoundGameMode->GetRoundCount();
	if (RoundText)
	{
		RoundText->SetText(BoundGameMode->IsCurrentRoundTutorial() && !BoundGameMode->IsLinearCampaign()
			? FText::FromString(TEXT("TUTORIAL"))
			: BoundGameMode->IsEndlessRun()
			? FText::FromString(FString::Printf(TEXT("TEST %02d"),
				FMath::Max(1, BoundGameMode->GetCurrentRoundNumber())))
			: FText::FromString(FString::Printf(
				TEXT("TEST %02d / %02d"),
				FMath::Max(1, BoundGameMode->GetCurrentRoundNumber()),
				FMath::Max(1, RoundCount))));
	}

	if (PhaseText)
	{
		UpdateWaveText();
	}

	UpdateTimerText();
	UpdateStateText();
	UpdateResultsPanel();
	UpdateRewardChoices();
}

void URLRunStatusWidget::HandleRestartClicked()
{
	if (BoundGameMode)
	{
		if (BoundGameMode->GetRunState() == ERLRunState::TutorialCompleted)
		{
			BoundGameMode->StartMainGame();
		}
		else if (BoundGameMode->GetRunState() == ERLRunState::CampaignCleared)
		{
			if (bConfirmingClearExit)
			{
				bConfirmingClearExit = false;
				UpdateResultsPanel();
			}
			else { BoundGameMode->ContinueInEndlessMode(); }
		}
		else
		{
			BoundGameMode->RestartRun();
		}
	}
}

void URLRunStatusWidget::HandleMainMenuClicked()
{
	if (BoundGameMode)
	{
		if (BoundGameMode->GetRunState() == ERLRunState::CampaignCleared)
		{
			if (bConfirmingClearExit)
			{
				UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
			}
			else
			{
				bConfirmingClearExit = true;
				UpdateResultsPanel();
				if (RestartButton) { RestartButton->SetKeyboardFocus(); }
			}
			return;
		}
		BoundGameMode->ReturnToMainMenu();
	}
}

void URLRunStatusWidget::UpdateResultsPanel()
{
	if (!BoundGameMode || !ResultsContainer || !ResultsText || !MainMenuButton)
	{
		return;
	}

	const ERLRunState RunState = BoundGameMode->GetRunState();
	const bool bShowingResults =
		RunState == ERLRunState::TutorialCompleted ||
		RunState == ERLRunState::CampaignCleared ||
		RunState == ERLRunState::RunCompleted || RunState == ERLRunState::GameOver;
	ResultsContainer->SetVisibility(
		bShowingResults ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (!bShowingResults)
	{
		return;
	}

	if (RunState == ERLRunState::CampaignCleared)
	{
		ResultsText->SetText(FText::FromString(bConfirmingClearExit
			? TEXT("EXIT GAME?\nYour current run will end.")
			: TEXT("VALIDATION COMPLETE\nRepeatability requires further testing.\nContinue with your modules in Endless Mode?")));
		if (RestartButtonLabel)
		{
			RestartButtonLabel->SetText(FText::FromString(bConfirmingClearExit
				? TEXT("CANCEL") : TEXT("CONTINUE ENDLESS MODE")));
		}
		if (MainMenuButtonLabel)
		{
			MainMenuButtonLabel->SetText(FText::FromString(bConfirmingClearExit
				? TEXT("CONFIRM EXIT") : TEXT("EXIT GAME")));
		}
		MainMenuButton->SetIsEnabled(true);
		return;
	}
	if (MainMenuButtonLabel) { MainMenuButtonLabel->SetText(FText::FromString(TEXT("MAIN MENU"))); }
	if (RunState == ERLRunState::TutorialCompleted)
	{
		ResultsText->SetText(FText::FromString(TEXT(
			"TUTORIAL COMPLETE — REWARD ACQUIRED\nChoose a reward after each cleared round to strengthen your run.\nStart the main run or return to the main menu.")));
		if (RestartButtonLabel)
		{
			RestartButtonLabel->SetText(FText::FromString(TEXT("START GAME")));
		}
	}
	else
	{
		const FString SessionStatus = RunState == ERLRunState::GameOver
			? TEXT("SUBJECT LOST. EQUIPMENT NOMINAL.\n") : TEXT("SESSION RECORDED.\n");
		ResultsText->SetText(FText::FromString(SessionStatus + (BoundGameMode->IsEndlessRun()
			? FString::Printf(TEXT("TESTS PASSED  %d\nBEST COMBO  %d"),
				BoundGameMode->GetRoundsCleared(), BoundGameMode->GetBestParryCombo())
			: FString::Printf(
			TEXT("TESTS  %d / %d\nBEST COMBO  %d"),
			BoundGameMode->GetRoundsCleared(),
			BoundGameMode->GetRoundCount(),
			BoundGameMode->GetBestParryCombo()))));
		if (RestartButtonLabel)
		{
			RestartButtonLabel->SetText(FText::FromString(TEXT("RETRY")));
		}
	}
	MainMenuButton->SetIsEnabled(BoundGameMode->CanReturnToMainMenu());
}

void URLRunStatusWidget::UpdateInputMode()
{
	APlayerController* PlayerController = GetOwningPlayer();
	if (!PlayerController || !BoundGameMode)
	{
		return;
	}

	const ERLRunState RunState = BoundGameMode->GetRunState();
	if (RunState == ERLRunState::RewardSelection)
	{
		FInputModeGameAndUI InputMode;
		if (RewardSelection)
		{
			if (UWidget* Focus = RewardSelection->GetDefaultFocusTarget()) { InputMode.SetWidgetToFocus(Focus->GetCachedWidget()); }
		}
		PlayerController->SetInputMode(InputMode);
		PlayerController->bShowMouseCursor = true;
	}
	else if (RunState == ERLRunState::TutorialCompleted ||
		RunState == ERLRunState::CampaignCleared ||
		RunState == ERLRunState::RunCompleted || RunState == ERLRunState::GameOver)
	{
		FInputModeUIOnly InputMode;
		if (RunState == ERLRunState::CampaignCleared && RestartButton)
		{
			InputMode.SetWidgetToFocus(RestartButton->GetCachedWidget());
		}
		PlayerController->SetInputMode(InputMode);
		PlayerController->bShowMouseCursor = true;
	}
	else
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PlayerController->SetInputMode(InputMode);
		PlayerController->bShowMouseCursor = true;
	}
}

void URLRunStatusWidget::UpdateTimerText()
{
	if (!BoundGameMode || !TimerText)
	{
		return;
	}

	const ERLRunState RunState = BoundGameMode->GetRunState();
	if (RunState != ERLRunState::PlayingRound)
	{
		TimerText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	TimerText->SetVisibility(ESlateVisibility::HitTestInvisible);
	TimerText->SetText(FText::FromString(FString::Printf(
		TEXT("ENEMIES  %d"),
		BoundGameMode->GetRemainingEnemyCount())));
}

void URLRunStatusWidget::UpdateWaveText()
{
	const bool bTutorial = BoundGameMode && BoundGameMode->IsCurrentRoundTutorial();
	if (TutorialObjectiveText)
	{
		const auto* Controller = GetOwningPlayer<ARLPlayerController>();
		const FText Objective = bTutorial && Controller
			? Controller->GetTutorialObjectiveText(*BoundGameMode) : FText::GetEmpty();
		TutorialObjectiveText->SetText(Objective);
		TutorialObjectiveText->SetVisibility(Objective.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (!BoundGameMode || !PhaseText || !NextPhaseText)
	{
		return;
	}
	if (bTutorial || BoundGameMode->GetRunState() != ERLRunState::PlayingRound)
	{
		PhaseText->SetText(FText::GetEmpty());
		NextPhaseText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const int32 WaveIndex = BoundGameMode->GetCurrentWaveIndex();
	const int32 WaveCount = BoundGameMode->GetCurrentWaveCount();
	const FName WaveName = BoundGameMode->GetCurrentWaveName();
	const FText ExperimentStatus = BoundGameMode->GetArenaExperimentStatus();
	if (!ExperimentStatus.IsEmpty())
	{
		PhaseText->SetText(ExperimentStatus);
		NextPhaseText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (WaveIndex == INDEX_NONE || WaveCount <= 0)
	{
		PhaseText->SetText(FText::GetEmpty());
		NextPhaseText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	PhaseText->SetText(FText::FromString(FString::Printf(
		TEXT("WAVE %d / %d  %s"),
		WaveIndex + 1,
		WaveCount,
		*WaveName.ToString())));
	NextPhaseText->SetVisibility(ESlateVisibility::Collapsed);
}

void URLRunStatusWidget::UpdateStateText()
{
	if (!BoundGameMode || !StateText)
	{
		return;
	}

	switch (BoundGameMode->GetRunState())
	{
	case ERLRunState::Waiting:
		SetStateMessage(
			NSLOCTEXT("ReflectionLab", "CalibrationReady", "AWAITING SUBJECT"),
			FLinearColor(1.0f, 0.75f, 0.15f),
			48);
		break;
	case ERLRunState::Countdown:
	{
		const int32 CountdownNumber = FMath::Max(
			1,
			FMath::CeilToInt(BoundGameMode->GetCountdownRemainingSeconds()));
		SetStateMessage(
			FText::AsNumber(CountdownNumber),
			FLinearColor(1.0f, 0.78f, 0.08f),
			96);
		break;
	}
	case ERLRunState::PlayingRound:
		if (StartMessageRemaining > 0.0f)
		{
			SetStateMessage(
				NSLOCTEXT("ReflectionLab", "CalibrationStart", "TEST ACTIVE"),
				FLinearColor(0.1f, 1.0f, 0.45f),
				56);
		}
		else
		{
			StateText->SetVisibility(ESlateVisibility::Collapsed);
		}
		break;
	case ERLRunState::RewardSelection:
		StateText->SetVisibility(ESlateVisibility::Collapsed);
		break;
	case ERLRunState::AwaitingExit:
		SetStateMessage(
			BoundGameMode->IsLinearCampaign()
				? (BoundGameMode->IsAwaitingChamberEntry()
					? NSLOCTEXT("ReflectionLab", "EnterLinearChamber", "ENTER THE NEXT EXPERIMENT")
					: NSLOCTEXT("ReflectionLab", "LeaveLinearChamber", "EXIT UNLOCKED"))
				: NSLOCTEXT("ReflectionLab", "WalkToChamberExit", "WALK THROUGH THE CYAN EXIT"),
			FLinearColor(0.1f, 0.9f, 1.0f), 36);
		break;
	case ERLRunState::Intermission:
		if (RoundClearMessageRemaining > 0.0f)
		{
			SetStateMessage(
				FText::FromString(BoundGameMode->IsCurrentRoundTutorial()
					? TEXT("TUTORIAL COMPLETE")
					: TEXT("TEST PASSED")),
				FLinearColor(0.1f, 0.9f, 1.0f),
				72);
		}
		else
		{
			SetStateMessage(
				FText::FromString(FString::Printf(
					TEXT("PREPARING NEXT CHAMBER  %d"),
					FMath::CeilToInt(BoundGameMode->GetIntermissionRemainingSeconds()))),
				FLinearColor(1.0f, 0.75f, 0.15f),
				48);
		}
		break;
	case ERLRunState::TutorialCompleted:
		SetStateMessage(
			FText::FromString(TEXT("TUTORIAL COMPLETE")),
			FLinearColor(0.1f, 0.9f, 1.0f),
			64);
		break;
	case ERLRunState::CampaignCleared:
		SetStateMessage(NSLOCTEXT("ReflectionLab", "ValidationComplete", "VALIDATION COMPLETE"),
			FLinearColor(0.1f, 0.9f, 1.0f), 64);
		break;
	case ERLRunState::RunCompleted:
		SetStateMessage(
			FText::FromString(
				RoundClearMessageRemaining > 0.0f
					? TEXT("TEST PASSED")
					: TEXT("SESSION COMPLETE")),
			FLinearColor(0.1f, 0.9f, 1.0f),
			RoundClearMessageRemaining > 0.0f ? 72 : 56);
		break;
	case ERLRunState::GameOver:
		SetStateMessage(
			NSLOCTEXT("ReflectionLab", "SubjectLost", "SUBJECT LOST"),
			FLinearColor(1.0f, 0.08f, 0.03f),
			72);
		break;
	default:
		StateText->SetVisibility(ESlateVisibility::Collapsed);
		break;
	}
}

void URLRunStatusWidget::SetStateMessage(
	const FText& Message,
	const FLinearColor& Color,
	int32 FontSize)
{
	if (!StateText)
	{
		return;
	}

	StateText->SetText(Message);
	StateText->SetColorAndOpacity(Color);
	FSlateFontInfo StateFont = StateText->GetFont();
	StateFont.Size = FontSize;
	StateText->SetFont(StateFont);
	StateText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URLRunStatusWidget::UpdateExplosiveWarning(float DeltaTime)
{
	if (!ExplosiveWarningText)
	{
		return;
	}

	ExplosiveWarningUpdateAccumulator += FMath::Max(0.0f, DeltaTime);
	if (ExplosiveWarningUpdateAccumulator < ExplosiveWarningUpdateInterval)
	{
		return;
	}
	ExplosiveWarningUpdateAccumulator = 0.0f;

	const APawn* PlayerPawn = GetOwningPlayerPawn();
	UWorld* World = GetWorld();
	if (!PlayerPawn || !World ||
		!BoundGameMode || BoundGameMode->GetRunState() != ERLRunState::PlayingRound)
	{
		ExplosiveWarningText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const ARLProjectile* MostUrgentProjectile = nullptr;
	float MostUrgentFuse = TNumericLimits<float>::Max();
	float MostUrgentDistance = TNumericLimits<float>::Max();
	for (TActorIterator<ARLProjectile> Iterator(World); Iterator; ++Iterator)
	{
		const ARLProjectile* Projectile = *Iterator;
		if (!Projectile->IsPoolActive() || !Projectile->IsExplosive() || Projectile->IsReflected())
		{
			continue;
		}

		const FVector ToPlayer = PlayerPawn->GetActorLocation() - Projectile->GetActorLocation();
		const float Distance = ToPlayer.Size();
		if (Distance > ExplosiveWarningDistance)
		{
			continue;
		}

		const FVector Velocity = Projectile->GetVelocity();
		const bool bInsideBlastRadius = Distance <= Projectile->GetExplosionRadius();
		const bool bApproachingPlayer = !Velocity.IsNearlyZero() &&
			FVector::DotProduct(Velocity.GetSafeNormal(), ToPlayer.GetSafeNormal()) > 0.25f;
		if (!bInsideBlastRadius && !bApproachingPlayer)
		{
			continue;
		}

		const float FuseRemaining = Projectile->GetExplosiveFuseRemainingSeconds();
		if (FuseRemaining < MostUrgentFuse ||
			(FMath::IsNearlyEqual(FuseRemaining, MostUrgentFuse) &&
				Distance < MostUrgentDistance))
		{
			MostUrgentProjectile = Projectile;
			MostUrgentFuse = FuseRemaining;
			MostUrgentDistance = Distance;
		}
	}

	if (!MostUrgentProjectile)
	{
		ExplosiveWarningText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const bool bInsideBlastRadius =
		MostUrgentDistance <= MostUrgentProjectile->GetExplosionRadius();
	if (bInsideBlastRadius)
	{
		ExplosiveWarningText->SetText(FText::FromString(FString::Printf(
			TEXT("BLAST DANGER  %.1fs"),
			MostUrgentFuse)));
	}
	else
	{
		ExplosiveWarningText->SetText(FText::FromString(FString::Printf(
			TEXT("EXPLOSIVE INCOMING  %.1fs  %.1fm"),
			MostUrgentFuse,
			MostUrgentDistance / 100.0f)));
	}
	const float Pulse = 0.72f +
		0.28f * FMath::Sin(World->GetTimeSeconds() * 12.0f);
	ExplosiveWarningText->SetRenderOpacity(Pulse);
	ExplosiveWarningText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

FText URLRunStatusWidget::FormatTime(float Seconds)
{
	const int32 TotalSeconds = FMath::Max(0, FMath::CeilToInt(Seconds));
	return FText::FromString(FString::Printf(
		TEXT("%02d:%02d"),
		TotalSeconds / 60,
		TotalSeconds % 60));
}

void URLRunStatusWidget::UpdateRewardChoices()
{
	const bool bChoosingReward = BoundGameMode && BoundGameMode->IsChoosingReward();
	if (RewardSelection) { RewardSelection->Refresh(); }
	if (StatusContainer)
	{
		StatusContainer->SetVisibility(bChoosingReward ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (ARLPlayerController* Controller = Cast<ARLPlayerController>(GetOwningPlayer()))
	{
		Controller->SetGameplayHUDVisible(!bChoosingReward);
	}
}
void URLRunStatusWidget::HandleRewardSelectionFinished(int32 ChoiceIndex)
{
	if (IsValid(BoundGameMode)) { BoundGameMode->SelectReward(ChoiceIndex); }
}
