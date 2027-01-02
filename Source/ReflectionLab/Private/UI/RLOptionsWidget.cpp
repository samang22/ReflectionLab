#include "UI/RLOptionsWidget.h"
#include "UI/SRLCombatCursor.h"
#include "Framework/RLGameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Scalability.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#endif
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SCanvas.h"
#include "Brushes/SlateColorBrush.h"

#define LOCTEXT_NAMESPACE "RLOptions"
namespace RLOptionsUI
{
	const FLinearColor Cyan(.09f,.88f,.98f), Ink(.008f,.017f,.026f), Panel(.022f,.043f,.061f), Muted(.54f,.69f,.76f);
	FText Plain(const FString& S) { return FText::AsCultureInvariant(S); }
	FText Toggle(bool bValue) { return bValue ? LOCTEXT("On","On") : LOCTEXT("Off","Off"); }
	TSharedRef<STextBlock> Label(TAttribute<FText> Text, int32 Size = 17, FLinearColor Color = FLinearColor::White)
	{
		return SNew(STextBlock).Text(Text).ColorAndOpacity(Color).Font(FCoreStyle::GetDefaultFontStyle("Bold", Size));
	}
	TSharedRef<SButton> Button(TAttribute<FText> Name, TFunction<void()> Action, bool bAccent = false)
	{
		static const FButtonStyle Flat = FButtonStyle()
			.SetNormal(FSlateColorBrush(FLinearColor(.8f,.8f,.8f)))
			.SetHovered(FSlateColorBrush(FLinearColor::White))
			.SetPressed(FSlateColorBrush(FLinearColor(.55f,.55f,.55f)))
			.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0,1,0,0));
		return SNew(SButton).ButtonStyle(&Flat).ContentPadding(FMargin(15,7)).HAlign(HAlign_Center)
			.ButtonColorAndOpacity(bAccent ? Cyan : FLinearColor(.048f,.095f,.13f))
			.OnClicked_Lambda([Action] { Action(); return FReply::Handled(); })
			[Label(Name,16,bAccent ? Ink : FLinearColor::White)];
	}
}

class SRLOptions final : public SCompoundWidget
{
public:
	friend class URLOptionsWidget;
	SLATE_BEGIN_ARGS(SRLOptions) {}
		SLATE_ARGUMENT(URLGameInstance*, Game)
		SLATE_EVENT(FSimpleDelegate, Close)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Game = Args._Game;
		Close = Args._Close;
		Read();
		ChildSlot
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0,.004f,.009f,.85f))
			.Padding(24)
			.OnMouseButtonDown_Lambda([this](const FGeometry&,const FPointerEvent&){ return FReply::Handled().SetUserFocus(AsShared()); })
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(1130).HeightOverride(846)
					[
						SAssignNew(Frame,SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(RLOptionsUI::Ink).Padding(FMargin(40,30))
					]
				]
			]
		];
		Build();
	}

	bool SupportsKeyboardFocus() const override { return true; }

	void Revert()
	{
		if (!Deadline) { return; }
		Deadline = 0;
		if (auto* User = UGameUserSettings::GetGameUserSettings())
		{
			User->SetScreenResolution(OldResolution);
			User->SetFullscreenMode(OldMode);
			User->ApplyResolutionSettings(false);
			User->ConfirmVideoMode();
			User->SaveSettings();
		}
	}

