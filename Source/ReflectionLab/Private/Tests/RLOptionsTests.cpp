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
	Draft.Sensitivity = 2.25f;
	Draft.AimSensitivity = .42f;
	Draft.CursorScale = .8f;
	Draft.Bloom = .35f;
	Draft.MotionBlur = 0.f;
	Draft.Shake = .65f;
	Draft.Voice = 0.f;
	Draft.bDamage = true;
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
	TestTrue(TEXT("Damage numbers"),Loaded.bDamage);
	GConfig->UnloadFile(Temp);
	IFileManager::Get().Delete(*Temp);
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
