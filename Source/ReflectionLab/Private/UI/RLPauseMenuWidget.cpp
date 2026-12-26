#include "UI/RLPauseMenuWidget.h"
#include "UI/RLOptionsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "InputCoreTypes.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "GameFramework/Pawn.h"

#define LOCTEXT_NAMESPACE "ReflectionLabPause"

void URLPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	BuildWidgetTree();
}

void URLPauseMenuWidget::ShowMenu(bool bCanReturnToMainMenu)
{
	if (MainMenuButton) { MainMenuButton->SetIsEnabled(bCanReturnToMainMenu); }
	CancelConfirmation();
	if (auto* Header = Cast<UTextBlock>(GetWidgetFromName(TEXT("ChamberHeading"))))
	{
		const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
		Header->SetText(FText::AsCultureInvariant(FString::Printf(TEXT("REFLECTION LAB    /    TEST  %02d"),Mode ? Mode->GetCurrentRoundNumber() : 0)));
	}
	RefreshRewards();
}

void URLPauseMenuWidget::RefreshRewards()
{
	if (!RewardsText) { return; }
	const APawn* Pawn = GetOwningPlayerPawn();
	const auto* Rewards = Pawn ? Pawn->FindComponentByClass<URLRunRewardComponent>() : nullptr;
	TArray<FText> Entries;
	if (!Rewards || Rewards->GetAcquiredRewards().IsEmpty()) { Entries.Add(LOCTEXT("NoModules", "No modules acquired yet.")); }
	else
	{
		for (const auto& Entry : Rewards->GetAcquiredRewards())
		{
			Entries.Add(FText::Format(LOCTEXT("ModuleEntry", "{0}  x{1}\n{2}"), Entry.Title, Entry.Count, Entry.Description));
		}
	}
	RewardsText->SetText(FText::Format(LOCTEXT("AcquiredModules", "ACQUIRED MODULES\n\n{0}"),
		FText::Join(FText::AsCultureInvariant(TEXT("\n\n")), Entries)));
}

void URLPauseMenuWidget::CancelConfirmation()
{
	Confirmation = ERLPauseConfirmation::None;
	if (TitleText) { TitleText->SetText(LOCTEXT("Paused", "PAUSED")); }
	if (BodyText) { BodyText->SetText(LOCTEXT("ResumeHint", "Press ESC to resume.")); }
	if (MenuButtons) { MenuButtons->SetVisibility(ESlateVisibility::Visible); }
	if (ConfirmationButtons) { ConfirmationButtons->SetVisibility(ESlateVisibility::Collapsed); }
	if (RewardsPanel) { RewardsPanel->SetVisibility(ESlateVisibility::Visible); }
	if (ResumeButton && IsInViewport()) { ResumeButton->SetKeyboardFocus(); }
}

void URLPauseMenuWidget::ShowConfirmation(ERLPauseConfirmation Action)
{
	Confirmation = Action;
	if (RewardsPanel) { RewardsPanel->SetVisibility(ESlateVisibility::Collapsed); }
	if (TitleText)
	{
		TitleText->SetText(Action == ERLPauseConfirmation::RestartRun
			? LOCTEXT("RestartTitle", "RESTART RUN?")
			: LOCTEXT("MainMenuTitle", "BACK TO MAIN MENU?"));
	}
	if (BodyText)
	{
		BodyText->SetText(LOCTEXT("ProgressWarning",
			"Your current run progress and rewards will be lost.\nAre you sure?"));
	}
	if (MenuButtons) { MenuButtons->SetVisibility(ESlateVisibility::Collapsed); }
	if (ConfirmationButtons) { ConfirmationButtons->SetVisibility(ESlateVisibility::Visible); }
	// Default to the safe action, not confirmation.
	if (CancelButton) { CancelButton->SetKeyboardFocus(); }
}