private:
	TWeakObjectPtr<URLGameInstance> Game;
	FSimpleDelegate Close;
	FRLUserOptions Draft;
	FString Language;
	bool bSubs = true, bSync = false;
	int32 Size = 1, Tab = 0, Binding = INDEX_NONE, Quality = 0;
	float Fps = 0;
	Scalability::FQualityLevels Video;
	FIntPoint Resolution, OldResolution;
	EWindowMode::Type Mode = EWindowMode::Windowed, OldMode = EWindowMode::Windowed;
	TArray<FIntPoint> Resolutions;
	double Deadline = 0;
	TSharedPtr<SBorder> Frame;
	TSharedPtr<SVerticalBox> Rows;
	TSharedPtr<SRLCombatCursor> Preview;
	FVector2D Dot = FVector2D(160,108);
	FText Status;
	bool bTestAim = false;
	const FText Tabs[5] = {LOCTEXT("General","General"), LOCTEXT("Controls","Controls"), LOCTEXT("Video","Graphics"),
		LOCTEXT("Audio","Audio"), LOCTEXT("Access","Accessibility")};

	void Read()
	{
		Draft = Game->Options;
		Language = Game->GetGameLanguage();
		bSubs = Game->AreSubtitlesEnabled();
		Size = Game->GetSubtitleSize();
		auto* User = UGameUserSettings::GetGameUserSettings();
		Mode = User->GetFullscreenMode();
		Resolution = User->GetScreenResolution();
		bSync = User->IsVSyncEnabled();
		Fps = User->GetFrameRateLimit();
		Video = User->ScalabilityQuality;
		Quality = Video.GetSingleQualityLevel();
		Resolutions.Reset();
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
		Resolutions.RemoveAll([](FIntPoint V){ return V.X<1024 || V.Y<600; });
		Resolutions.AddUnique(Resolution);
	}

	void Apply()
	{
		if (!Game.IsValid()) { return; }
		auto* User = UGameUserSettings::GetGameUserSettings();
		OldResolution = User->GetScreenResolution();
		OldMode = User->GetFullscreenMode();
		const bool bVideo = !GIsEditor && (OldResolution != Resolution || OldMode != Mode);
		if (Fps != User->GetFrameRateLimit() || bSync != User->IsVSyncEnabled() ||
			Video != User->ScalabilityQuality)
		{
			User->SetFrameRateLimit(Fps);
			User->SetVSyncEnabled(bSync);
			if (Video != User->ScalabilityQuality)
			{
				User->ScalabilityQuality = Video;
				if (Video.ResolutionQuality > 0.f) { User->SetResolutionScaleValueEx(Video.ResolutionQuality); }
			}
			User->ApplyNonResolutionSettings();
			User->SaveSettings();
		}
		Game->Options = Draft;
		Draft.Save();
		Draft.PublishAudio(Game->GetWorld());
		if (Language != Game->GetGameLanguage()) { Game->SetGameLanguage(Language); }
		Game->SetSubtitleOptions(bSubs, Size);
		Status = LOCTEXT("Saved","Settings saved");
		if (bVideo)
		{
			User->SetFullscreenMode(Mode);
			User->SetScreenResolution(Resolution);
			User->ApplyResolutionSettings(false);
			Deadline = FPlatformTime::Seconds()+15.;
			RegisterActiveTimer(.1f,FWidgetActiveTimerDelegate::CreateSP(this,&SRLOptions::CheckTime));
		}
		Build();
	}

	EActiveTimerReturnType CheckTime(double, float)
	{
		if (!Deadline) { return EActiveTimerReturnType::Stop; }
		if (FPlatformTime::Seconds() < Deadline) { return EActiveTimerReturnType::Continue; }
		Back();
		return EActiveTimerReturnType::Stop;
	}

	void Back()
	{
		if (Deadline) { Revert(); Read(); Build(); return; }
		if (Binding != INDEX_NONE) { Binding = INDEX_NONE; Status = FText(); return; }
		Close.ExecuteIfBound();
	}

	void Bind(FKey Key)
	{
		if (!FRLUserOptions::CanBind(Key)) { Status = LOCTEXT("Reserved","Unavailable key. Press Esc to cancel."); return; }
		const int32 Other = Draft.Keys.IndexOfByKey(Key);
		if (Other != INDEX_NONE) { Draft.Keys.Swap(Other, Binding); }
		else { Draft.Keys[Binding] = Key; }
		Binding = INDEX_NONE;
		Status = FText();
	}

	FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent& E) override
	{
		if (E.GetKey() == EKeys::Escape) { if (!E.IsRepeat()) { Back(); } return FReply::Handled(); }
		if (Binding == INDEX_NONE) { return FReply::Unhandled(); }
		if (!E.IsRepeat()) { Bind(E.GetKey()); }
		return FReply::Handled();
	}

	FReply OnPreviewMouseButtonDown(const FGeometry&,const FPointerEvent& E) override
	{
		if (Binding == INDEX_NONE) { return FReply::Unhandled(); }
		Bind(E.GetEffectingButton());
		return FReply::Handled();
	}

	void SetPreset(int32 Level)
	{
		Video.SetFromSingleQualityLevel(Level);
		Quality = Video.GetSingleQualityLevel();
	}

	void ResetTab()
	{
		const FRLUserOptions Def;
		switch (Tab)
		{
			case 0:
				Language=Game->GetGameLanguage(); Draft.bAutoZoom=Def.bAutoZoom;
				Draft.CameraDistance=Def.CameraDistance; break;
			case 1: Draft.Sensitivity=Draft.AimSensitivity=Draft.CursorScale=1; Draft.Keys=Def.Keys; break;
			case 2:
				Fps=0; bSync=false; SetPreset(2);
				Draft.Bloom=Def.Bloom; Draft.MotionBlur=Def.MotionBlur; Draft.Shake=Def.Shake;
				if (!GIsEditor) { Mode=EWindowMode::WindowedFullscreen; Resolution=UGameUserSettings::GetGameUserSettings()->GetDesktopResolution(); }
				break;
			case 3: Draft.Master=Draft.Effects=Draft.Music=Draft.Voice=1; break;
			case 4: bSubs=true; Size=1; Draft.CaptionOpacity=Def.CaptionOpacity; Draft.Flash=1; break;
		}
		Status = LOCTEXT("Pending","Apply to save changes");
		Build();
	}

	void Row(const FText& Name, TSharedRef<SWidget> Control)
	{
		using namespace RLOptionsUI;
		Rows->AddSlot().AutoHeight().Padding(0,2)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel).Padding(FMargin(16,4))
			[
				SNew(SHorizontalBox)
				+SHorizontalBox::Slot().FillWidth(.48f).VAlign(VAlign_Center)[Label(Name,16)]
				+SHorizontalBox::Slot().FillWidth(.52f).VAlign(VAlign_Center)[Control]
			]
		];
	}

	template<typename T, typename F>
	void Cycle(FText Name, T& Value, TArray<T> List, F Display, bool bEnabled=true, TFunction<void()> Changed={})
	{
		using namespace RLOptionsUI;
		auto* Field = &Value;
		auto Change = [this,Field,List,Changed](int32 Direction)
		{
			if (List.IsEmpty()) { return; }
			const int32 Index = List.IndexOfByKey(*Field);
			*Field = List[Index == INDEX_NONE ? 0 : (Index+Direction+List.Num())%List.Num()];
			Status = FText();
			if (Changed) { Changed(); }
			if (Tab == 2) { Quality = Video.GetSingleQualityLevel(); Build(); }
		};
		Row(Name,SNew(SHorizontalBox).IsEnabled(bEnabled)
			+SHorizontalBox::Slot().AutoWidth()[Button(Plain(TEXT("<")),[Change]{ Change(-1); })]
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Center)
			[Label(TAttribute<FText>::CreateLambda([Field,Display]{ return Display(*Field); }),15,Cyan)]
			+SHorizontalBox::Slot().AutoWidth()[Button(Plain(TEXT(">")),[Change]{ Change(1); })]);
	}

	enum class EUnit { Percent, Multiplier, Resolution, Distance };
	void Slider(const FText& Name, float& Value, float Min=0, float Max=1, EUnit Unit=EUnit::Percent)
	{
		using namespace RLOptionsUI;
		auto* Field=&Value;
		const float Step = Unit==EUnit::Distance ? FRLUserOptions::CameraDistanceStep : (Unit==EUnit::Resolution ? 1.f : .01f);
		Row(Name,SNew(SBox).HeightOverride(36).IsEnabled_Lambda([this,Unit]{ return Unit!=EUnit::Distance || !Draft.bAutoZoom; })
		[
			SNew(SHorizontalBox)
			+SHorizontalBox::Slot().VAlign(VAlign_Center)
			[
				SNew(SSlider).MinValue(Min).MaxValue(Max).StepSize(Step).MouseUsesStep(true)
				.SliderHandleColor(Cyan).SliderBarColor(Muted)
				.Value_Lambda([Field,Unit]{ return Unit==EUnit::Resolution && *Field<=0 ? 100.f : *Field; })
				.OnValueChanged_Lambda([this,Field,Unit](float V)
				{
					*Field = V;
					if (Unit == EUnit::Resolution)
					{
						*Field = FMath::Clamp(FMath::RoundToFloat(V), FRLUserOptions::MinRenderPercent, 100.f);
						Quality = Video.GetSingleQualityLevel();
					}
					if (Preview) { Preview->SetPreviewScale(Draft.CursorScale); }
					Status=FText();
				})
			]
			+SHorizontalBox::Slot().AutoWidth().Padding(8,0).VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(Unit==EUnit::Distance ? 100.f : 66.f).HAlign(HAlign_Right)
				[Label(TAttribute<FText>::CreateLambda([Field,Unit] {
					if (Unit==EUnit::Multiplier) { return Plain(FString::Printf(TEXT("%.2f"),*Field)); }
					if (Unit==EUnit::Distance) { return Plain(FString::Printf(TEXT("%.0f cm"),*Field)); }
					if (Unit==EUnit::Resolution && *Field<=0.f) { return LOCTEXT("Auto","Auto"); }
					const float Percent = Unit==EUnit::Resolution ? *Field : *Field*100;
					return Plain(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Percent)));
				}),15,Cyan)]]
		]);
	}

	void Build()
	{
		using namespace RLOptionsUI;
		if (Rows.IsValid() && HasFocusedDescendants()) { FSlateApplication::Get().SetKeyboardFocus(AsShared()); }
		Preview.Reset();
		auto Stack = SNew(SVerticalBox);
		Frame->SetContent(Stack);
		if (Deadline)
		{
			Stack->AddSlot().VAlign(VAlign_Center).HAlign(HAlign_Center)
			[Label(TAttribute<FText>::CreateLambda([this] {
				return FText::Format(LOCTEXT("Keep","Keep display changes?  {0} s"),FText::AsNumber(FMath::Max(0,FMath::CeilToInt(Deadline-FPlatformTime::Seconds()))));
			}),24)];
			Stack->AddSlot().AutoHeight()[Button(LOCTEXT("Confirm","Keep changes"),[this]{
				auto* User = UGameUserSettings::GetGameUserSettings();
				User->ConfirmVideoMode(); User->SaveSettings(); Deadline=0; Read(); Build();
			},true)];
			Stack->AddSlot().AutoHeight()[Button(LOCTEXT("Revert","Revert"),[this]{ Back(); })];
			return;
		}
		Stack->AddSlot().AutoHeight()[Label(Plain(TEXT("REFLECTION LAB     /     OPERATOR CONSOLE")),13,Cyan)];
		Stack->AddSlot().AutoHeight().Padding(0,5,0,18)[Label(LOCTEXT("Title","Settings"),32)];
		auto Nav = SNew(SHorizontalBox);
		Stack->AddSlot().AutoHeight()[Nav];
		for (int32 I=0; I<5; ++I)
		{
			Nav->AddSlot().FillWidth(1).Padding(0,0,4,0)[Button(Tabs[I],[this,I]{ Tab=I; Status=FText(); Build(); }, Tab==I)];
		}
		auto Body = SNew(SHorizontalBox);
		Stack->AddSlot().FillHeight(1).Padding(0,24,0,12)[Body];
		Body->AddSlot().FillWidth(1)[SNew(SScrollBox)+SScrollBox::Slot()[SAssignNew(Rows,SVerticalBox)]];
		auto Side = SNew(SVerticalBox);
		if (Tab==2) { Body->AddSlot().FillWidth(1).Padding(24,0,0,0)[Side]; }
		else { Body->AddSlot().AutoWidth().Padding(24,0,0,0)[SNew(SBox).WidthOverride(320)[Side]]; }
		FText Help;
		if (Tab==0)
		{
			Cycle<FString>(LOCTEXT("Lang","Language"),Language,{TEXT("ko"),TEXT("en")},[](FString Lang){
				return Plain(Lang==TEXT("ko") ? TEXT("한국어") : TEXT("English")); });
			Cycle<bool>(LOCTEXT("AutoZoom","Automatic camera zoom"),Draft.bAutoZoom,{false,true},Toggle);
			Slider(LOCTEXT("CameraDistance","Camera distance"),Draft.CameraDistance,
				FRLUserOptions::MinCameraDistance,FRLUserOptions::MaxCameraDistance,EUnit::Distance);
			Help = LOCTEXT("AutoZoomHelp","Turn off automatic zoom to adjust the camera distance here or with the mouse wheel in combat. Click the wheel to reset.");
		}
		if (Tab==1)
		{
			Slider(LOCTEXT("Sensitivity","Mouse sensitivity"),Draft.Sensitivity,.1f,3.f,EUnit::Multiplier);
			Slider(LOCTEXT("Aim","Precision multiplier"),Draft.AimSensitivity,.1f,1.5f,EUnit::Multiplier);
			Slider(LOCTEXT("Cursor","Cursor size"),Draft.CursorScale,.5f,2.f);
			const FText Actions[] = {LOCTEXT("Forward","Forward"),LOCTEXT("Backwards","Backward"),LOCTEXT("Left","Left"),
				LOCTEXT("Right","Right"),LOCTEXT("Parry","Parry / hold to aim"),LOCTEXT("Roll","Dodge roll")};
			for (int32 I=0; I<6; ++I)
			{
				Row(Actions[I],Button(TAttribute<FText>::CreateLambda([this,I] {
					return Binding==I ? LOCTEXT("Press","Press a key") : Draft.Keys[I].GetDisplayName();
				}),[this,I]{ Binding=I; Status=LOCTEXT("CancelBind","Esc cancels binding"); }));
			}
			Side->AddSlot().AutoHeight().Padding(0,0,0,8)[Label(LOCTEXT("Preview","Sensitivity test"),17,Cyan)];
			Side->AddSlot().AutoHeight()
			[
				SNew(SBox).HeightOverride(216)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel)
					.Padding(0).Cursor(EMouseCursor::None)
					.OnMouseMove_Lambda([this](const FGeometry& Geo, const FPointerEvent& Event)
					{
						const auto Delta = Geo.AbsoluteToLocal(Event.GetScreenSpacePosition())-Geo.AbsoluteToLocal(Event.GetLastScreenSpacePosition());
						Dot += Delta * (Draft.Sensitivity * (bTestAim ? Draft.AimSensitivity : 1.f));
						Dot.X = FMath::Clamp(Dot.X,24.,296.); Dot.Y = FMath::Clamp(Dot.Y,24.,192.);
						return FReply::Handled();
					})
					[
						SNew(SCanvas).Visibility(EVisibility::HitTestInvisible)
						+SCanvas::Slot().Size(FVector2D(64,64)).Position_Lambda([this]{return Dot-FVector2D(32,32);})
						[SAssignNew(Preview,SRLCombatCursor)]
					]
				]
			];
			Preview->SetPreviewScale(Draft.CursorScale);
			Side->AddSlot().AutoHeight().Padding(0,6,0,16)[Button(TAttribute<FText>::CreateLambda([this]{
				return bTestAim ? LOCTEXT("Precise","Test mode  /  Precision") : LOCTEXT("Normal","Test mode  /  Normal");
			}),[this]{ bTestAim=!bTestAim; Dot=FVector2D(160,108); })];
			Help=LOCTEXT("InputHelp","Move the mouse in the test area. Precision multiplies normal sensitivity. Select an action and press a key or mouse button. Occupied keys swap actions.");
		}
		if (Tab==2)
		{
			Rows->AddSlot().AutoHeight().Padding(0,0,0,10)[Label(LOCTEXT("DisplayGroup","Display and quality"),15,Cyan)];
			Cycle<EWindowMode::Type>(LOCTEXT("Mode","Display mode"),Mode,{EWindowMode::Fullscreen,EWindowMode::WindowedFullscreen,EWindowMode::Windowed},[](auto V){
				return V==EWindowMode::Fullscreen ? LOCTEXT("Full","Fullscreen") : V==EWindowMode::Windowed ? LOCTEXT("Window","Windowed") : LOCTEXT("Borderless","Borderless");
			},!GIsEditor);
			Cycle<FIntPoint>(LOCTEXT("Res","Resolution"),Resolution,Resolutions,[](FIntPoint V){
				return Plain(FString::Printf(TEXT("%d x %d"),V.X,V.Y));
			},!GIsEditor && Mode!=EWindowMode::WindowedFullscreen);
			Cycle<float>(LOCTEXT("Cap","Frame rate limit"),Fps,{0,30,60,90,120,144,165,240},[](float V){
				return V<=0 ? LOCTEXT("Unlimited","Unlimited") : FText::AsNumber(V); });
			Cycle<bool>(LOCTEXT("Sync","VSync"),bSync,{false,true},Toggle,!GIsEditor);
			const auto Tier = [](int32 V)
			{
				const FText Values[]={LOCTEXT("Low","Low"),LOCTEXT("Medium","Medium"),LOCTEXT("High","High"),LOCTEXT("Epic","Epic"),LOCTEXT("Cinematic","Cinematic")};
				return V>=0 && V<5 ? Values[V] : LOCTEXT("Custom","Custom");
			};
			Cycle<int32>(LOCTEXT("Quality","Quality"),Quality,{0,1,2,3,4},Tier,true,[this]{ SetPreset(Quality); });
			const FText DisplayHelp = GIsEditor
				? LOCTEXT("EditorVideo","PIE controls display mode, resolution and VSync. Test them in standalone play.")
				: LOCTEXT("VideoHelp","Borderless uses desktop resolution. Confirm display changes within 15 seconds or the previous display mode will be restored.");
			Rows->AddSlot().AutoHeight().Padding(0,12,0,0)[SNew(STextBlock).Text(DisplayHelp).WrapTextAt(474).ColorAndOpacity(Muted).Font(FCoreStyle::GetDefaultFontStyle("Regular",14))];
			Rows->AddSlot().AutoHeight().Padding(0,10,0,0)[SNew(STextBlock)
				.Text(LOCTEXT("PresetHelp","A preset changes render scale and quality levels. Bloom, camera shake and motion blur keep their own settings."))
				.WrapTextAt(474).ColorAndOpacity(Muted).Font(FCoreStyle::GetDefaultFontStyle("Regular",14))];

			Side->AddSlot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot()[SAssignNew(Rows,SVerticalBox)]];
			Rows->AddSlot().AutoHeight().Padding(0,0,0,10)[Label(LOCTEXT("RenderGroup","Rendering and motion"),15,Cyan)];
			Slider(LOCTEXT("RenderScale","Render scale"),Video.ResolutionQuality,FRLUserOptions::MinRenderPercent,100.f,EUnit::Resolution);
			Cycle<int32>(LOCTEXT("Shadows","Shadow quality"),Video.ShadowQuality,{0,1,2,3,4},Tier);
			Cycle<int32>(LOCTEXT("Reflections","Reflection quality"),Video.ReflectionQuality,{0,1,2,3,4},Tier);
			Cycle<int32>(LOCTEXT("EffectsQuality","Effects quality"),Video.EffectsQuality,{0,1,2,3,4},Tier);
			Slider(LOCTEXT("Bloom","Bloom intensity"),Draft.Bloom);
			Slider(LOCTEXT("Shake","Camera shake"),Draft.Shake);
			Slider(LOCTEXT("MotionBlur","Motion blur"),Draft.MotionBlur);
			Help=LOCTEXT("ReadabilityHelp","Render scale stays at 70% or higher to keep bullets, parry arcs and attack warnings visible.");
		}
		if (Tab==3)
		{
			Slider(LOCTEXT("Master","Master"),Draft.Master);
			Slider(LOCTEXT("Effects","Sound effects"),Draft.Effects);
			Slider(LOCTEXT("Music","Music"),Draft.Music);
			Slider(LOCTEXT("Voice","VERA voice"),Draft.Voice);
			Help=LOCTEXT("AudioHelp","Master affects all game audio. VERA voice and subtitles can be adjusted independently.");
		}
		if (Tab==4)
		{
			Cycle<bool>(LOCTEXT("Subs","Subtitles"),bSubs,{false,true},Toggle);
			Cycle<int32>(LOCTEXT("Size","Subtitle size"),Size,{0,1,2},[](int32 V){
				return V==0 ? LOCTEXT("Small","Small") : V==2 ? LOCTEXT("Large","Large") : LOCTEXT("Standard","Standard");
			});
			Slider(LOCTEXT("Opacity","Subtitle background"),Draft.CaptionOpacity);
			Slider(LOCTEXT("Flash","Combat flashes"),Draft.Flash);
			Help=LOCTEXT("FlashHelp","Adjust the cursor flash, bat impact flare and overload transfer pulse. Attack warnings remain visible.");
		}
		Side->AddSlot().AutoHeight()[SNew(STextBlock).Text(Help).WrapTextAt(Tab==2 ? 474.f : 310.f).ColorAndOpacity(Muted).Font(FCoreStyle::GetDefaultFontStyle("Regular",15))];
		Stack->AddSlot().AutoHeight().Padding(0,8)
		[Label(TAttribute<FText>::CreateLambda([this]{return Status;}),14,Cyan)];
		Stack->AddSlot().AutoHeight()[
			SNew(SHorizontalBox)
			+SHorizontalBox::Slot().AutoWidth()[Button(LOCTEXT("Back","Esc   Back"),[this]{Back();})]
			+SHorizontalBox::Slot().FillWidth(1)[SNullWidget::NullWidget]
			+SHorizontalBox::Slot().AutoWidth().Padding(0,0,12,0)[Button(LOCTEXT("Reset","Reset tab"),[this]{ResetTab();})]
			+SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(170)[Button(LOCTEXT("Apply","Apply"),[this]{Apply();},true)]]];
	}
};

