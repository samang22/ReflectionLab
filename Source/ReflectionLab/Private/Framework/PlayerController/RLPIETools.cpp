#include "Framework/PlayerController/RLPlayerController.h"
#include "Framework/RLPlaytest.h"

#if WITH_EDITOR && !UE_BUILD_SHIPPING
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/UICommandList.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Kismet2/DebuggerCommands.h"
#include "Player/RLPlayerCharacter.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

// Intercept viewport keys before editor view modes (F1/F5) and PIE eject (F8).
class FRLPIETools final : public IInputProcessor, public TSharedFromThis<FRLPIETools>
{
public:
	explicit FRLPIETools(ARLPlayerController* InOwner) : Owner(InOwner) {}

	void Attach(UGameViewportClient& Client)
	{
		Viewport = &Client;
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (const FKey& Key : { EKeys::F1, EKeys::P, EKeys::F5, EKeys::F6, EKeys::F7, EKeys::F8 })
		{
			Rows->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SButton)
				.IsFocusable(false)
				.ContentPadding(FMargin(12, 6))
				.ButtonColorAndOpacity(FLinearColor(0.025f, 0.045f, 0.065f, 0.96f))
				.Visibility(this, &FRLPIETools::Visibility, Key)
				.IsEnabled(this, &FRLPIETools::Available, Key)
				.OnClicked(this, &FRLPIETools::Execute, Key)
				[
					SNew(STextBlock)
					.ColorAndOpacity(Key == EKeys::F1 ? FLinearColor(0.28f, 0.88f, 1.f) : FLinearColor::White)
					.Text(this, &FRLPIETools::Label, Key)
				]
			];
		}
		Panel = SNew(SBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
			.HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(16)
			[ SNew(SBox).WidthOverride(215.f)[ Rows ] ];
		Client.AddViewportWidgetContent(Panel.ToSharedRef(), 15);
	}

	void Detach()
	{
		if (Viewport.IsValid() && Panel) { Viewport->RemoveViewportWidgetContent(Panel.ToSharedRef()); }
		Panel.Reset();
	}

	void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
	const TCHAR* GetDebugName() const override { return TEXT("ReflectionLab PIE Tools"); }

	bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
	{
		const FKey Key = Event.GetKey();
		if (Key != EKeys::F2 && Key != EKeys::P && Key != EKeys::F1 && Key != EKeys::F5 && Key != EKeys::F6 &&
			Key != EKeys::F7 && Key != EKeys::F8) { return false; }
		if (Event.IsControlDown() || Event.IsAltDown() || Event.IsCommandDown() || !Viewport.IsValid()) { return false; }
		const auto View = Viewport->GetGameViewportWidget();
		if (!View || !View->HasKeyboardFocus() || !CanUse()) { return false; }
		if (Event.IsShiftDown())
		{
			if (Key != EKeys::F8 || !FPlayWorldCommands::GlobalPlayWorldActions) { return false; }
			if (!Event.IsRepeat()) { FPlayWorldCommands::GlobalPlayWorldActions->TryExecuteAction(FPlayWorldCommands::Get().PossessEjectPlayer.ToSharedRef()); }
			return true;
		}
		if (!Event.IsRepeat())
		{
			if (Key == EKeys::F2) { Owner->ToggleLab(); }
			else { Execute(Key); }
		}
		return true;
	}

private:
	ARLGameModeBase* Mode() const
	{
		UWorld* World = Owner.IsValid() ? Owner->GetWorld() : nullptr;
		return World && World->WorldType == EWorldType::PIE ? World->GetAuthGameMode<ARLGameModeBase>() : nullptr;
	}

	ARLPlayerCharacter* Player() const { return Owner.IsValid() ? Cast<ARLPlayerCharacter>(Owner->GetPawn()) : nullptr; }

	bool CanUse() const
	{
		return Mode() && Player() && !Player()->IsDead() && Owner->IsGameplayInputAllowed();
	}

	bool Available(FKey Key) const
	{
		if (!CanUse()) { return false; }
		if (Key == EKeys::F5 || Key == EKeys::F6) { return Mode()->CanDebugWave(); }
		return Key != EKeys::F7 || Mode()->CanDebugStagger();
	}

	EVisibility Visibility(FKey Key) const
	{
		const bool bShow = bOpen || Key == EKeys::F1 ||
			(Key == EKeys::P && Player() && Player()->IsInvincibilityEnabled());
		return bShow && CanUse() ? EVisibility::Visible : EVisibility::Collapsed;
	}

	FText Label(FKey Key) const
	{
		if (Key == EKeys::F1) { return FText::AsCultureInvariant(bOpen ? TEXT("[F1]  DEVELOPER TOOLS   -") : TEXT("[F1] Tools     [F2] Tuning")); }
		if (Key == EKeys::P) { return FText::AsCultureInvariant(Player() && Player()->IsInvincibilityEnabled() ? TEXT("[P]    INVINCIBLE    ON") : TEXT("[P]    INVINCIBLE    OFF")); }
		if (Key == EKeys::F5) { return FText::AsCultureInvariant(TEXT("[F5]  Restart wave")); }
		if (Key == EKeys::F6) { return FText::AsCultureInvariant(TEXT("[F6]  Clear wave")); }
		if (Key == EKeys::F7) { return FText::AsCultureInvariant(TEXT("[F7]  Stagger boss")); }
		return FText::AsCultureInvariant(TEXT("[F8]  Restore HP"));
	}

	FReply Execute(FKey Key)
	{
		if (!Available(Key)) { return FReply::Handled(); }
		if (Key == EKeys::F1) { bOpen = !bOpen; }
		else if (Key == EKeys::P) { Owner->TogglePlayerInvincibility(); }
		else if (Key == EKeys::F5 || Key == EKeys::F6) { Mode()->DebugWave(Key == EKeys::F6); }
		else if (Key == EKeys::F7) { Mode()->DebugStaggerBoss(); }
		else if (Key == EKeys::F8) { FRLPlaytest::Event(Player(), TEXT("debug_heal")); Player()->RestoreHealth(Player()->GetMaxHealth() - Player()->GetCurrentHealth()); }
		UE_LOG(LogTemp, Display, TEXT("PIE developer tools: %s"), *Label(Key).ToString());
		return FReply::Handled();
	}

	TWeakObjectPtr<ARLPlayerController> Owner;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TSharedPtr<SWidget> Panel;
	bool bOpen = false;
};

void ARLPlayerController::InstallPIETools()
{
	auto* Client = GetWorld()->GetGameViewport();
	if (!Client || !FSlateApplication::IsInitialized() || PIETools) { return; }
	PIETools = MakeShared<FRLPIETools>(this);
	PIETools->Attach(*Client);
	FSlateApplication::Get().RegisterInputPreProcessor(PIETools, 0);
}

void ARLPlayerController::RemovePIETools()
{
	if (!PIETools) { return; }
	if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().UnregisterInputPreProcessor(PIETools); }
	PIETools->Detach();
	PIETools.Reset();
}
#endif
