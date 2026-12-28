#include "UI/RLPlayerHealthWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Spacer.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Player/RLPlayerCharacter.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace RLVitals
{
	constexpr float Width = 504.f;
	constexpr float Height = 88.f;
	constexpr float CenterY = Height * .5f;
	constexpr int32 WarningHealth = 2;

	// The divider marks half health. Adding capacity never moves the readout or wraps the meter.
	struct FCellLayout
	{
		static constexpr float Start = 168.f;
		static constexpr float End = Width - 23.f;
		explicit FCellLayout(int32 Count)
			: Split((Count + 1) / 2)
			, Gap(FMath::Min(5.f, (End - Start) * .2f / Count))
			, CellWidth((End - Start - (Count - 1 + (Count > 1 ? 1 : 0)) * Gap) / Count)
		{}

		float Left(int32 Index) const
		{
			return Start + Index * (CellWidth + Gap) + (Index >= Split ? Gap : 0.f);
		}

		int32 Split;
		float Gap;
		float CellWidth;
	};

	float Pulse(float Seconds, int32 Health)
	{
		if (Health == 0) { return 0.f; }
		const float Period = Health <= WarningHealth ? .46f : .96f;
		const float Phase = FMath::Frac(Seconds / Period);
		return FMath::SmoothStep(0.f, .09f, Phase) * (1.f - FMath::SmoothStep(.09f, .34f, Phase));
	}

	float Flash(float Age, float Duration)
	{
		return Duration > 0.f ? 1.f - FMath::SmoothStep(.2f * Duration, Duration, Age) : 0.f;
	}
}

void URLPlayerHealthWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<USpacer>();
	}
	// UE resets the viewport anchors to the origin when setting the desired size.
	SetDesiredSizeInViewport(FVector2D(RLVitals::Width, RLVitals::Height) * (SegmentDisplaySize / 24.f));
	SetAnchorsInViewport(FAnchors(.022f, .825f));
	SetAlignmentInViewport(FVector2D(0.f, 1.f));
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ForceVolatile(true);
}

void URLPlayerHealthWidget::NativeDestruct()
{
	BindToPlayer(nullptr);
	Super::NativeDestruct();
}

