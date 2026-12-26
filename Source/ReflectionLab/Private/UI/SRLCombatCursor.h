#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ARLPlayerCharacter;
class URLParryProgressionComponent;

struct FRLCursorFeedback
{
	float Aim = 0.f;
	float ResponseAge = 1.f;
	bool bPerfect = false;
	bool bCooldown = false;

	void Success(int32 Shots, bool bWasPerfect);
	void Advance(float Seconds, bool bAiming, bool bCoolingDown);
	float Radius() const;
	float Flash() const;
};

class SRLCombatCursor final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SRLCombatCursor) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }
	void SetPreviewScale(float Value) { CursorScale = Value; Invalidate(EInvalidateWidgetReason::Paint); }
	void Update(ARLPlayerCharacter* Player, bool bCombat);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(64, 64); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override;

private:
	friend class FRLCombatCursorTest;
	TWeakObjectPtr<URLParryProgressionComponent> Source;
	FRLCursorFeedback Feedback;
	float CursorScale = 1.f, FlashScale = 1.f;
	double LastUpdate = 0.;
	void OnCombo(int32, int32 Shots, int32, bool bPerfect, bool);
};
