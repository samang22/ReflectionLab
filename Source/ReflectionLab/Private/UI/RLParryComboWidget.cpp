#include "UI/RLParryComboWidget.h"
#include "UI/RLHudStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Player/RLPlayerCharacter.h"
#include "Engine/World.h"
#include "TimerManager.h"

void URLParryComboWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
	ResetDisplay();
}

void URLParryComboWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (ComboBreakTimeRemaining > 0.0f)
	{
		ComboBreakTimeRemaining = FMath::Max(0.0f, ComboBreakTimeRemaining - InDeltaTime);
		if (ComboBreakTimeRemaining <= 0.0f)
		{
			ResetDisplay();
			return;
		}
	}

	if (bFeedbackActive)
	{
		if (UWorld* World = GetWorld())
		{
			float DisplayTimeRemaining = World->GetTimerManager().GetTimerRemaining(FeedbackTimerHandle);
			if (ComboBreakTimeRemaining > 0.0f)
			{
				DisplayTimeRemaining = FMath::Min(DisplayTimeRemaining, ComboBreakTimeRemaining);
			}
			SetRenderOpacity(FMath::Clamp(DisplayTimeRemaining / FeedbackFadeOutSeconds, 0.0f, 1.0f));
		}
	}

	PopTimeRemaining = FMath::Max(0.0f, PopTimeRemaining - InDeltaTime);
	const float PopAlpha = FMath::Clamp(PopTimeRemaining / 0.12f, 0.0f, 1.0f);
	if (ComboText) { ComboText->SetRenderScale(FVector2D(FMath::Lerp(1.f, 1.12f, PopAlpha))); }
}

void URLParryComboWidget::BindToPlayer(ARLPlayerCharacter* PlayerCharacter)
{
	if (BoundPlayerCharacter)
	{
		BoundPlayerCharacter->OnParryComboChanged.RemoveDynamic(
			this,
			&ThisClass::HandleParryComboChanged);
	}

	BoundPlayerCharacter = PlayerCharacter;
	ResetDisplay();
	if (!BoundPlayerCharacter)
	{
		return;
	}

	BoundPlayerCharacter->OnParryComboChanged.AddUniqueDynamic(
		this,
		&ThisClass::HandleParryComboChanged);
}

