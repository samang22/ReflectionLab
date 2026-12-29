#include "UI/RLRunStatusWidget.h"
#include "UI/RLHudStyle.h"
#include "UI/RLRewardSelectionWidget.h"
#include "Data/RLRunRewardDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Framework/RLLinearChamberComponent.h"

#include "Kismet/KismetSystemLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Combat/RLProjectile.h"
#include "Components/CanvasPanel.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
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

#define LOCTEXT_NAMESPACE "ReflectionLabHUD"

namespace
{
	FText FormatTwoDigits(int32 Value)
	{
		const FNumberFormattingOptions Options = FNumberFormattingOptions().SetUseGrouping(false).SetMinimumIntegralDigits(2);
		return FText::AsNumber(Value, &Options);
	}
}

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

void URLRunStatusWidget::ShowDamage(const FVector& Position, float Amount)
{
	auto* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Canvas) { return; }
	auto* Label = DamageLabels.FindByPredicate([](const FDamageLabel& L) { return L.Text->GetVisibility() == ESlateVisibility::Collapsed; });
	if (!Label && DamageLabels.Num() < 24)
	{
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		auto Font = Text->GetFont();
		Font.Size = 17;
		Font.OutlineSettings.OutlineSize = 2;
		Text->SetFont(Font);
		auto* Entry = Canvas->AddChildToCanvas(Text);
		Entry->SetAutoSize(true);
		Entry->SetAlignment(FVector2D(.5,1));
		Label = &DamageLabels.Add_GetRef({Text, Position, 0.f});
	}
	if (!Label) { Label = &DamageLabels[0]; }
	Label->Position = Position;
	Label->Start = GetWorld()->GetTimeSeconds();
	Label->Text->SetText(FText::AsNumber(FMath::RoundToFloat(Amount*10.f)/10.f));
	Label->Text->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URLRunStatusWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const bool bWasShowingLoss = LossAge >= 0.f;
	if (UpdateSubjectLoss()) { return; }
	if (bWasShowingLoss) { RefreshDisplay(); }
	for (const auto& Label : DamageLabels)
	{
		auto* Text = Label.Text.Get();
		if (!Text || Text->GetVisibility() == ESlateVisibility::Collapsed) { continue; }
		const float Age = GetWorld()->GetTimeSeconds() - Label.Start;
		FVector2D Screen;
		if (Age >= .55f || Age < 0 || !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), Label.Position, Screen, true))
		{
			Text->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		Text->SetRenderOpacity(FMath::Clamp((.55f - Age)*5.f,0.f,1.f));
		CastChecked<UCanvasPanelSlot>(Text->Slot)->SetPosition(Screen - FVector2D(0, 42+Age*90));
	}
	RoundClearMessageRemaining = FMath::Max(
		0.0f,
		RoundClearMessageRemaining - InDeltaTime);
	StartMessageRemaining = FMath::Max(0.0f, StartMessageRemaining - InDeltaTime);
	UpdateTimerText();
	UpdateWaveText();
	UpdateStateText();
	UpdateExplosiveWarning(InDeltaTime);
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

	StatusContainer = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(),
		TEXT("StatusContainer"));
	UCanvasPanelSlot* StatusSlot = RootCanvas->AddChildToCanvas(StatusCard = RLHud::Card(WidgetTree, StatusContainer));
	StatusSlot->SetAnchors(FAnchors(.022f,.03f));
	StatusSlot->SetAlignment(FVector2D(0.f, 0.f));
	StatusSlot->SetAutoSize(true);

	RoundText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("RoundText"));
	RoundText->SetJustification(ETextJustify::Left);
	RoundText->SetColorAndOpacity(FLinearColor(0.55f, 0.85f, 1.0f));
	RoundText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	FSlateFontInfo RoundFont = RoundText->GetFont();
	RoundFont.Size = 14;
	RoundText->SetFont(RoundFont);
	UVerticalBoxSlot* RoundSlot = StatusContainer->AddChildToVerticalBox(RoundText);
	RoundSlot->SetHorizontalAlignment(HAlign_Left);

	TimerText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("TimerText"));
	TimerText->SetJustification(ETextJustify::Left);
	TimerText->SetColorAndOpacity(FLinearColor::White);
	TimerText->SetShadowOffset(FVector2D(1.f, 1.f));
	TimerText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
	FSlateFontInfo TimerFont = TimerText->GetFont();
	TimerFont.Size = 22;
	TimerText->SetFont(TimerFont);
	UVerticalBoxSlot* TimerSlot = StatusContainer->AddChildToVerticalBox(TimerText);
	TimerSlot->SetHorizontalAlignment(HAlign_Left);

	PhaseText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("PhaseText"));
	PhaseText->SetJustification(ETextJustify::Left);
	PhaseText->SetWrapTextAt(360);
	PhaseText->SetColorAndOpacity(FLinearColor(0.7f, 0.75f, 0.85f));
	FSlateFontInfo PhaseFont = PhaseText->GetFont();
	PhaseFont.Size = 14;
	PhaseText->SetFont(PhaseFont);
	// The briefing still determines the card width while the short dodge cue covers it.
	auto* PhaseLayer = WidgetTree->ConstructWidget<UOverlay>();
	StatusContainer->AddChildToVerticalBox(PhaseLayer);
	PhaseLayer->AddChildToOverlay(PhaseText)->SetHorizontalAlignment(HAlign_Left);
	auto* RushCue = WidgetTree->ConstructWidget<UVerticalBox>();
	RushCue->SetVisibility(ESlateVisibility::Collapsed);
	auto* CueSlot = PhaseLayer->AddChildToOverlay(RushCue);
	CueSlot->SetHorizontalAlignment(HAlign_Fill);
	CueSlot->SetVerticalAlignment(VAlign_Center);

	NextPhaseText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("NextPhaseText"));
	NextPhaseText->SetJustification(ETextJustify::Left);
	NextPhaseText->SetColorAndOpacity(RLHud::Danger);
	NextPhaseText->SetText(NSLOCTEXT("ReflectionLabTutorial", "RollTitle", "DODGE ROLL"));
	FSlateFontInfo NextPhaseFont = NextPhaseText->GetFont();
	NextPhaseFont.Size = 14;
	NextPhaseText->SetFont(NextPhaseFont);
	UVerticalBoxSlot* NextPhaseSlot = RushCue->AddChildToVerticalBox(NextPhaseText);
	NextPhaseSlot->SetHorizontalAlignment(HAlign_Left);
	auto* RushSize = WidgetTree->ConstructWidget<USizeBox>();
	RushSize->SetHeightOverride(6.f);
	RushTimer = WidgetTree->ConstructWidget<UProgressBar>();
	RushTimer->SetBorderPadding(FVector2D::ZeroVector);
	RushTimer->SetFillColorAndOpacity(RLHud::Danger);
	RushSize->SetContent(RushTimer);
	RushCue->AddChildToVerticalBox(RushSize);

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

	LossBackdrop = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("LossBackdrop"));
	LossBackdrop->SetColorAndOpacity(FLinearColor(.001f, .005f, .011f, .76f));
	LossBackdrop->SetVisibility(ESlateVisibility::Collapsed);
	auto* BackdropSlot = RootCanvas->AddChildToCanvas(LossBackdrop);
	BackdropSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	BackdropSlot->SetOffsets(FMargin(0));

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
	RestartButtonLabel->SetText(LOCTEXT("Retry", "RETRY"));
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
	MainMenuLabel->SetText(LOCTEXT("MainMenu", "MAIN MENU"));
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

	if (UpdateSubjectLoss()) { return; }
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
			? LOCTEXT("Tutorial", "TUTORIAL")
			: BoundGameMode->IsEndlessRun()
			? FText::Format(LOCTEXT("EndlessRound", "TEST {0}"), FormatTwoDigits(FMath::Max(1, BoundGameMode->GetCurrentRoundNumber())))
			: FText::Format(LOCTEXT("RoundCounter", "TEST {0} / {1}"),
				FormatTwoDigits(FMath::Max(1, BoundGameMode->GetCurrentRoundNumber())), FormatTwoDigits(FMath::Max(1, RoundCount))));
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
	const bool bLost = RunState == ERLRunState::GameOver;
	LossBackdrop->SetVisibility(bLost ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	ResultsContainer->SetVisibility(
		bShowingResults ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (!bShowingResults)
	{
		return;
	}

	auto* ResultsSlot = CastChecked<UCanvasPanelSlot>(ResultsContainer->Slot);
	ResultsSlot->SetAnchors(FAnchors(.5f, bLost ? .5f : .58f));
	ResultsSlot->SetAlignment(FVector2D(.5f, bLost ? .5f : 0.f));
	const FLinearColor ButtonTint = bLost ? FLinearColor(.06f, .15f, .21f) : FLinearColor::White;
	RestartButton->SetBackgroundColor(ButtonTint);
	MainMenuButton->SetBackgroundColor(ButtonTint);

	if (RunState == ERLRunState::CampaignCleared)
	{
		ResultsText->SetText(bConfirmingClearExit
			? LOCTEXT("ConfirmEndSession", "EXIT GAME?\nYour current run will end.")
			: LOCTEXT("ContinueEndlessMessage", "VALIDATION COMPLETE\nRepeatability requires further testing.\nContinue with your modules in Endless Mode?"));
		if (RestartButtonLabel)
		{
			RestartButtonLabel->SetText(bConfirmingClearExit
				? LOCTEXT("Cancel", "CANCEL") : LOCTEXT("ContinueEndless", "CONTINUE ENDLESS MODE"));
		}
		if (MainMenuButtonLabel)
		{
			MainMenuButtonLabel->SetText(bConfirmingClearExit
				? LOCTEXT("ConfirmExit", "CONFIRM EXIT") : LOCTEXT("ExitGame", "EXIT GAME"));
		}
		MainMenuButton->SetIsEnabled(true);
		return;
	}
	if (MainMenuButtonLabel) { MainMenuButtonLabel->SetText(LOCTEXT("MainMenu", "MAIN MENU")); }
	if (RunState == ERLRunState::TutorialCompleted)
	{
		ResultsText->SetText(LOCTEXT("TutorialResult",
			"TUTORIAL COMPLETE — REWARD ACQUIRED\nChoose a reward after each cleared round to strengthen your run.\nStart the main run or return to the main menu."));
		if (RestartButtonLabel)
		{
			RestartButtonLabel->SetText(LOCTEXT("StartGame", "START GAME"));
		}
	}
	else
	{
		const FText SessionStatus = RunState == ERLRunState::GameOver
			? LOCTEXT("FailureHeader", "SUBJECT LOST. EQUIPMENT NOMINAL.") : LOCTEXT("ResultHeader", "SESSION RECORDED.");
		const int32 Cleared = BoundGameMode->GetRoundsCleared();
		const int32 BestCombo = BoundGameMode->GetBestParryCombo();
		ResultsText->SetText(BoundGameMode->IsEndlessRun()
			? FText::Format(LOCTEXT("EndlessResults", "{0}\nTESTS PASSED  {1}\nBEST COMBO  {2}"), SessionStatus, Cleared, BestCombo)
			: FText::Format(LOCTEXT("Results", "{0}\nTESTS  {1} / {2}\nBEST COMBO  {3}"),
				SessionStatus, Cleared, BoundGameMode->GetRoundCount(), BestCombo));
		if (RestartButtonLabel)
		{
			RestartButtonLabel->SetText(LOCTEXT("Retry", "RETRY"));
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
	TimerText->SetText(FText::Format(LOCTEXT("EnemyCounter", "ENEMIES  {0}"), BoundGameMode->GetRemainingEnemyCount()));
}

void URLRunStatusWidget::UpdateWaveText()
{
	const bool bTutorial = BoundGameMode && BoundGameMode->IsCurrentRoundTutorial();
	if (StatusCard && BoundGameMode)
	{
		const bool bBossFight = BoundGameMode->IsLinearCampaign() &&
			BoundGameMode->GetRunState() == ERLRunState::PlayingRound && BoundGameMode->GetChamberBoss();
		StatusCard->SetVisibility(bTutorial || bBossFight || BoundGameMode->IsChoosingReward() ||
			BoundGameMode->GetRunState() == ERLRunState::GameOver
			? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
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
	const bool bPlaying = !bTutorial && BoundGameMode->GetRunState() == ERLRunState::PlayingRound;
	const URLBossChargeComponent* Dash = nullptr;
	// Both initial and relay spawns register the pursuer first in the approach squad.
	if (bPlaying && BoundGameMode->IsLinearCampaign() &&
		BoundGameMode->GetCurrentChamberEncounter() == ERLChamberEncounter::CrossReturnTwins)
	{
		const auto* Room = BoundGameMode->FindComponentByClass<URLLinearChamberComponent>();
		const auto* Runner = Room && !Room->GetApproachEnemies().IsEmpty() ? Room->GetApproachEnemies()[0].Get() : nullptr;
		if (Runner && Runner->IsPoolActive()) { Dash = Runner->FindComponentByClass<URLBossChargeComponent>(); }
	}
	const bool bLocked = Dash && Dash->IsDirectionLocked();
	PhaseText->SetVisibility(bLocked ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	NextPhaseText->GetParent()->SetVisibility(bLocked ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bLocked) { RushTimer->SetPercent(Dash->GetLockProgress()); }
	if (!bPlaying)
	{
		PhaseText->SetText(FText::GetEmpty());
		return;
	}
	const int32 WaveIndex = BoundGameMode->GetCurrentWaveIndex();
	const int32 WaveCount = BoundGameMode->GetCurrentWaveCount();
	const FText ExperimentStatus = BoundGameMode->GetArenaExperimentStatus();
	if (!ExperimentStatus.IsEmpty())
	{
		PhaseText->SetText(ExperimentStatus);
		return;
	}
	if (WaveIndex == INDEX_NONE || WaveCount <= 0)
	{
		PhaseText->SetText(FText::GetEmpty());
		return;
	}

	PhaseText->SetText(FText::Format(LOCTEXT("WaveCounter", "WAVE {0} / {1}  {2}"),
		WaveIndex + 1, WaveCount, BoundGameMode->GetCurrentWaveDisplayName()));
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
				BoundGameMode->IsCurrentRoundTutorial() ? LOCTEXT("TutorialComplete", "TUTORIAL COMPLETE") : LOCTEXT("TestPassed", "TEST PASSED"),
				FLinearColor(0.1f, 0.9f, 1.0f),
				72);
		}
		else
		{
			SetStateMessage(
				FText::Format(LOCTEXT("PreparingChamber", "PREPARING NEXT CHAMBER  {0}"),
					FMath::CeilToInt(BoundGameMode->GetIntermissionRemainingSeconds())),
				FLinearColor(1.0f, 0.75f, 0.15f),
				48);
		}
		break;
	case ERLRunState::TutorialCompleted:
		SetStateMessage(
			LOCTEXT("TutorialComplete", "TUTORIAL COMPLETE"),
			FLinearColor(0.1f, 0.9f, 1.0f),
			64);
		break;
	case ERLRunState::CampaignCleared:
		SetStateMessage(NSLOCTEXT("ReflectionLab", "ValidationComplete", "VALIDATION COMPLETE"),
			FLinearColor(0.1f, 0.9f, 1.0f), 64);
		break;
	case ERLRunState::RunCompleted:
		SetStateMessage(
			RoundClearMessageRemaining > 0.0f ? LOCTEXT("TestPassed", "TEST PASSED") : LOCTEXT("SessionComplete", "SESSION COMPLETE"),
			FLinearColor(0.1f, 0.9f, 1.0f),
			RoundClearMessageRemaining > 0.0f ? 72 : 56);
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

		const float Distance = FVector::Distance(PlayerPawn->GetActorLocation(), Projectile->GetActorLocation());
		if (Distance > ExplosiveWarningDistance || Distance > Projectile->GetExplosionRadius())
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

	const FNumberFormattingOptions OneDecimal = FNumberFormattingOptions().SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
	const FText Fuse = FText::AsNumber(MostUrgentFuse, &OneDecimal);
	ExplosiveWarningText->SetText(FText::Format(LOCTEXT("BlastDanger", "BLAST DANGER  {0}s"), Fuse));
	const float Pulse = 0.72f +
		0.28f * FMath::Sin(World->GetTimeSeconds() * 12.0f);
	ExplosiveWarningText->SetRenderOpacity(Pulse);
	ExplosiveWarningText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

FText URLRunStatusWidget::FormatTime(float Seconds)
{
	const int32 TotalSeconds = FMath::Max(0, FMath::CeilToInt(Seconds));
	return FText::Format(LOCTEXT("ClockTime", "{0}:{1}"), FormatTwoDigits(TotalSeconds / 60), FormatTwoDigits(TotalSeconds % 60));
}

void URLRunStatusWidget::UpdateRewardChoices()
{
	const bool bChoosingReward = BoundGameMode && BoundGameMode->IsChoosingReward();
	if (RewardSelection) { RewardSelection->Refresh(); }
	if (ARLPlayerController* Controller = Cast<ARLPlayerController>(GetOwningPlayer()))
	{
		Controller->SetGameplayHUDVisible(!bChoosingReward && BoundGameMode->GetRunState() != ERLRunState::GameOver);
	}
}
void URLRunStatusWidget::HandleRewardSelectionFinished(int32 ChoiceIndex)
{
	if (IsValid(BoundGameMode)) { BoundGameMode->SelectReward(ChoiceIndex); }
}

#undef LOCTEXT_NAMESPACE
