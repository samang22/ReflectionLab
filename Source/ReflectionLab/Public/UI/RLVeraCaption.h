#pragma once

#include "Blueprint/UserWidget.h"
#include "Data/RLVeraDialogue.h"
#include "RLVeraCaption.generated.h"

UCLASS()
class REFLECTIONLAB_API URLVeraCaption : public UUserWidget
{
	GENERATED_BODY()
public:
	bool StartLine(const FRLVeraLine& Line, USoundWave* Sound, TConstArrayView<USoundWave*> FollowUps = {},
		bool bTimeFragments = false);
	void Refresh();
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
private:
	UFUNCTION() void FinishLine();
	void PlayClip(UAudioComponent* Clip);
	void StopLine();
	void HideCaption();
	void SetIndicators(bool bLit);

	UPROPERTY(Transient) TObjectPtr<class UTextBlock> Caption;
	UPROPERTY(Transient) TObjectPtr<class UBorder> Panel;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> Audio;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundWave>> Remaining;
	FString English;
	FString Korean;
	int32 Priority = 0;
	bool bTimedSequence = false;
	FTimerHandle CaptionTimer;
};
