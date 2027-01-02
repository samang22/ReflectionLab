#if WITH_DEV_AUTOMATION_TESTS
#include "Framework/RLGameInstance.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "UI/RLOptionsWidget.h"
#include "UI/RLMainMenuWidget.h"
#include "UI/RLPauseMenuWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Engine/Engine.h"
#include "Engine/Scene.h"
#include "Scalability.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "Misc/ConfigCacheIni.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLOptionBindings, "ReflectionLab.UI.InputBindings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLOptionBindings::RunTest(const FString&)
{
	FRLUserOptions Draft;
	for (const auto& Key : Draft.Keys) { TestEqual(TEXT("Default mapping"), Draft.Translate(Key), Key); }
	Draft.Keys[0] = EKeys::Up;
	TestEqual(TEXT("New mapping"),Draft.Translate(EKeys::Up),EKeys::W);
	TestFalse(TEXT("Old key released"),Draft.Translate(EKeys::W).IsValid());
	TestFalse(TEXT("Esc stays available"),Draft.CanBind(EKeys::Escape));
	Draft.Keys.Swap(4,5);
	TestEqual(TEXT("Swap roll and parry"),Draft.Translate(EKeys::LeftMouseButton),EKeys::SpaceBar);
	const FString Temp = FConfigCacheIni::NormalizeConfigIniPath(FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("OptionTest"), TEXT(".ini")));
	FConfigFile Blank;
	Blank.bCanSaveAllSections = true;
	GConfig->LoadFile(Temp, &Blank);
	Draft.Load(Temp);
	TestTrue(TEXT("Settings without AutoZoom keep automatic zoom"), Draft.bAutoZoom);
	TestEqual(TEXT("Existing settings start at the default manual distance"), Draft.CameraDistance, 1950.f);
	Draft.Sensitivity = 2.25f;
	Draft.AimSensitivity = .42f;
	Draft.CursorScale = .8f;
	Draft.Bloom = .35f;
	Draft.MotionBlur = 0.f;
	Draft.Shake = .65f;
	Draft.Voice = 0.f;
	GConfig->SetBool(TEXT("ReflectionLab.Options"), TEXT("Damage"), true, Temp);
	Draft.bAutoZoom = false;
	Draft.AdjustCameraDistance(EKeys::MouseScrollDown);
	Draft.Save(Temp);
	GConfig->UnloadFile(Temp);
	GConfig->LoadFile(Temp);
	FRLUserOptions Loaded;
	Loaded.Load(Temp);
	TestTrue(TEXT("Saved bindings"),Loaded.Keys == Draft.Keys);
	TestEqual(TEXT("Mouse gain"),Loaded.Sensitivity,Draft.Sensitivity);
	TestEqual(TEXT("Precision gain"),Loaded.AimSensitivity,Draft.AimSensitivity);
	TestEqual(TEXT("Cursor size"),Loaded.CursorScale,Draft.CursorScale);
	TestEqual(TEXT("Bloom"), Loaded.Bloom, .35f);
	TestEqual(TEXT("Motion blur"), Loaded.MotionBlur, 0.f);
	TestEqual(TEXT("Shake"), Loaded.Shake, .65f);
	TestEqual(TEXT("Mute voice"),Loaded.Voice,0.f);
	bool bLegacyDamage = false;
	TestFalse(TEXT("Obsolete damage toggle removed"), GConfig->GetBool(TEXT("ReflectionLab.Options"), TEXT("Damage"), bLegacyDamage, Temp));
	TestFalse(TEXT("Fixed camera distance survives reload"), Loaded.bAutoZoom);
	TestEqual(TEXT("Manual distance survives reload"), Loaded.CameraDistance, 2100.f);
	Loaded.bAutoZoom = true;
	Loaded.Save(Temp);
	Draft.Load(Temp);
	TestTrue(TEXT("Automatic zoom can be re-enabled"), Draft.bAutoZoom);
	TestEqual(TEXT("Automatic zoom preserves manual preference"), Draft.CameraDistance, 2100.f);
	GConfig->SetFloat(TEXT("ReflectionLab.Options"), TEXT("CameraDistance"), 9999.f, Temp);
	Loaded.Load(Temp);
	TestEqual(TEXT("Out-of-range saved distance is clamped"), Loaded.CameraDistance, 3000.f);
	GConfig->UnloadFile(Temp);
	IFileManager::Get().Delete(*Temp);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLManualCameraTest, "ReflectionLab.UI.ManualCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLManualCameraTest::RunTest(const FString&)
{
	FRLUserOptions Options;
	TestFalse(TEXT("Automatic zoom ignores the wheel"), Options.AdjustCameraDistance(EKeys::MouseScrollUp));
	Options.bAutoZoom = false;
	Options.AdjustCameraDistance(EKeys::MouseScrollUp);
	TestEqual(TEXT("Wheel up zooms in one step"), Options.CameraDistance, 1800.f);
	for (int32 I=0; I<12; ++I) { Options.AdjustCameraDistance(EKeys::MouseScrollUp); }
	TestEqual(TEXT("Near limit"), Options.CameraDistance, 1500.f);
	for (int32 I=0; I<12; ++I) { Options.AdjustCameraDistance(EKeys::MouseScrollDown); }
	TestEqual(TEXT("Far limit"), Options.CameraDistance, 3000.f);
	TestFalse(TEXT("No save at the limit"), Options.AdjustCameraDistance(EKeys::MouseScrollDown));
	Options.Keys[4] = EKeys::MiddleMouseButton;
	TestFalse(TEXT("Rebound parry takes priority"), Options.AdjustCameraDistance(EKeys::MiddleMouseButton));
	Options.Keys = FRLUserOptions::DefaultKeys();
	Options.AdjustCameraDistance(EKeys::MiddleMouseButton);
	TestEqual(TEXT("Middle click resets"), Options.CameraDistance, 1950.f);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLGraphicsOptionsTest, "ReflectionLab.UI.Graphics",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLGraphicsOptionsTest::RunTest(const FString&)
{
	FRLUserOptions Options;
	FPostProcessSettings Post;
	Post.BloomIntensity = 2.f;
	Post.MotionBlurAmount = .5f;
	Options.ScalePostProcess(Post);
	TestEqual(TEXT("Default keeps map bloom"), Post.BloomIntensity, 2.f);
	TestEqual(TEXT("Default keeps map blur"), Post.MotionBlurAmount, .5f);
	Options.Bloom = .25f;
	Options.MotionBlur = 0.f;
	Options.ScalePostProcess(Post);
	TestEqual(TEXT("Bloom follows slider"), Post.BloomIntensity, .5f);
	TestEqual(TEXT("Independent motion blur"), Post.MotionBlurAmount, 0.f);
	for (int32 Level = 0; Level <= 4; ++Level)
	{
		Scalability::FQualityLevels Profile;
		Profile.SetFromSingleQualityLevel(Level);
		TestEqual(TEXT("Preset round trip"), Profile.GetSingleQualityLevel(), Level);
		TestTrue(TEXT("Combat render floor"), Profile.ResolutionQuality >= FRLUserOptions::MinRenderPercent);
	}
	return !HasAnyErrors();
}

namespace
{
class FRLCheckMenus : public IAutomationLatentCommand
{
public:
	explicit FRLCheckMenus(FAutomationTestBase* InTest) : Test(InTest) {}
	bool Update() override
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - Start > 30.) { Test->AddError(TEXT("Menu timeout")); return true; }
		if (Now < Next || FScreenshotRequest::IsScreenshotRequested()) { return false; }
		auto* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		if (!World || !World->GetFirstPlayerController()) { return false; }
		auto* PC = Cast<ARLPlayerController>(World->GetFirstPlayerController());
		TArray<UUserWidget*> Widgets;
		if (Step==0 && PC && !PC->IsPauseMenuVisible()) { PC->TogglePauseMenu(); return false; }
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World,Widgets,PC ? URLPauseMenuWidget::StaticClass() : URLMainMenuWidget::StaticClass(),true);
		if (Widgets.IsEmpty()) { return false; }
		auto* Parent = Widgets[0];
		const FString Prefix = PC ? TEXT("Pause") : TEXT("Title");
		if (Step==0) { Capture(Prefix); }
		else if (Step==1)
		{
			auto* Button = Cast<UButton>(Parent->GetWidgetFromName(TEXT("OptionsButton")));
			if (!Test->TestNotNull(TEXT("Settings button"),Button)) { return true; }
			Button->OnClicked.Broadcast();
		}
		else if (Step<=11)
		{
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World,Widgets,URLOptionsWidget::StaticClass(),true);
			if (!Test->TestTrue(TEXT("One options panel"),Widgets.Num()==1)) { return true; }
			auto* Menu = CastChecked<URLOptionsWidget>(Widgets[0]);
			if (Step==11) { Menu->TestPage(-1); }
			else
			{
				if (Step%2==0) { Capture(Prefix+FString::FromInt((Step-2)/2)); }
				else
				{
					Menu->TestPage((Step-1)/2);
					if (Step==5) { Menu->TestGraphics(*Test); }
				}
			}
		}
		else
		{
			Test->TestTrue(TEXT("Parent restored"),Parent->IsVisible());
			if (PC) { Test->TestTrue(TEXT("Still paused"),PC->IsPauseMenuVisible()); PC->ResumeFromPauseMenu(); }
			return true;
		}
		Next = Now + .38;
		++Step;
		return false;
	}
private:
	void Capture(const FString& Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Screenshots")/(Name+TEXT("Options.png"))),true,false);
	}
	FAutomationTestBase* Test;
	double Start = FPlatformTime::Seconds(), Next = 0;
	int32 Step = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLOptionsCapture, "RLClient.Options",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FRLOptionsCapture::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FRLCheckMenus(this));
	return true;
}
#endif
