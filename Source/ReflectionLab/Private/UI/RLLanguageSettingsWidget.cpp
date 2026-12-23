#include "UI/RLLanguageSettingsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Framework/RLGameInstance.h"

#define LOCTEXT_NAMESPACE "ReflectionLabLanguage"

void URLLanguageSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!WidgetTree || WidgetTree->RootWidget) { return; }
	auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	auto* Panel = WidgetTree->ConstructWidget<UVerticalBox>();
	WidgetTree->RootWidget = Panel;
	Panel->AddChildToVerticalBox(Row)->SetHorizontalAlignment(HAlign_Center);
	LanguageLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LanguageLabel"));
	LanguageLabel->SetColorAndOpacity(FLinearColor(0.78f, 0.94f, 1.0f));
	auto* LabelSlot = Row->AddChildToHorizontalBox(LanguageLabel);
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	LabelSlot->SetPadding(FMargin(0, 0, 12, 0));

	const auto AddLanguageButton = [this, &Row](FName Name, const FText& Autonym)
	{
		auto* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Text->SetText(Autonym);
		Text->SetMargin(FMargin(12, 5));
		Button->SetContent(Text);
		Row->AddChildToHorizontalBox(Button)->SetPadding(FMargin(4, 0));
		return Button;
	};
	EnglishButton = AddLanguageButton(TEXT("EnglishButton"), FText::AsCultureInvariant(TEXT("English")));
	KoreanButton = AddLanguageButton(TEXT("KoreanButton"), FText::AsCultureInvariant(TEXT("\uD55C\uAD6D\uC5B4")));
	EnglishButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectEnglish);
	KoreanButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectKorean);
	Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* CaptionSlot = Panel->AddChildToVerticalBox(Row);
	CaptionSlot->SetHorizontalAlignment(HAlign_Center);
	CaptionSlot->SetPadding(FMargin(0, 8, 0, 0));
	auto* Toggle = AddLanguageButton(TEXT("SubtitleButton"), FText::GetEmpty());
	auto* Size = AddLanguageButton(TEXT("SubtitleSizeButton"), FText::GetEmpty());
	SubtitleLabel = CastChecked<UTextBlock>(Toggle->GetContent());
	SizeLabel = CastChecked<UTextBlock>(Size->GetContent());
	Toggle->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleSubtitles);
	Size->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleSize);
	RefreshSelection();
}

void URLLanguageSettingsWidget::RefreshSelection()
{
	const auto* Instance = GetGameInstance<URLGameInstance>();
	if (!Instance || !LanguageLabel || !EnglishButton || !KoreanButton) { return; }
	SubtitleLabel->SetText(Instance->AreSubtitlesEnabled() ? LOCTEXT("SubOn", "Subtitles: On") : LOCTEXT("SubOff", "Subtitles: Off"));
	const int32 Size = Instance->GetSubtitleSize();
	SizeLabel->SetText(Size == 0 ? LOCTEXT("SubSmall", "Size: Small") :
		Size == 2 ? LOCTEXT("SubLarge", "Size: Large") : LOCTEXT("SubDefault", "Size: Default"));
	const bool bKoreanSelected = Instance->GetGameLanguage() == TEXT("ko");
	EnglishButton->SetIsEnabled(bKoreanSelected);
	KoreanButton->SetIsEnabled(!bKoreanSelected);
	LanguageLabel->SetText(FText::Format(LOCTEXT("SelectedLanguage", "Language: {0}"), bKoreanSelected
		? FText::AsCultureInvariant(TEXT("\uD55C\uAD6D\uC5B4")) : FText::AsCultureInvariant(TEXT("English"))));
}

void URLLanguageSettingsWidget::SelectEnglish() { SelectLanguage(TEXT("en")); }
void URLLanguageSettingsWidget::SelectKorean() { SelectLanguage(TEXT("ko")); }

void URLLanguageSettingsWidget::SelectLanguage(const FString& Language)
{
	if (auto* Instance = GetGameInstance<URLGameInstance>(); Instance && Instance->SetGameLanguage(Language))
	{
		RefreshSelection();
	}
}

void URLLanguageSettingsWidget::ToggleSubtitles()
{
	if (auto* Instance = GetGameInstance<URLGameInstance>())
	{
		Instance->SetSubtitleOptions(!Instance->AreSubtitlesEnabled(), Instance->GetSubtitleSize());
		RefreshSelection();
	}
}

void URLLanguageSettingsWidget::CycleSize()
{
	if (auto* Instance = GetGameInstance<URLGameInstance>())
	{
		Instance->SetSubtitleOptions(Instance->AreSubtitlesEnabled(), (Instance->GetSubtitleSize() + 1) % 3);
		RefreshSelection();
	}
}

#undef LOCTEXT_NAMESPACE
