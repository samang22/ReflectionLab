#pragma once

#include "Blueprint/UserWidget.h"
#include "RLOptionsWidget.generated.h"

UCLASS()
class REFLECTIONLAB_API URLOptionsWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	static void Open(APlayerController* Owner, UUserWidget* Parent);
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
#if WITH_DEV_AUTOMATION_TESTS
	void TestPage(int32 Index, const FString& ApplyLanguage = {});
	void TestGraphics(class FAutomationTestBase& Test);
#endif
private:
	TWeakObjectPtr<UUserWidget> ReturnTo;
	TSharedPtr<class SRLOptions> Screen;
	void CloseOptions();
};
