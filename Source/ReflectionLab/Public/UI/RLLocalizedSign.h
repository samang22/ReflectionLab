#pragma once

#include "Components/WidgetComponent.h"
#include "GameFramework/Actor.h"
#include "RLLocalizedSign.generated.h"

UCLASS()
class REFLECTIONLAB_API URLWorldLabelComponent : public UWidgetComponent
{
	GENERATED_BODY()

public:
	URLWorldLabelComponent();
	void SetLabel(const FText& Text, const FLinearColor& Color, float WorldSize);
};

UCLASS()
class REFLECTIONLAB_API ARLLocalizedSign : public AActor
{
	GENERATED_BODY()

public:
	ARLLocalizedSign();
	void OnConstruction(const FTransform& Transform) override;

protected:
	void BeginPlay() override;

private:
	void UpdateLabel();

	UPROPERTY(VisibleAnywhere, Category="Sign")
	TObjectPtr<URLWorldLabelComponent> WorldLabel;

	UPROPERTY(EditAnywhere, Category="Sign")
	FText Label;

	UPROPERTY(EditAnywhere, Category="Sign")
	FLinearColor LabelColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category="Sign", meta=(ClampMin="1"))
	float WorldSize = 35.0f;
};
