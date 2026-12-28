#include "UI/RLRunStatusWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "Player/Components/RLSubjectDisposalComponent.h"
#include "Player/RLPlayerCharacter.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr float LossOverlayStart = .42f;
}

bool URLRunStatusWidget::UpdateSubjectLoss()
{
	const auto* Player = Cast<ARLPlayerCharacter>(GetOwningPlayerPawn());
	const auto* Disposal = Player && Player->IsDead()
		? Player->FindComponentByClass<URLSubjectDisposalComponent>() : nullptr;
	const bool bWasActive = LossAge >= 0.f;
	const bool bWasShowingFlatline = bWasActive && LossAge < LossOverlayStart;
	LossAge = Disposal ? Disposal->GetLossAge() : -1.f;
	const bool bActive = LossAge >= 0.f;
	if (bActive != bWasActive)
	{
		// Keep this widget painting, but hide its combat text and block clicks on the results underneath.
		WidgetTree->RootWidget->SetRenderOpacity(bActive ? 0.f : 1.f);
		if (bActive)
		{
			LostNumber = Disposal->GetLostNumber();
			SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	// Show 00 and a flat trace only during the breakup, then hand off to the full-screen ECG.
	const bool bShowFlatline = bActive && LossAge < LossOverlayStart;
	if (bActive && (!bWasActive || bWasShowingFlatline != bShowFlatline))
	{
		if (auto* PC = Cast<ARLPlayerController>(GetOwningPlayer())) { PC->SetGameplayHUDVisible(false, bShowFlatline); }
	}
	return bActive;
}

int32 URLRunStatusWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Clip, Elements, Layer, Style, bParentEnabled);
	if (LossAge < LossOverlayStart || !StateText) { return Layer; }

	// Take over from the in-world breakup, then release the view before control returns.
	constexpr float End = URLSubjectDisposalComponent::LossDuration;
	const float Fade = 1.f - FMath::SmoothStep(End - .40f, End - .04f, LossAge);
	const float Shade = FMath::SmoothStep(LossOverlayStart, .94f, LossAge);
	const bool bShowResults = BoundGameMode && BoundGameMode->GetRunState() == ERLRunState::GameOver;
	const float Reveal = FMath::SmoothStep(.69f, 1.08f, LossAge);
	const float Ink = Fade * Reveal;
	const FVector2f Size(Geometry.GetLocalSize());
	const FVector2f Center = Size * .5f;
	const float Unit = FMath::Min(Size.X / 1600.f, Size.Y / 900.f);
	if (Unit <= 0.f || Shade <= 0.f) { return Layer; }
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const auto Box = [&](int32 Z, FVector2f At, FVector2f Extent, FLinearColor Color)
	{
		FSlateDrawElement::MakeBox(Elements, Layer + Z,
			Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At)), White, ESlateDrawEffect::None, Color);
	};
	Box(1, FVector2f::ZeroVector, Size, FLinearColor(.001f, .005f, .011f, .76f * Shade * (bShowResults ? 1.f : Fade)));
	const float HalfBand = 132.f * Unit * FMath::SmoothStep(.54f, .96f, LossAge);
	if (HalfBand <= 0.f) { return Layer + 1; }
	Box(2, FVector2f(0.f, Center.Y - HalfBand), FVector2f(Size.X, HalfBand * 2.f),
		FLinearColor(.003f, .009f, .016f, .89f * Shade * Fade));

	const FLinearColor Alert(1.f, .088f, .039f, Ink);
	const FLinearColor Muted(.48f, .66f, .73f, Ink);
	const float Hairline = FMath::Max(1.f, Unit);
	for (float Side : {-1.f, 1.f})
	{
		const float Edge = Center.Y + Side * HalfBand;
		Box(3, FVector2f(0.f, Edge), FVector2f(Size.X, Hairline), FLinearColor(.39f, .59f, .66f, .28f * Shade * Fade));
		Box(4, FVector2f(Center.X - 33.f * Unit, Edge - Hairline), FVector2f(66.f * Unit, 3.f * Hairline), Alert);
	}
	if (Ink <= 0.f) { return Layer + 4; }
	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const auto Label = [&](const FText& Text, float Y, float Points, int32 Tracking, FLinearColor Color)
	{
		auto Font = StateText->GetFont();
		Font.Size = FMath::Max(1, FMath::RoundToInt(Points * Unit));
		Font.LetterSpacing = Tracking;
		Font.OutlineSettings.OutlineSize = 0;
		const FVector2f Extent(Measure->Measure(Text, Font));
		const FVector2f At = Center + FVector2f(0.f, Y * Unit) - Extent * .5f;
		FSlateDrawElement::MakeText(Elements, Layer + 5, Geometry.ToPaintGeometry(Extent,
			FSlateLayoutTransform(At)), Text, Font, ESlateDrawEffect::None, Color);
	};
	Label(FText::AsCultureInvariant(FString::Printf(TEXT("#%04d"), LostNumber)), -79.f, 19.f, 180, Muted);
	Label(NSLOCTEXT("ReflectionLab", "SubjectLost", "SUBJECT LOST"), -3.f, 61.f,
		FMath::RoundToInt(45.f + 85.f * (1.f - Reveal)), Alert);

	// The final pulse travels left and disappears, leaving a stationary flat trace.
	const float Pulse = FMath::Lerp(94.f, -230.f, FMath::SmoothStep(.87f, 2.15f, LossAge));
	const float Y = Center.Y + 77.f * Unit;
	TArray<FVector2D> Trace;
	Trace.Emplace(Center.X - 196.f * Unit, Y);
	for (const FVector2f P : {FVector2f(-52,0), FVector2f(-40,-5), FVector2f(-32,0), FVector2f(-15,0),
		FVector2f(-8,8), FVector2f(0,-25), FVector2f(9,15), FVector2f(17,0), FVector2f(30,0),
		FVector2f(47,-7), FVector2f(62,0)})
	{
		const float X = Pulse + P.X;
		if (X > -196.f) { Trace.Emplace(Center.X + X * Unit, Y + P.Y * Unit * FMath::SmoothStep(-196.f, -135.f, X)); }
	}
	Trace.Emplace(Center.X + 196.f * Unit, Y);
	FSlateDrawElement::MakeLines(Elements, Layer + 6, Geometry.ToPaintGeometry(), Trace,
		ESlateDrawEffect::None, Alert, true, 2.f * Hairline);
	Box(7, FVector2f(Center.X + 196.f * Unit, Y) - FVector2f(3.f, 3.f) * Unit, FVector2f(6.f, 6.f) * Unit, Alert);
	return Layer + 7;
}
