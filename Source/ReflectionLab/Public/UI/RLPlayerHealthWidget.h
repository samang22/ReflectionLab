#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RLPlayerHealthWidget.generated.h"

class ARLPlayerCharacter;

UCLASS()
class REFLECTIONLAB_API URLPlayerHealthWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void BindToPlayer(ARLPlayerCharacter* PlayerCharacter);
	// The widget occupies the monitor alone, so combat markers can use its exact viewport bounds.
	const UWidget* GetHudCard() const { return this; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	UFUNCTION()
	void HandleHealthChanged(float CurrentHealth, float MaxHealth);

	UPROPERTY(Transient)
	TObjectPtr<ARLPlayerCharacter> BoundPlayerCharacter;

	UPROPERTY(EditDefaultsOnly, Category = "Health UI")
	FLinearColor FilledColor = FLinearColor::FromSRGBColor(FColor(109, 234, 250));

	UPROPERTY(EditDefaultsOnly, Category = "Health UI")
	FLinearColor EmptyColor = FLinearColor::FromSRGBColor(FColor(52, 80, 95));

	UPROPERTY(EditDefaultsOnly, Category = "Health UI")
	FLinearColor WarningColor = FLinearColor::FromSRGBColor(FColor(255, 112, 65));

	UPROPERTY(EditDefaultsOnly, Category = "Health UI")
	FLinearColor DamageColor = FLinearColor(1.f, .045f, .025f);

	UPROPERTY(EditDefaultsOnly, Category = "Health UI")
	FLinearColor RecoveryColor = FLinearColor(.3f, 1.f, .65f);

	UPROPERTY(EditDefaultsOnly, Category = "Health UI", meta = (ClampMin = "0.0"))
	float FeedbackDuration = .3f;

	UPROPERTY(EditDefaultsOnly, Category = "Health UI|Layout", meta = (ClampMin = "24.0", ClampMax = "96.0"))
	float SegmentDisplaySize = 24.f;

	// Retain serialized defaults for the old glyph layout and debris effect.
	UPROPERTY(meta = (DeprecatedProperty))
	float SegmentVerticalOffset = 6.f;
	UPROPERTY(meta = (DeprecatedProperty))
	int32 DamageFragmentCount = 8;
	UPROPERTY(meta = (DeprecatedProperty))
	float DamageFragmentLifetime = .75f;
	UPROPERTY(meta = (DeprecatedProperty))
	float DamageFragmentGravity = 650.f;

	int32 FilledCells = 0;
	FText Readout;
	TArray<float> CellChangeTimes;
};