void URLPlayerHealthWidget::BindToPlayer(ARLPlayerCharacter* PlayerCharacter)
{
	if (BoundPlayerCharacter)
	{
		BoundPlayerCharacter->OnHealthChanged.RemoveDynamic(this, &ThisClass::HandleHealthChanged);
	}

	BoundPlayerCharacter = PlayerCharacter;
	CellChangeTimes.Reset();
	FilledCells = 0;
	if (!BoundPlayerCharacter)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	BoundPlayerCharacter->OnHealthChanged.AddUniqueDynamic(this, &ThisClass::HandleHealthChanged);
	HandleHealthChanged(BoundPlayerCharacter->GetCurrentHealth(), BoundPlayerCharacter->GetMaxHealth());
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URLPlayerHealthWidget::HandleHealthChanged(float CurrentHealth, float MaxHealth)
{
	const int32 Previous = FilledCells;
	const int32 Capacity = FMath::Max(1, FMath::CeilToInt(MaxHealth));
	FilledCells = FMath::Clamp(FMath::CeilToInt(CurrentHealth), 0, Capacity);
	Readout = FText::AsCultureInvariant(FString::Printf(TEXT("%02d"), FilledCells));

	// Bind/redeploy is a fresh reading. Keep independent flash times for rapid or multi-point hits.
	if (Previous == 0 || Capacity != CellChangeTimes.Num())
	{
		CellChangeTimes.Init(-UE_BIG_NUMBER, Capacity);
	}
	if (Previous == 0) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const int32 Last = FMath::Min(Capacity, FMath::Max(Previous, FilledCells));
	for (int32 I = FMath::Min(Previous, FilledCells); I < Last; ++I)
	{
		CellChangeTimes[I] = Now;
	}
}

int32 URLPlayerHealthWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	using namespace RLVitals;
	Layer = Super::NativePaint(Args, Geometry, Clip, Elements, Layer, Style, bParentEnabled);
	if (CellChangeTimes.IsEmpty() || !GetWorld()) { return Layer; }
	const FVector2f Size(Geometry.GetLocalSize());
	const float Unit = FMath::Min(Size.X / Width, Size.Y / Height);
	if (Unit <= 0.f) { return Layer; }

	const float Now = GetWorld()->GetTimeSeconds();
	const bool bWarning = FilledCells <= WarningHealth;
	const float Beat = Pulse(Now, FilledCells);
	const FLinearColor Tint = Style.GetColorAndOpacityTint();
	const FLinearColor Active = bWarning ? WarningColor : FilledColor;
	const FLinearColor Light(.93f, .97f, 1.f);
	const FLinearColor Signal = FMath::Lerp(Active, Light, Beat * .35f);
	const FLinearColor Body = FLinearColor::FromSRGBColor(FColor(16, 36, 49));

	// Batch the housing and meter into a single draw. All five-sided tiles share the same baseline.
	const auto& Brush = FCoreStyle::Get().GetBrush("WhiteBrush")->GetRenderingResource(Size,
		Geometry.GetAccumulatedLayoutTransform().GetScale());
	const auto* Proxy = Brush.GetResourceProxy();
	const FVector2f UV = Proxy ? Proxy->StartUV + Proxy->SizeUV * .5f : FVector2f(.5f, .5f);
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
	Vertices.Reserve((CellChangeTimes.Num() + 1) * 5);
	Indices.Reserve((CellChangeTimes.Num() + 1) * 9);
	const auto Tile = [&](float X, float Y, float W, float H, float Cut, const FLinearColor& Color)
	{
		const SlateIndex First = static_cast<SlateIndex>(Vertices.Num());
		const FColor Packed = (Color * Tint).ToFColor(true);
		for (const auto P : {FVector2f(X,Y), FVector2f(X+W,Y), FVector2f(X+W,Y+H-Cut),
			FVector2f(X+W-Cut,Y+H), FVector2f(X,Y+H)})
		{
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Enabled>(
				Geometry.GetAccumulatedRenderTransform(), P * Unit, UV, Packed));
		}
		for (int32 Index : {0,1,2, 0,2,3, 0,3,4}) { Indices.Add(First + Index); }
	};
	Tile(0.f, 0.f, Width, Height, 20.f, Body);
	const FCellLayout Layout(CellChangeTimes.Num());
	for (int32 I = 0; I < CellChangeTimes.Num(); ++I)
	{
		const bool bFull = I < FilledCells;
		const float Intensity = Flash(Now - CellChangeTimes[I], FeedbackDuration);
		const FLinearColor Color = FMath::Lerp(bFull ? Active : EmptyColor,
			bFull ? RecoveryColor : DamageColor, Intensity);
		Tile(Layout.Left(I), CenterY - 18.f, Layout.CellWidth, 36.f, FMath::Min(5.f, Layout.CellWidth * .2f), Color);
	}
	FSlateDrawElement::MakeCustomVerts(Elements, Layer + 1, Brush, Vertices, Indices, nullptr, 0, 0);

	TArray<FVector2D> Trace;
	if (FilledCells > 0)
	{
		const float Amplitude = .78f + .46f * Beat;
		for (const auto P : {FVector2f(19,0), FVector2f(29,0), FVector2f(34,-7), FVector2f(40,15),
			FVector2f(48,-20), FVector2f(55,7), FVector2f(60,-4), FVector2f(64,0), FVector2f(74,0)})
		{
			Trace.Emplace(P.X * Unit, (CenterY + P.Y * Amplitude) * Unit);
		}
	}
	else
	{
		Trace.Emplace(19.f * Unit, CenterY * Unit);
		Trace.Emplace(74.f * Unit, CenterY * Unit);
	}
	FSlateDrawElement::MakeLines(Elements, Layer + 2, Geometry.ToPaintGeometry(), Trace,
		ESlateDrawEffect::None, (FilledCells == 0 ? DamageColor : Signal) * Tint, true, (3.6f + Beat) * Unit);

	const auto Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(1, FMath::RoundToInt(37.f * Unit)));
	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FVector2f TextSize(Measure->Measure(Readout, Font));
	const FVector2f At = FVector2f(121.f, CenterY) * Unit - TextSize * .5f;
	FSlateDrawElement::MakeText(Elements, Layer + 2, Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(At)),
		Readout, Font, ESlateDrawEffect::None, (bWarning ? Active : Light) * Tint);
	return Layer + 2;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLVitalMonitorTest, "ReflectionLab.UI.VitalMonitor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLVitalMonitorTest::RunTest(const FString& Parameters)
{
	using namespace RLVitals;
	for (const int32 Capacity : {1, 9, 10, 11, 12, 20})
	{
		const FCellLayout Layout(Capacity);
		TestEqual(TEXT("First cell stays clear of readout"), Layout.Left(0), FCellLayout::Start);
		TestTrue(TEXT("Constant right edge"), FMath::IsNearlyEqual(
			Layout.Left(Capacity - 1) + Layout.CellWidth, FCellLayout::End, .001f));
		for (int32 I = 1; I < Capacity; ++I)
		{
			const float Space = Layout.Left(I) - Layout.Left(I - 1) - Layout.CellWidth;
			TestTrue(TEXT("Only the midpoint has a double gap"),
				FMath::IsNearlyEqual(Space, Layout.Gap * (I == Layout.Split ? 2.f : 1.f), .001f));
		}
	}
	TestTrue(TEXT("First normal beat"), Pulse(.09f, 3) > .9f);
	TestTrue(TEXT("Two HP beats again during normal rest"), Pulse(.50f, 2) > .9f && Pulse(.50f, 3) == 0.f);
	TestEqual(TEXT("No beat on death"), Pulse(.50f, 0), 0.f);
	TestEqual(TEXT("Hit is immediately visible"), Flash(0.f, .3f), 1.f);
	TestEqual(TEXT("Hit flash settles"), Flash(.31f, .3f), 0.f);
	return true;
}
#endif