FReply URLPauseMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (!InKeyEvent.IsRepeat())
		{
			if (ARLPlayerController* Controller = GetOwningPlayer<ARLPlayerController>())
			{
				Controller->TogglePauseMenu();
			}
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void URLPauseMenuWidget::HandleOptionsClicked()
{
	URLOptionsWidget::Open(GetOwningPlayer(), this);
}

void URLPauseMenuWidget::HandleResumeClicked()
{
	if (ARLPlayerController* Controller = GetOwningPlayer<ARLPlayerController>())
	{
		Controller->ResumeFromPauseMenu();
	}
}

void URLPauseMenuWidget::HandleRestartClicked()
{
	ShowConfirmation(ERLPauseConfirmation::RestartRun);
}

void URLPauseMenuWidget::HandleMainMenuClicked()
{
	if (MainMenuButton && MainMenuButton->GetIsEnabled())
	{
		ShowConfirmation(ERLPauseConfirmation::MainMenu);
	}
}

void URLPauseMenuWidget::HandleConfirmClicked()
{
	if (ARLPlayerController* Controller = GetOwningPlayer<ARLPlayerController>())
	{
		if (Confirmation == ERLPauseConfirmation::RestartRun) { Controller->RestartFromPauseMenu(); }
		else if (Confirmation == ERLPauseConfirmation::MainMenu) { Controller->ReturnToMainMenuFromPauseMenu(); }
	}
}

void URLPauseMenuWidget::HandleCancelClicked()
{
	CancelConfirmation();
}

void URLPauseMenuWidget::BuildWidgetTree()
{
	if (!WidgetTree || WidgetTree->RootWidget) { return; }
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = Root;
	UBorder* Dimmer = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Dimmer"));
	Dimmer->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.75f));
	UCanvasPanelSlot* DimmerSlot = Root->AddChildToCanvas(Dimmer);
	DimmerSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	DimmerSlot->SetOffsets(FMargin(0.0f));

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PausePanel"));
	Panel->SetBrushColor(FLinearColor(0.008f,0.017f,0.026f, 0.98f));
	Panel->SetPadding(FMargin(40.0f, 32.0f));
	auto* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetStretchDirection(EStretchDirection::DownOnly);
	auto* PanelSlot = Root->AddChildToCanvas(Fit);
	PanelSlot->SetAnchors(FAnchors(.04f,.04f,.96f,.96f));
	PanelSlot->SetOffsets(FMargin(0));
	auto* Bounds = WidgetTree->ConstructWidget<USizeBox>();
	Bounds->SetWidthOverride(1100);
	Bounds->SetHeightOverride(620);
	Fit->SetContent(Bounds);
	Bounds->SetContent(Panel);
	auto* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Panel->SetContent(Columns);
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Content"));
	Columns->AddChildToHorizontalBox(Content)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto* Header = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("ChamberHeading"));
	Header->SetColorAndOpacity(FLinearColor(.58f,.73f,.77f));
	auto FontInfo = Header->GetFont();
	FontInfo.Size = 14;
	Header->SetFont(FontInfo);
	Content->AddChildToVerticalBox(Header)->SetPadding(FMargin(0,0,0,24));

	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Title"));
	TitleText->SetJustification(ETextJustify::Left);
	TitleText->SetColorAndOpacity(FLinearColor(0.1f, 0.9f, 1.0f));
	FSlateFontInfo TitleFont = TitleText->GetFont();
	TitleFont.Size = 32;
	TitleText->SetFont(TitleFont);
	Content->AddChildToVerticalBox(TitleText)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
	BodyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Body"));
	BodyText->SetAutoWrapText(true);
	BodyText->SetJustification(ETextJustify::Left);
	FSlateFontInfo BodyFont = BodyText->GetFont();
	BodyFont.Size = 18;
	BodyText->SetFont(BodyFont);
	UVerticalBoxSlot* BodySlot = Content->AddChildToVerticalBox(BodyText);
	BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
	BodySlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 20.0f));

	RewardsPanel = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RewardsPanel"));
	RewardsPanel->SetWidthOverride(480);
	UScrollBox* RewardsScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RewardsScroll"));
	RewardsPanel->SetContent(RewardsScroll);
	RewardsText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RewardsText"));
	RewardsText->SetAutoWrapText(true);
	FSlateFontInfo RewardFont = RewardsText->GetFont(); RewardFont.Size = 17; RewardsText->SetFont(RewardFont);
	RewardsScroll->AddChild(RewardsText);
	auto* ModuleCard = WidgetTree->ConstructWidget<UBorder>();
	ModuleCard->SetBrushColor(FLinearColor(.012f,.023f,.036f));
	ModuleCard->SetPadding(FMargin(26));
	ModuleCard->SetContent(RewardsPanel);
	Columns->AddChildToHorizontalBox(ModuleCard)->SetPadding(FMargin(42,0,0,0));
	MenuButtons = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MenuButtons"));
	Content->AddChildToVerticalBox(MenuButtons);
	ConfirmationButtons = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ConfirmationButtons"));
	Content->AddChildToVerticalBox(ConfirmationButtons);
	auto AddButton = [this](UVerticalBox* Box, const TCHAR* Name, const FText& Label)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
		Button->SetBackgroundColor(FLinearColor(0.08f, 0.18f, 0.25f));
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Text->SetText(Label);
		Text->SetJustification(ETextJustify::Left);
		Text->SetMargin(FMargin(16.0f, 12.0f));
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = 21;
		Text->SetFont(Font);
		Button->SetContent(Text);
		Box->AddChildToVerticalBox(Button)->SetPadding(FMargin(0.0f, 5.0f));
		return Button;
	};
	ResumeButton = AddButton(MenuButtons, TEXT("ResumeButton"), LOCTEXT("Resume", "RESUME"));
	auto* OptionsButton = AddButton(MenuButtons, TEXT("OptionsButton"), NSLOCTEXT("RLOptions","Title","Settings"));
	OptionsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleOptionsClicked);
	ResumeButton->SetBackgroundColor(FLinearColor(.02f,.48f,.57f));
	RestartButton = AddButton(MenuButtons, TEXT("RestartButton"), LOCTEXT("Restart", "RESTART RUN"));
	MainMenuButton = AddButton(MenuButtons, TEXT("MainMenuButton"), LOCTEXT("MainMenu", "BACK TO MAIN MENU"));
	ConfirmButton = AddButton(ConfirmationButtons, TEXT("ConfirmButton"), LOCTEXT("Confirm", "CONFIRM"));
	CancelButton = AddButton(ConfirmationButtons, TEXT("CancelButton"), LOCTEXT("Cancel", "CANCEL"));
	ResumeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleResumeClicked);
	RestartButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRestartClicked);
	MainMenuButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleMainMenuClicked);
	ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleConfirmClicked);
	CancelButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCancelClicked);
	ShowMenu(true);
}

#undef LOCTEXT_NAMESPACE