#if WITH_DEV_AUTOMATION_TESTS
void URLOptionsWidget::TestGraphics(FAutomationTestBase& Test)
{
	// Only write a throwaway settings file when explicitly requested by the standalone harness.
	if (!FParse::Param(FCommandLine::Get(), TEXT("RLCheckGraphics"))) { return; }
	// In UE 5.9 GGameUserSettingsIni is the logical config name, not a path.
	const FString Destination = FConfigCacheIni::GetDestIniFilename(TEXT("GameUserSettings"), nullptr, *FPaths::GeneratedConfigDir());
	if (GIsEditor || !FPaths::IsUnderDirectory(Destination, FPaths::ProjectSavedDir() / TEXT("Lab")))
	{
		Test.AddError(TEXT("Use -game and -GameUserSettingsINI=<project>/Saved/Lab/<isolated>.ini"));
		return;
	}
	auto* User = UGameUserSettings::GetGameUserSettings();
	const auto Before = User->ScalabilityQuality;
	Screen->ResetTab();
	// Leave window mode and dimensions intact on any monitor.
	Screen->Mode = User->GetFullscreenMode();
	Screen->Resolution = User->GetScreenResolution();
	Test.TestEqual(TEXT("Reset uses High"), Screen->Quality, 2);
	Screen->SetPreset(0);
	Test.TestTrue(TEXT("Low keeps bullet resolution"), Screen->Video.ResolutionQuality >= FRLUserOptions::MinRenderPercent);
	Screen->Video.ShadowQuality = 1;
	Screen->Video.ReflectionQuality = 2;
	Screen->Video.EffectsQuality = 0;
	Screen->Video.ResolutionQuality = 76.f;
	Screen->Draft.Bloom = 0.f;
	Screen->Draft.Shake = .25f;
	Screen->Draft.MotionBlur = 0.f;
	Screen->Quality = Screen->Video.GetSingleQualityLevel();
	Test.TestEqual(TEXT("Individual settings show custom"), Screen->Quality, -1);
	Test.TestTrue(TEXT("Draft did not touch engine"), User->ScalabilityQuality == Before);
	Screen->Apply();
	Screen->Read();
	Test.TestEqual(TEXT("Render scale"), Screen->Video.ResolutionQuality, 76.f);
	Test.TestEqual(TEXT("Shadow setting"), User->GetShadowQuality(), 1);
	Test.TestEqual(TEXT("Reflection setting"), User->GetReflectionQuality(), 2);
	Test.TestEqual(TEXT("Effects setting"), User->GetVisualEffectQuality(), 0);
	Test.TestEqual(TEXT("Camera shake"), Screen->Draft.Shake, .25f);
	Test.TestEqual(TEXT("Motion blur off"), Screen->Draft.MotionBlur, 0.f);
	Test.TestEqual(TEXT("Bloom off"), Screen->Draft.Bloom, 0.f);
	Test.TestTrue(TEXT("Quality levels published"), Scalability::GetQualityLevels() == Screen->Video);
}

