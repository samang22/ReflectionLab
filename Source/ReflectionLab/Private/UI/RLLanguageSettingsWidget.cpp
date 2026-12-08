#include "UI/RLLanguageSettingsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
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
	WidgetTree->RootWidget = Row;
	LanguageLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LanguageLabel"));
	LanguageLabel->SetColorAndOpacity(FLinearColor(0.78f, 0.94f, 1.0f));
	auto* LabelSlot = Row->AddChildToHorizontalBox(LanguageLabel);
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	LabelSlot->SetPadding(FMargin(0, 0, 12, 0));

	const auto AddLanguageButton = [this, Row](FName Name, const FText& Autonym)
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
	RefreshSelection();
}

void URLLanguageSettingsWidget::RefreshSelection()
{
	const auto* Instance = GetGameInstance<URLGameInstance>();
	if (!Instance || !LanguageLabel || !EnglishButton || !KoreanButton) { return; }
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

#undef LOCTEXT_NAMESPACE
