#include "UI/SRLCombatCursor.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/SBoxPanel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLCombatCursorTest, "ReflectionLab.UI.CombatCursor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLCombatCursorTest::RunTest(const FString&)
{
	FRLCursorFeedback Feedback;
	TestEqual(TEXT("Resting diameter"), Feedback.Radius() * 2.f, 24.f);
	Feedback.Success(0, true);
	TestEqual(TEXT("Combo-only event does not flash"), Feedback.Flash(), 0.f);
	Feedback.Advance(.12f, true, false);
	TestEqual(TEXT("Aim contracts"), Feedback.Radius(), 9.f);
	Feedback.Success(1, false);
	TestEqual(TEXT("Recoil also works while aiming"), Feedback.Radius(), 12.f);
	TestEqual(TEXT("No normal flash"), Feedback.Flash(), 0.f);
	Feedback.Advance(.25f, false, true);
	TestTrue(TEXT("Cooldown accent"), Feedback.bCooldown);
	Feedback.Success(3, true);
	TestEqual(TEXT("Multi-parry pulses once"), Feedback.Radius(), 15.f);
	TestEqual(TEXT("Perfect flash"), Feedback.Flash(), 1.f);
	Feedback.Advance(.25f, false, false);
	TestTrue(TEXT("Restored"), Feedback.Radius() == 12.f && Feedback.Flash() == 0.f && !Feedback.bCooldown);

	if (FApp::CanEverRender())
	{
		const auto Strip = SNew(SHorizontalBox);
		for (int32 Index = 0; Index < 5; ++Index)
		{
			const auto Cursor = SNew(SRLCombatCursor);
			Cursor->Feedback.Advance(.25f, Index == 1, Index == 4);
			if (Index == 2 || Index == 3) { Cursor->Feedback.Success(1, Index == 3); }
			Strip->AddSlot().AutoWidth()[Cursor];
		}
		FWidgetRenderer Renderer(true);
		auto* Target = Renderer.DrawWidget(Strip, FVector2D(320, 64));
		FImage Image;
		if (!TestTrue(TEXT("Read back cursor strip"), Target && FImageUtils::GetRenderTargetImage(Target, Image))) { return false; }
		if (TestTrue(TEXT("Cursor strip format"), Image.Format == ERawImageFormat::BGRA8 && Image.SizeX == 320 && Image.SizeY == 64))
		{
			for (int32 Index = 0; Index < 5; ++Index)
			{
				const auto& Center = Image.AsBGRA8()[32 * Image.SizeX + Index * 64 + 32];
				TestTrue(TEXT("White hotspot stays centered"), Center.R > 200 && Center.G > 200 && Center.B > 200);
				const auto Pixels = Image.AsBGRA8();
				int32 Differences = 0;
				for (int32 Y = 0; Y < 64; ++Y)
				{
					for (int32 X = 0; X < 64; ++X)
					{
						const int32 Base = Y * Image.SizeX + Index * 64;
						const FColor Pixel = Pixels[Base + X];
						if (Pixel != Pixels[Base + 63 - X] || Pixel != Pixels[(63 - Y) * Image.SizeX + Index * 64 + X])
						{
							++Differences;
						}
					}
				}
				TestEqual(FString::Printf(TEXT("State %d asymmetric pixels"), Index), Differences, 0);
				if (Index == 3) { continue; } // Glow extends past the brackets.
				int32 Left = 64, Right = -1;
				for (int32 X = 0; X < 64; ++X)
				{
					if (Image.AsBGRA8()[32 * Image.SizeX + Index * 64 + X].A > 0)
					{
						Left = FMath::Min(Left, X);
						Right = FMath::Max(Right, X);
					}
				}
				const int32 Expected = Index == 1 ? 18 : Index == 2 ? 30 : 24;
				TestEqual(TEXT("Exact width"), Right - Left + 1, Expected);
			}
		}
		const FString Path = FPaths::ProjectSavedDir() / TEXT("CombatCursor.png");
		TestTrue(TEXT("Write visual comparison"), FImageUtils::SaveImageByExtension(*Path, Image));
	}
	return true;
}
#endif