void URLOptionsWidget::TestPage(int32 Index, const FString& ApplyLanguage)
{
	if (Index < 0) { Screen->Back(); return; }
	Screen->Tab = Index;
	if (!ApplyLanguage.IsEmpty())
	{
		Screen->Language = ApplyLanguage;
		Screen->Apply();
	}
	else { Screen->Build(); }
}
#endif

void URLOptionsWidget::Open(APlayerController* Owner, UUserWidget* Parent)
{
	if (!Owner || !Owner->GetGameInstance<URLGameInstance>()) { return; }
	auto* Options = CreateWidget<URLOptionsWidget>(Owner);
	if (!Options) { return; }
	Options->ReturnTo = Parent;
	Options->AddToViewport(300);
	Parent->SetVisibility(ESlateVisibility::Collapsed);
	FSlateApplication::Get().SetKeyboardFocus(Options->Screen);
}

TSharedRef<SWidget> URLOptionsWidget::RebuildWidget()
{
	return SAssignNew(Screen,SRLOptions).Game(GetGameInstance<URLGameInstance>()).Close(FSimpleDelegate::CreateUObject(this,&ThisClass::CloseOptions));
}

void URLOptionsWidget::CloseOptions()
{
	if (ReturnTo.IsValid())
	{
		ReturnTo->SetVisibility(ESlateVisibility::Visible);
		ReturnTo->SetKeyboardFocus();
	}
	RemoveFromParent();
}

void URLOptionsWidget::NativeDestruct()
{
	if (Screen) { Screen->Revert(); }
	Super::NativeDestruct();
}

void URLOptionsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	if (Screen) { Screen->Revert(); }
	Screen.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}
#undef LOCTEXT_NAMESPACE
