#pragma once

#include "Blueprint/UserWidget.h"
#include "RLLanguageSettingsWidget.generated.h"

class UButton;
class UTextBlock;

UCLASS()
class REFLECTIONLAB_API URLLanguageSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void RefreshSelection();

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION() void ToggleSubtitles();
	UFUNCTION() void CycleSize();
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SubtitleLabel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SizeLabel;
	UFUNCTION() void SelectEnglish();
	UFUNCTION() void SelectKorean();
	void SelectLanguage(const FString& Language);
	UPROPERTY(Transient) TObjectPtr<UButton> EnglishButton;
	UPROPERTY(Transient) TObjectPtr<UButton> KoreanButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LanguageLabel;
};
