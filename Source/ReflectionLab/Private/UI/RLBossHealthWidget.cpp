#include "UI/RLBossHealthWidget.h"
#include "UI/RLHudStyle.h"
#include "Components/ProgressBar.h"
#include "Rendering/DrawElements.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Enemies/RLRobotBossCharacter.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Enemies/RLOverloadRallyBoss.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/Components/RLBossOverloadComponent.h"
#include "Player/Components/RLHealthComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLLinearChamberComponent.h"

#define LOCTEXT_NAMESPACE "RLBossHUD"

void URLBossHealthWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	auto* Box = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel = RLHud::Card(WidgetTree, Box, FMargin(20,10));
	auto* Position = Canvas->AddChildToCanvas(Panel);
	Position->SetAnchors(FAnchors(.5f,.024f));
	Position->SetAlignment(FVector2D(.5,0));
	Position->SetAutoSize(true);
	auto AddLine = [this,Box](UTextBlock* Left, UTextBlock* Right)
	{
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->AddChildToHorizontalBox(Left)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Row->AddChildToHorizontalBox(Right)->SetVerticalAlignment(VAlign_Center);
		Box->AddChildToVerticalBox(Row);
	};
	Title = RLHud::Label(WidgetTree,TEXT("BossTitle"),16,FLinearColor::White);
	Vital = RLHud::Label(WidgetTree,TEXT("BossHealth"),15,RLHud::Dim);
	AddLine(Title,Vital);
	auto MakeBar = [this](UProgressBar*& Bar, float Height)
	{
		auto* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetHeightOverride(Height);
		Bar = WidgetTree->ConstructWidget<UProgressBar>();
		Bar->SetBorderPadding(FVector2D::ZeroVector);
		Size->SetContent(Bar);
		return Size;
	};
	UProgressBar* Bar = nullptr;
	auto* Main = MakeBar(Bar,12);
	Main->SetWidthOverride(654);
	HealthBar = Bar;
	Box->AddChildToVerticalBox(Main)->SetPadding(FMargin(0,6,0,7));
	Cue = RLHud::Label(WidgetTree,TEXT("BossAction"),14,RLHud::Cyan);
	Detail = RLHud::Label(WidgetTree,TEXT("BossPhase"),14,RLHud::Dim);
	AddLine(Cue,Detail);
	auto* Track = WidgetTree->ConstructWidget<UHorizontalBox>();
	Box->AddChildToVerticalBox(Track);
	for (int32 I=0; I<4; ++I)
	{
		auto* Size = MakeBar(Bar,6);
		auto* Cell = Track->AddChildToHorizontalBox(Size);
		Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Cell->SetPadding(FMargin(I ? 5.f : 0.f,6,0,0));
		Cells.Add(Bar);
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	Panel->SetVisibility(ESlateVisibility::Collapsed);
}

