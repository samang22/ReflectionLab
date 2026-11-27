#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RLBossHealthWidget.generated.h"

class ARLEnemyCharacter;
class UProgressBar;
class UVerticalBox;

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
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Panel;
	float SearchDelay = 0.0f;
};
