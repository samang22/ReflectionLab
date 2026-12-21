#include "Framework/PlayerController/RLPlayerController.h"
#include "Framework/RLPlaytest.h"

#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
#include "Framework/PlayerController/RLLabTuning.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Player/RLPlayerCharacter.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

class SRLLabPanel final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRLLabPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, ARLPlayerController* Controller, TSharedRef<FRLLabTuning> Model)
	{
		Owner = Controller;
		Lab = Model;
		auto Rows = SNew(SVerticalBox);
		Rows->AddSlot().AutoHeight()[SNew(STextBlock).Text(this, &SRLLabPanel::Status).ColorAndOpacity(FLinearColor(.3f,.9f,1.f))];
		auto Scroll = SNew(SScrollBox);
		for (int32 Index = 0; Index < FRLLabTuning::Count; ++Index)
		{
			const auto Key = static_cast<FRLLabTuning::EKey>(Index);
			Scroll->AddSlot().Padding(0,1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::AsCultureInvariant(FRLLabTuning::Specs[Index].Label))]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT(" - "), [this,Key]{ Change(Key,-10); })]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SBox).WidthOverride(54)[SNew(STextBlock).Justification(ETextJustify::Center)
					.Text_Lambda([Model,Key]{ return FText::AsCultureInvariant(FString::Printf(TEXT("%d%%"),Model->Get(Key))); })]]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT(" + "), [this,Key]{ Change(Key,10); })]
			];
		}
		Rows->AddSlot().FillHeight(1.f)[Scroll];
		for (bool bB : {false, true})
		{
			Rows->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()[Button(bB ? TEXT("Save B") : TEXT("Save A"), [this,bB]{ Note = Lab->Save(bB) ? TEXT("Saved") : TEXT("Save failed"); })]
				+ SHorizontalBox::Slot()[Button(bB ? TEXT("Load B") : TEXT("Load A"), [this,bB]{
					if (!CanEdit()) { return; }
					if (!Lab->Load(bB)) { Note = TEXT("Missing or invalid preset"); return; }
					Lab->Apply(*Player()); Note = TEXT("Loaded");
				})]
			];
		}
		Rows->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()[Button(TEXT("Defaults"), [this]{
				if (CanEdit()) { Lab->Reset(); Lab->Apply(*Player()); Lab->ClearShot(); Note = TEXT("Reset"); }
			})]
			+ SHorizontalBox::Slot()[Button(TEXT("Heal"), [this]{ FRLPlaytest::Event(Player(), TEXT("debug_heal")); Player()->RestoreHealth(Player()->GetMaxHealth()-Player()->GetCurrentHealth()); })]
			+ SHorizontalBox::Slot()[Button(TEXT("Arc"), [this]{ bDraw = !bDraw; })]
		];
		Rows->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()[Button(TEXT("Fire at me"), [this]{ Note = Lab->Fire(*Player()) ? TEXT("Live projectile") : TEXT("Blocked / no projectile class"); })]
			+ SHorizontalBox::Slot()[Button(TEXT("Clear shot"), [this]{ Lab->ClearShot(); Note.Reset(); })]
		];
		Rows->AddSlot().AutoHeight()[SNew(STextBlock).Text_Lambda([this]{ return FText::AsCultureInvariant(Note); })];
		ChildSlot
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.015f,.03f,.04f,.97f)).Padding(10)[Rows]
		];
	}

	virtual void Tick(const FGeometry& Geometry, const double Time, const float Delta) override
	{
		SCompoundWidget::Tick(Geometry, Time, Delta);
		if (bDraw && Player()) { Lab->Draw(*Player()); }
	}

private:
	ARLPlayerCharacter* Player() const { return Owner.IsValid() ? Cast<ARLPlayerCharacter>(Owner->GetPawn()) : nullptr; }

	TSharedRef<SWidget> Button(const TCHAR* Label, TFunction<void()> Action)
	{
		return SNew(SButton).IsFocusable(false).HAlign(HAlign_Center).Text(FText::AsCultureInvariant(Label))
			.OnClicked_Lambda([this,Action]{
				if (Player() && !Player()->IsDead() && Owner->IsGameplayInputAllowed() && FRLLabTuning::Allowed(*Owner.Get())) { Action(); }
				return FReply::Handled();
			});
	}

	bool CanEdit()
	{
		if (Player()->IsInHitRecovery()) { Note = TEXT("Wait for hit recovery"); return false; }
		return true;
	}

	void Change(FRLLabTuning::EKey Key, int32 Step)
	{
		if (!CanEdit()) { return; }
		Lab->Set(Key, Lab->Get(Key) + Step);
		Lab->Apply(*Player());
		const auto& Spec = FRLLabTuning::Specs[Key];
		Note = FString::Printf(TEXT("%s  %d-%d%%"), Spec.Label, Spec.Min, Spec.Max);
	}

	FText Status() const
	{
		const auto* P = Player();
		const auto* Mode = P ? P->GetWorld()->GetAuthGameMode<ARLGameModeBase>() : nullptr;
		if (!Mode) { return FText::GetEmpty(); }
		return FText::AsCultureInvariant(FString::Printf(
			TEXT("F2  LAB     R%d / W%d    Enemies %d\nHP %.1f/%.1f   Combo %d   %s"),
			Mode->GetCurrentRoundNumber(), Mode->GetCurrentWaveIndex()+1, Mode->GetRemainingEnemyCount(),
			P->GetCurrentHealth(), P->GetMaxHealth(), P->GetParryChainCount(),
			P->IsRolling() ? TEXT("ROLL") : P->IsParryActive() ? TEXT("PARRY") : P->IsParryOnCooldown() ? TEXT("CD") : TEXT("READY")));
	}

	TWeakObjectPtr<ARLPlayerController> Owner;
	TSharedPtr<FRLLabTuning> Lab;
	FString Note = TEXT("100% = gameplay defaults");
	bool bDraw = false;
};

void ARLPlayerController::ToggleLab()
{
	if (LabPanel) { CloseLab(); return; }
	if (!FRLLabTuning::Allowed(*this) || !IsGameplayInputAllowed() || !Cast<ARLPlayerCharacter>(GetPawn())) { return; }
	auto* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport) { return; }
	if (!LabTuning) { LabTuning = MakeShared<FRLLabTuning>(); }
	LabPanel = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(10)
		.Visibility_Lambda([Weak = TWeakObjectPtr<ARLPlayerController>(this)]{
			return Weak.IsValid() && Weak->IsGameplayInputAllowed() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
		})
		[SNew(SBox).WidthOverride(310.f).HeightOverride(520.f)[SNew(SRLLabPanel, this, LabTuning.ToSharedRef())]];
	Viewport->AddViewportWidgetContent(LabPanel.ToSharedRef(), 16);
}

void ARLPlayerController::CloseLab()
{
	if (LabPanel && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(LabPanel.ToSharedRef());
	}
	LabPanel.Reset();
}
#endif