void URLBossHealthWidget::UpdateMechanic(ARLEnemyCharacter& Boss, const URLLinearChamberComponent* Room)
{
	ProtectedPips = 0;
	FText Action, State;
	FLinearColor Tint = RLHud::Cyan;
	TArray<float,TInlineAllocator<4>> Progress;
	float Stagger = 0;
	const auto Recovery = LOCTEXT("Recovery","Barrier reforming");
	const auto Fraction = [](float Value, float Goal)
	{
		return FText::Format(INVTEXT("{0} / {1}"), FMath::FloorToInt(Value), FMath::CeilToInt(Goal));
	};
	if (Room && Room->GetEncounter() == ERLChamberEncounter::Explosion)
	{
		Action = LOCTEXT("Bomb","Return bombs to break the parts");
		Tint = RLHud::Amber;
		int32 Alive = 0;
		for (const auto& Part : Room->GetExplosiveParts())
		{
			const float Value = IsValid(Part) ? Part->GetDurabilityFraction() : 0.f;
			Progress.Add(Value);
			Alive += Value > 0;
		}
		State = FText::Format(LOCTEXT("Parts","Parts   {0} / {1}"),Alive,Progress.Num());
		if (Room->IsExplosiveBossRecovering()) { Action = Recovery; }
		else if (Room->IsExplosiveBossExposed()) { Stagger = Room->GetCoreSecondsLeft(); }
		else if (Room->IsExplosiveBossFinal()) { Action = LOCTEXT("Core","Core exposed  /  Strike with the bat"); }
	}
	else if (const auto* Mirror = Cast<ARLDirectionalShieldBoss>(&Boss); Mirror && Room)
	{
		const bool bFirst = Room->HasReclaimedMirror();
		Stagger = Mirror->GetStaggerSecondsLeft();
		if (Mirror->IsReformingBarrier()) { Action = Recovery; }
		else if (Mirror->IsThrowingShield()) { Action = LOCTEXT("Plate","Parry the shield back at the boss"); }
		else if (Room->IsClaimingMirror()) { Action = LOCTEXT("Claim","Wall takeover incoming"); Tint = RLHud::Amber; }
		else if (Room->HasOccupiedMirror()) { Action = LOCTEXT("Bank","Bank a shot past the frontal shield"); Tint = RLHud::Danger; }
		else { Action = LOCTEXT("Side","Aim for the sides or rear"); }
		if (Stagger<=0 && !Mirror->IsReformingBarrier())
		{
			State = FText::Format(LOCTEXT("Recapture","Reclaimed   {0} / 2"),bFirst ? 1 : 0);
			Progress.Add(bFirst ? 1.f : 0.f);
			Progress.Add(0.f);
		}
	}
	else if (const auto* Rally = Cast<ARLOverloadRallyBoss>(&Boss))
	{
		Tint = RLHud::Violet;
		if (Rally->IsExposed()) { Stagger = FMath::Max(.01f,Rally->GetExposureEndTime()-float(GetWorld()->GetTimeSeconds())); }
		else if (Rally->IsRecovering()) { Action = Recovery; }
		else if (Rally->IsRallyOpportunity()) { Action = LOCTEXT("Opening","Parry the purple shot"); }
		else
		{
			const bool bDuel = Rally->IsRallyInProgress();
			const float Goal = bDuel ? Rally->GetRequiredReturns() : Rally->GetRallyDamageThreshold();
			const float Value = bDuel ? Rally->GetOverloadCount() : Rally->GetRallyDamage();
			Action = bDuel ? (Rally->IsLastHealthPhase() ? LOCTEXT("Final","Final rally") : LOCTEXT("Rally","Rally  /  Return the shot and dodge rings"))
				: LOCTEXT("Charge","Return shots to charge overload");
			State = Fraction(Value,Goal);
			Progress.Add(Value / FMath::Max(Goal,1.f));
		}
	}
	else if (const auto* Twin = Cast<ARLCrossReturnBoss>(&Boss); Twin && Twin->GetLinkedTwin())
	{
		const auto* Other = Twin->GetLinkedTwin();
		const auto* Runner = Twin->IsRunner() ? Twin : Other;
		const auto* Gun = Runner == Twin ? Other : Twin;
		Stagger = Twin->GetStaggerSeconds();
		const float Repair = FMath::Max(Twin->GetRepairSeconds(), Other->GetRepairSeconds());
		const auto* Guarded = Gun->HasTwinGuard() ? Gun : Runner->HasTwinGuard() ? Runner : nullptr;
		const auto* Donor = Guarded == Gun ? Runner : Gun;
		if (Guarded)
		{
			ProtectedPips = Guarded->GetBarrierHits();
			ProtectedTint = Guarded->IsRunner() ? RLHud::Cyan : RLHud::Amber;
		}
		const auto Pips = [Guarded](const ARLCrossReturnBoss* Unit)
		{
			if (Guarded != Unit) { return FText::Format(INVTEXT("{0}/3"), Unit->GetBarrierHits()); }
			return FText::Format(LOCTEXT("TwinLock","{0}/3 [LOCK]"), Unit->GetBarrierHits());
		};
		State = FText::Format(INVTEXT("+  {0}      X  {1}"), Pips(Gun), Pips(Runner));
		if (Twin->GetRecoverySeconds() > 0.f) { Action = Recovery; }
		else if (Repair > 0.f)
		{
			const FText Time = FText::AsNumber(FMath::CeilToInt(Repair*10.f)/10.f);
			if (Runner->IsCoveringRunner()) { Action = FText::Format(LOCTEXT("TwinCover","Cover fire on X  /  {0} s"), Time); }
			else if (Runner->IsRescueDash()) { Action = FText::Format(LOCTEXT("TwinRescue","Lure X into +  /  {0} s"), Time); }
			else if (!(Gun->GetBarrierHits() ? Runner : Gun)->CanBackflow())
			{
				Action = FText::Format(LOCTEXT("TwinRefill","Cross-return to restore backflow  /  {0} s"), Time);
			}
			else
			{
				Action = FText::Format(LOCTEXT("TwinRepair","Bat {0} to reverse the link  /  {1} s"),
					Gun->GetBarrierHits() ? INVTEXT("X") : INVTEXT("+"), Time);
			}
			Tint = RLHud::Danger;
		}
		else if (Runner->IsCrossfireWarning())
		{
			Action = Runner->IsReverseVolley() ? LOCTEXT("TwinReverseVolley","Crossfire  /  Parry X then +") :
				LOCTEXT("TwinCrossfire","Crossfire  /  Parry + then X");
			Tint = RLHud::Danger;
		}
		else if (Runner->IsWindingUp())
		{
			const auto* Dash = Runner->FindComponentByClass<URLBossChargeComponent>();
			if (Dash && Dash->IsDirectionLocked())
			{
				Action = NSLOCTEXT("ReflectionLabTutorial","RollTitle","DODGE ROLL");
				Tint = RLHud::Danger;
				Progress.Add(Dash->GetLockProgress());
			}
			else
			{
				Action = LOCTEXT("TwinDash","Parry + at X or bait X into +");
				Tint = RLHud::Amber;
			}
		}
		else if (Guarded)
		{
			Action = FText::Format(LOCTEXT("TwinGuard","Bat {0} to draw fire  /  Break {1} first"),
				Guarded->GetProjectileOriginIcon(), Donor->GetProjectileOriginIcon());
			Tint = Donor->IsRunner() ? RLHud::Cyan : RLHud::Amber;
		}
		else { Action = LOCTEXT("TwinBreak","Cross-return shots to break both barriers"); }
	}
	else
	{
		const auto* Overload = Boss.FindComponentByClass<URLBossOverloadComponent>();
		const auto* Laser = Boss.FindComponentByClass<URLBossLaserComponent>();
		const auto* Dash = Boss.FindComponentByClass<URLBossChargeComponent>();
		if (Overload && Overload->IsAbsorbing()) { Action = LOCTEXT("Absorb","Absorbing projectiles"); Tint = RLHud::Violet; }
		else if (Laser && (Laser->IsPreparing() || Laser->IsFiring()))
		{
			Action = Laser->IsPreparing() ? LOCTEXT("BeamPrep","Laser charging") : LOCTEXT("Beam","Laser firing");
			Tint = RLHud::Danger;
		}
		else if (Dash && (Dash->IsPreparingCharge() || Dash->IsCharging()))
		{
			Action = Dash->IsPreparingCharge() ? LOCTEXT("DashPrep","Preparing charge") : LOCTEXT("Dash","Charging");
			Tint = RLHud::Amber;
		}
		else if (Overload && Overload->IsOverloading()) { Action = LOCTEXT("Surge","Overload active"); Tint = RLHud::Violet; }
		else { Action = LOCTEXT("Turret","Dodge the beam and return turret fire"); }
	}
	if (Stagger > 0)
	{
		Tint = RLHud::Amber;
		Action = LOCTEXT("Stagger","STAGGER  /  Strike with the bat");
		State = FText::Format(LOCTEXT("Seconds","{0} s"),FText::AsNumber(FMath::CeilToFloat(Stagger*10.f)/10.f));
		Progress.Reset();
	}
	Cue->SetText(Action);
	Cue->SetColorAndOpacity(Tint);
	Detail->SetText(State);
	for (int32 I=0; I<Cells.Num(); ++I)
	{
		auto* Cell = Cells[I].Get();
		const bool bShow = Progress.IsValidIndex(I);
		Cell->GetParent()->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShow)
		{
			Cell->SetPercent(FMath::Clamp(Progress[I],0.f,1.f));
			Cell->SetFillColorAndOpacity(Tint);
		}
	}
}
void URLBossHealthWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!GetOwningPlayerPawn()) { Panel->SetVisibility(ESlateVisibility::Collapsed); return; }
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ARLGameModeBase>() : nullptr;
	if (Mode && Mode->IsLinearCampaign())
	{
		BoundBoss = Mode->IsCurrentRoundTutorial() || Mode->GetRunState() != ERLRunState::PlayingRound ? nullptr : Mode->GetChamberBoss();
	}
	else if (!BoundBoss.IsValid() || !BoundBoss->IsPoolActive())
	{
		BoundBoss.Reset();
		SearchDelay -= InDeltaTime;
		if (SearchDelay <= 0.0f && GetWorld())
		{
			SearchDelay = 0.25f;
			for (TActorIterator<ARLRobotBossCharacter> It(GetWorld()); It; ++It)
			{
				if (It->IsPoolActive()) { BoundBoss = *It; break; }
			}
		}
	}
	ARLEnemyCharacter* Boss = BoundBoss.Get();
	URLHealthComponent* Health = Boss ? Boss->FindComponentByClass<URLHealthComponent>() : nullptr;
	if (!Boss || !Boss->IsPoolActive() || Boss->IsSpawning() || !Health || Health->IsDead())
	{
		Panel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	RefreshDelay -= InDeltaTime;
	if (RefreshDelay <= 0 || Panel->GetVisibility() == ESlateVisibility::Collapsed)
	{
		RefreshDelay = .05f;
		if (Mode && Mode->IsLinearCampaign())
		{
			const FText Number = FText::AsCultureInvariant(FString::Printf(TEXT("%02d"), Mode->GetCurrentRoundNumber()));
			Title->SetText(FText::Format(INVTEXT("{0}    /    {1}"), Number, Mode->GetCurrentWaveDisplayName()));
		}
		else
		{
			Title->SetText(LOCTEXT("Robot","05    /    FINAL TEST"));
		}
		Vital->SetText(FText::Format(INVTEXT("{0}  /  {1}"), FMath::CeilToInt(Health->GetCurrentHealth()), FMath::CeilToInt(Health->GetMaxHealth())));
		UpdateMechanic(*Boss, Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr);
	}
	const auto* Overload = Boss->FindComponentByClass<URLBossOverloadComponent>();
	const bool bAbsorbing = Overload && Overload->IsAbsorbing();
	HealthBar->SetPercent(FMath::Clamp(Health->GetCurrentHealth() / FMath::Max(1.0f, Health->GetMaxHealth()), 0.0f, 1.0f));
	HealthBar->SetFillColorAndOpacity(bAbsorbing ? FLinearColor(0.7f, 0.04f, 1.0f) : FLinearColor(1.0f, 0.12f, 0.04f));
	Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

int32 URLBossHealthWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Clip, Elements, Layer, Style, bParentEnabled);
	if (!ProtectedPips || !Panel || !Panel->IsVisible() || !Detail) { return Layer; }
	const FGeometry& Text = Detail->GetCachedGeometry();
	if (Text.GetLocalSize().Y <= 0.) { return Layer; }
	// Three cells beside the localized readout. The padlock stays on the last cell to break.
	const FVector2f Anchor(Geometry.AbsoluteToLocal(Text.LocalToAbsolute(FVector2D(0, Text.GetLocalSize().Y * .5))));
	const auto Paint = Geometry.ToPaintGeometry();
	for (int32 I = 0; I < 3; ++I)
	{
		const FVector2f Start = Anchor + FVector2f(-59.f + 16.f * I, 2.f);
		const FLinearColor Fill = I < ProtectedPips ? ProtectedTint : FLinearColor(.06f,.12f,.16f);
		FSlateDrawElement::MakeLines(Elements, Layer+1, Paint, TArray<FVector2f>{Start, Start + FVector2f(12,0)},
			ESlateDrawEffect::None, Fill, false, 9.f);
	}
	const FVector2f P = Anchor + FVector2f(-53,0);
	FSlateDrawElement::MakeLines(Elements, Layer+2, Paint, TArray<FVector2f>{P+FVector2f(-4,-2), P+FVector2f(-4,-6),
		P+FVector2f(-2,-8), P+FVector2f(2,-8), P+FVector2f(4,-6), P+FVector2f(4,-2)},
		ESlateDrawEffect::None, ProtectedTint, true, 2.f);
	FSlateDrawElement::MakeLines(Elements, Layer+2, Paint, TArray<FVector2f>{P, P+FVector2f(0,4)},
		ESlateDrawEffect::None, FLinearColor::Black, false, 2.f);
	return Layer+2;
}

#undef LOCTEXT_NAMESPACE
