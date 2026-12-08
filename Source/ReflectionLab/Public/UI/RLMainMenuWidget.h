#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RLMainMenuWidget.generated.h"

class UVerticalBox;
class URLLanguageSettingsWidget;

UCLASS()
class REFLECTIONLAB_API URLMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void HandleTutorialClicked();

	UFUNCTION()
	void HandleStartGameClicked();

	UFUNCTION()
	void HandleOptionsClicked();
	UFUNCTION()
	void HandleOptionsBackClicked();

	UFUNCTION()
	void HandleExitGameClicked();

	void BuildWidgetTree();
	void OpenGameplayLevel(const FString& RunMode) const;

	UPROPERTY(EditDefaultsOnly, Category = "Navigation")
	FName GameplayLevelName = TEXT("/Game/ReflectionLab/Maps/Main");

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> MenuContainer;
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> OptionsContainer;
	UPROPERTY(Transient)
	TObjectPtr<URLLanguageSettingsWidget> LanguageSettings;
};
