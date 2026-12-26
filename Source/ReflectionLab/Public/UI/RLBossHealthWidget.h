#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RLBossHealthWidget.generated.h"

class ARLEnemyCharacter;
class UProgressBar;
class UTextBlock;

UCLASS()
class REFLECTIONLAB_API URLBossHealthWidget : public UUserWidget
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
private:
	TWeakObjectPtr<ARLEnemyCharacter> BoundBoss;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> HealthBar;
	UPROPERTY(Transient) TObjectPtr<UWidget> Panel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Title;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Vital;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Cue;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Detail;
	UPROPERTY(Transient) TArray<TObjectPtr<UProgressBar>> Cells;
	void UpdateMechanic(ARLEnemyCharacter& Boss, const class URLLinearChamberComponent* Room);
	float RefreshDelay = 0.f;
	float SearchDelay = 0.0f;
};
