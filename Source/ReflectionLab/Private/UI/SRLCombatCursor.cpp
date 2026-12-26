#include "UI/SRLCombatCursor.h"
#include "Framework/RLUserOptions.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLParryProgressionComponent.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

void FRLCursorFeedback::Success(int32 Shots, bool bWasPerfect)
{
	// Chain resets and perfect rolls also publish combo changes.
	if (Shots <= 0) { return; }
	ResponseAge = 0.f;
	bPerfect = bWasPerfect;
}

void FRLCursorFeedback::Advance(float Seconds, bool bAiming, bool bCoolingDown)
{
	Aim = FMath::Clamp(Aim + (bAiming ? 1.f : -1.f) * Seconds / .12f, 0.f, 1.f);
	ResponseAge = FMath::Min(1.f, ResponseAge + Seconds);
	bCooldown = bCoolingDown;
}

float FRLCursorFeedback::Radius() const
{
	const float Recoil = 1.f - FMath::SmoothStep(0.f, .19f, ResponseAge);
	return 12.f - 3.f * FMath::SmoothStep(0.f, 1.f, Aim) + 3.f * Recoil;
}

float FRLCursorFeedback::Flash() const
{
	return bPerfect ? 1.f - FMath::SmoothStep(0.f, .22f, ResponseAge) : 0.f;
}

void SRLCombatCursor::OnCombo(int32, int32 Shots, int32, bool bPerfect, bool)
{
	Feedback.Success(Shots, bPerfect);
}

void SRLCombatCursor::Update(ARLPlayerCharacter* Player, bool bCombat)
{
	const auto& Options = FRLUserOptions::Get(Player);
	CursorScale = Options.CursorScale;
	FlashScale = Options.Flash;
	auto* Next = Player ? Player->GetParryProgressionComponent() : nullptr;
	if (Source.Get() != Next)
	{
		if (Source.IsValid()) { Source->OnParryComboChanged.RemoveAll(this); }
		Source = Next;
		if (Next) { Next->OnParryComboChanged.AddSP(this, &SRLCombatCursor::OnCombo); }
		Feedback = {};
	}
	// Real seconds keep the cursor responsive during aim dilation and hit stop.
	const double Now = FPlatformTime::Seconds();
	const float Seconds = static_cast<float>(FMath::Clamp(Now - LastUpdate, 0., .05));
	LastUpdate = Now;
	if (!bCombat || !Player || Player->IsDead()) { Feedback = {}; return; }
	const auto* Parry = Player->GetParryComponent();
	Feedback.Advance(Seconds, Parry->GetAimPath().Num() >= 2, Parry->IsOnCooldown());
}

int32 SRLCombatCursor::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const
{
	const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	static const FSlateRoundedBoxBrush Dot(FLinearColor::White);
	const FLinearColor Ink(.003f, .006f, .009f);
	const FLinearColor Cyan(0.f, .87f, 1.f);
	const float Flash = Feedback.Flash() * FlashScale;
	const auto Corner = FMath::Lerp(FLinearColor::White, Cyan, Flash);
	const auto Accent = FMath::Lerp(Feedback.bCooldown ? FLinearColor(.28f, .36f, .39f) : Cyan, Cyan, Flash);
	// Snap once in screen pixels, then mirror whole-pixel rectangles about that hotspot.
	const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
	const FVector2f Origin(Geometry.GetAbsolutePosition());
	const FVector2f Hotspot = Origin + FVector2f(Geometry.GetLocalSize()) * (.5f * Scale);
	const FVector2f Center(FMath::RoundToFloat(Hotspot.X), FMath::RoundToFloat(Hotspot.Y));
	const int32 Radius = FMath::RoundToInt(Feedback.Radius());

	auto Box = [&](int32 Offset, int32 X, int32 Y, int32 W, int32 H, const FLinearColor& Color, bool bSoft = false)
	{
		auto Snap = [this](int32 V) { return FMath::RoundToInt(FMath::Abs(V) * CursorScale) * FMath::Sign(V); };
		W = FMath::Max(1, Snap(X + W) - Snap(X));
		H = FMath::Max(1, Snap(Y + H) - Snap(Y));
		const FVector2f Position = (Center - Origin + FVector2f(Snap(X), Snap(Y))) / Scale;
		FSlateDrawElement::MakeBox(Elements, Layer + Offset,
			Geometry.ToPaintGeometry(FVector2f(W, H) / Scale, FSlateLayoutTransform(Position)),
			bSoft ? &Dot : White, ESlateDrawEffect::None, Color);
	};

	for (int32 X : {-1, 1})
	{
		for (int32 Y : {-1, 1})
		{
			// Distances are measured inward from the outer corner. Only the radius animates.
			auto CornerBox = [&](int32 LayerOffset, int32 Inset, int32 W, int32 H, const FLinearColor& Tint, bool bSoft = false)
			{
				const int32 Edge = Radius - Inset;
				Box(LayerOffset, X > 0 ? Edge - W : -Edge, Y > 0 ? Edge - H : -Edge, W, H, Tint, bSoft);
			};
			if (Flash > 0.f)
			{
				for (int32 Pad : {1, 2, 3})
				{
					const FLinearColor Light(0.f, .83f, 1.f, Flash * .24f / Pad);
					CornerBox(0, -Pad, 6 + 2 * Pad, 4 + 2 * Pad, Light, true);
					CornerBox(0, -Pad, 4 + 2 * Pad, 6 + 2 * Pad, Light, true);
				}
			}
			CornerBox(1, 0, 6, 4, Ink);
			CornerBox(1, 0, 4, 6, Ink);
			CornerBox(2, 1, 4, 2, Corner);
			CornerBox(2, 1, 2, 4, Corner);
		}
		const int32 Side = X > 0 ? Radius - 6 : -Radius;
		Box(1, Side, -2, 6, 4, Ink);
		Box(2, Side + 1, -1, 4, 2, Accent);
	}
	Box(1, -2, -2, 4, 4, Ink);
	Box(2, -1, -1, 2, 2, FLinearColor::White);
	return Layer + 2;
}