void URLParryComboWidget::HandleParryComboChanged(
	int32 ComboCount,
	int32 MultiParryCount,
	int32 EnhancementLevel,
	bool bPerfectParry,
	bool bCloseRangeParry)
{
	if (EnhancementText)
	{
		EnhancementText->SetVisibility(ESlateVisibility::HitTestInvisible);
		const int32 Level = FMath::Clamp(EnhancementLevel, 1, 4);
		FString Cells;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Cells += Index < Level ? TEXT(" \u25A0") : TEXT(" \u25A1");
		}
		EnhancementText->SetText(FText::Format(FText::FromString(TEXT("{0}   {1}")),
			FText::Format(NSLOCTEXT("ReflectionLabCombo", "PowerLevel", "POWER LEVEL {0}"), Level),
			FText::AsCultureInvariant(Cells)));
		EnhancementText->SetColorAndOpacity(
			EnhancementLevel >= 4
				? FLinearColor(1.0f, 0.55f, 0.05f)
				: EnhancementLevel >= 3
					? FLinearColor(0.5f, 0.85f, 1.0f)
					: FLinearColor(0.75f, 0.75f, 0.85f));
	}

	if (ComboCount <= 0)
	{
		if (DisplayedComboCount <= 0)
		{
			ResetDisplay();
			return;
		}

		DisplayedComboCount = 0;
		ComboBreakTimeRemaining = 0.65f;
		PopTimeRemaining = 0.12f;
		SetVisibility(ESlateVisibility::HitTestInvisible);
		if (FeedbackText)
		{
			FeedbackText->SetText(NSLOCTEXT("ReflectionLabCombo", "ComboBreak", "COMBO BREAK"));
			FeedbackText->SetColorAndOpacity(
				FLinearColor(1.0f, 0.12f, 0.05f));
			FeedbackText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (ComboText)
		{
			ComboText->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (ComboProgressBar)
		{
			ComboProgressBar->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (MilestoneText)
		{
			MilestoneText->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	DisplayedComboCount = ComboCount;
	ComboBreakTimeRemaining = 0.0f;
	bFeedbackActive = true;
	SetRenderOpacity(1.0f);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			FeedbackTimerHandle, this, &ThisClass::ResetDisplay, FeedbackDisplaySeconds, false);
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	PopTimeRemaining = 0.12f;

	FText Feedback;
	if (bPerfectParry && bCloseRangeParry)
	{
		Feedback = NSLOCTEXT("ReflectionLabCombo", "PerfectClose", "PERFECT CLOSE!");
	}
	else if (bPerfectParry)
	{
		Feedback = NSLOCTEXT("ReflectionLabCombo", "Perfect", "PERFECT!");
	}
	else if (bCloseRangeParry)
	{
		Feedback = NSLOCTEXT("ReflectionLabCombo", "Close", "CLOSE!");
	}

	if (MultiParryCount > 1)
	{
		const FText MultiParry = FText::Format(NSLOCTEXT("ReflectionLabCombo", "Multi", "MULTI PARRY x{0}"), MultiParryCount);
		Feedback = Feedback.IsEmpty() ? MultiParry
			: FText::Format(NSLOCTEXT("ReflectionLabCombo", "PairedFeedback", "{0}  |  {1}"), Feedback, MultiParry);
	}

	if (FeedbackText)
	{
		FeedbackText->SetColorAndOpacity(FLinearColor(0.3f, 0.9f, 1.0f));
		FeedbackText->SetText(Feedback);
		FeedbackText->SetVisibility(
			Feedback.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (ComboText)
	{
		ComboText->SetVisibility(ESlateVisibility::HitTestInvisible);
		ComboText->SetText(FText::Format(NSLOCTEXT("ReflectionLabCombo", "Count", "{0} COMBO"), ComboCount));
		const FLinearColor ComboColor = ComboCount >= 5
			? FLinearColor(1.0f, 0.65f, 0.05f)
			: ComboCount >= 3
				? FLinearColor(0.05f, 0.75f, 1.0f)
				: FLinearColor::White;
		ComboText->SetColorAndOpacity(ComboColor);
	}

	UpdateMilestoneProgress(ComboCount, EnhancementLevel);
}

void URLParryComboWidget::UpdateMilestoneProgress(int32 ComboCount, int32 EnhancementLevel)
{
	int32 PreviousMilestone = 0;
	int32 NextMilestone = 3;
	if (EnhancementLevel >= 4)
	{
		PreviousMilestone = 9;
		NextMilestone = 9;
	}
	else if (EnhancementLevel >= 3)
	{
		PreviousMilestone = 6;
		NextMilestone = 9;
	}
	else if (EnhancementLevel >= 2)
	{
		PreviousMilestone = 3;
		NextMilestone = 6;
	}

	const bool bReachedFinalMilestone = EnhancementLevel >= 4;
	const float Progress = bReachedFinalMilestone
		? 1.0f
		: NextMilestone == PreviousMilestone
			? 1.0f
			: static_cast<float>(ComboCount - PreviousMilestone) /
				static_cast<float>(NextMilestone - PreviousMilestone);
	if (ComboProgressBar)
	{
		ComboProgressBar->SetVisibility(ESlateVisibility::HitTestInvisible);
		ComboProgressBar->SetPercent(FMath::Clamp(Progress, 0.0f, 1.0f));
	}

	if (MilestoneText)
	{
		MilestoneText->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (bReachedFinalMilestone)
		{
			MilestoneText->SetText(NSLOCTEXT("ReflectionLabCombo", "OverdriveReady", "OVERDRIVE READY"));
		}
		else if (ComboCount == NextMilestone)
		{
			MilestoneText->SetText(NSLOCTEXT("ReflectionLabCombo", "Milestone", "MILESTONE!"));
		}
		else
		{
			MilestoneText->SetText(FText::Format(NSLOCTEXT("ReflectionLabCombo", "NextMilestone", "NEXT: {0}"), NextMilestone));
		}
	}
}

void URLParryComboWidget::BuildWidgetTree()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(),
		TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	UVerticalBox* ComboContainer = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(),
		TEXT("ComboContainer"));
	HudCard = RLHud::Card(WidgetTree, ComboContainer);
	UCanvasPanelSlot* ContainerSlot = RootCanvas->AddChildToCanvas(HudCard);
	ContainerSlot->SetAnchors(FAnchors(.978f, .825f));
	ContainerSlot->SetAlignment(FVector2D(1.0f, 1.0f));
	ContainerSlot->SetAutoSize(true);

	FeedbackText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("FeedbackText"));
	FeedbackText->SetWrapTextAt(290.f);
	FeedbackText->SetJustification(ETextJustify::Right);
	FeedbackText->SetColorAndOpacity(FLinearColor(0.3f, 0.9f, 1.0f));
	FeedbackText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	FeedbackText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));
	FSlateFontInfo FeedbackFont = FeedbackText->GetFont();
	FeedbackFont.Size = 16;
	FeedbackText->SetFont(FeedbackFont);
	UVerticalBoxSlot* FeedbackSlot = ComboContainer->AddChildToVerticalBox(FeedbackText);
	FeedbackSlot->SetHorizontalAlignment(HAlign_Right);

	EnhancementText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("EnhancementText"));
	EnhancementText->SetJustification(ETextJustify::Right);
	EnhancementText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	EnhancementText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	FSlateFontInfo EnhancementFont = EnhancementText->GetFont();
	EnhancementFont.Size = 14;
	EnhancementText->SetFont(EnhancementFont);
	UVerticalBoxSlot* EnhancementSlot = ComboContainer->AddChildToVerticalBox(EnhancementText);
	EnhancementSlot->SetHorizontalAlignment(HAlign_Right);
	EnhancementSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 2.0f));

	ComboText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("ComboText"));
	ComboText->SetRenderTransformPivot(FVector2D(1,.5));
	ComboText->SetJustification(ETextJustify::Right);
	ComboText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	ComboText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
	FSlateFontInfo ComboFont = ComboText->GetFont();
	ComboFont.Size = 29;
	ComboText->SetFont(ComboFont);
	UVerticalBoxSlot* ComboSlot = ComboContainer->AddChildToVerticalBox(ComboText);
	ComboSlot->SetHorizontalAlignment(HAlign_Right);

	USizeBox* ProgressSizeBox = WidgetTree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(),
		TEXT("ProgressSizeBox"));
	ProgressSizeBox->SetWidthOverride(220.0f);
	ProgressSizeBox->SetHeightOverride(8.0f);
	ComboProgressBar = WidgetTree->ConstructWidget<UProgressBar>(
		UProgressBar::StaticClass(),
		TEXT("ComboProgressBar"));
	ComboProgressBar->SetFillColorAndOpacity(FLinearColor(0.05f, 0.75f, 1.0f));
	ProgressSizeBox->AddChild(ComboProgressBar);
	UVerticalBoxSlot* ProgressSlot = ComboContainer->AddChildToVerticalBox(ProgressSizeBox);
	ProgressSlot->SetHorizontalAlignment(HAlign_Right);
	ProgressSlot->SetPadding(FMargin(0.0f, 5.0f, 0.0f, 0.0f));

	MilestoneText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(),
		TEXT("MilestoneText"));
	MilestoneText->SetJustification(ETextJustify::Right);
	MilestoneText->SetColorAndOpacity(FLinearColor(0.65f, 0.8f, 1.0f));
	FSlateFontInfo MilestoneFont = MilestoneText->GetFont();
	MilestoneFont.Size = 13;
	MilestoneText->SetFont(MilestoneFont);
	UVerticalBoxSlot* MilestoneSlot = ComboContainer->AddChildToVerticalBox(MilestoneText);
	MilestoneSlot->SetHorizontalAlignment(HAlign_Right);
	MilestoneSlot->SetPadding(FMargin(0.0f, 3.0f, 0.0f, 0.0f));
}

void URLParryComboWidget::ResetDisplay()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FeedbackTimerHandle);
	}
	bFeedbackActive = false;
	PopTimeRemaining = 0.0f;
	ComboBreakTimeRemaining = 0.0f;
	DisplayedComboCount = 0;
	if (ComboText) { ComboText->SetRenderScale(FVector2D(1.0f)); }
	SetRenderOpacity(1.0f);
	SetVisibility(ESlateVisibility::Collapsed);
	if (ComboProgressBar)
	{
		ComboProgressBar->SetPercent(0.0f);
	}
}
