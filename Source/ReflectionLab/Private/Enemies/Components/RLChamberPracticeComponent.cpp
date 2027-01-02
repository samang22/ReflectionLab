#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "Framework/RLPlaytest.h"
#include "Framework/RLCampaignVera.h"

#include "Camera/PlayerCameraManager.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "EngineUtils.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/Components/RLParryFeedbackComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/TextRenderComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Combat/RLProjectileVisualComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	const FLinearColor RallyViolet(0.62f, 0.07f, 1.0f);
	const FLinearColor CrossGold(1.0f, 0.29f, 0.015f);
	const FLinearColor CrossCyan(0.03f, 0.82f, 1.0f);
	const FLinearColor OpenCyan(0.12f, 0.85f, 1.0f);
	constexpr float RallySpeed = 975.f;
	constexpr float CounterSpeed = 1365.f;
	constexpr float OverloadStopSeconds = .15f;
	struct FPracticeBeat
	{
		float MinDelay;
		float MaxDelay;
		float Speed;
		bool bSplit;
		bool bDelayed;
	};
	constexpr FPracticeBeat Beats[] = {
		{.25f, .38f, CounterSpeed, false, false},
		{.20f, .32f, 1911.f, false, false},
		{.55f, .85f, 2184.f, false, true},
		{.35f, .50f, 1911.f, true, false}
	};
	constexpr double WarningEmphasisSeconds = 0.2;
	constexpr double PracticeInitialDelay = 0.55;
	constexpr double PracticeRallyRetryDelay = 0.55;
}

URLChamberPracticeComponent::URLChamberPracticeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

URLChamberPracticeComponent* URLChamberPracticeComponent::Attach(ARLEnemyCharacter& Enemy, ERole NewRole)
{
	auto* Practice = NewObject<URLChamberPracticeComponent>(&Enemy);
	Practice->Role = NewRole;
	Enemy.TrialKit->Equip(NewRole == ERole::Rally ? ERLEnemyKit::Duelist :
		(NewRole == ERole::CrossSource ? ERLEnemyKit::Gunner : ERLEnemyKit::Runner));
	Practice->RegisterComponent();
	if (NewRole != ERole::Rally) { Practice->Marker = CreateMarker(Enemy, 135.0f, 68.0f); }
	Enemy.SetTutorialMovementLocked(true);
	return Practice;
}

bool URLChamberPracticeComponent::StartRally(ARLEnemyCharacter& Enemy, URLProjectileDefinitionDataAsset* Definition, bool bAdvanced)
{
	const auto* Attack = Enemy.FindComponentByClass<URLEnemyAttackComponent>();
	if (!Enemy.IsPoolActive() || !Enemy.GetWorld() || !Attack || !Attack->GetProjectileClass() || !Definition ||
		Definition->Behavior != ERLProjectileBehavior::Normal || Enemy.FindComponentByClass<URLChamberPracticeComponent>())
	{
		return false;
	}
	auto* Practice = Attach(Enemy, ERole::Rally);
	auto* Health = Enemy.FindComponentByClass<URLHealthComponent>();
	Practice->OriginalMaxHealth = Health->GetMaxHealth();
	Practice->OriginalMeshScale = Enemy.GetMesh()->GetRelativeScale3D();
	Enemy.GetMesh()->SetRelativeScale3D(Practice->OriginalMeshScale * 1.3f);
	Health->InitializeHealth(bAdvanced ? 12.f : 8.f);
	Practice->RallyDefinition = Definition;
	Practice->bAdvancedRally = bAdvanced;
	Practice->bBarrierLocked = true;
	Practice->NextActionTime = Enemy.GetWorld()->GetTimeSeconds() + PracticeInitialDelay;
	Enemy.SetTutorialCombatControlled(true);
	Enemy.SetRequiresBatHit(true);
	Enemy.SetShieldEmitter(true);
	Enemy.FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(RallyViolet);
	Practice->SetComponentTickEnabled(true);
	return true;
}

bool URLChamberPracticeComponent::StartRallyGroup(TArrayView<ARLEnemyCharacter*> Enemies,
	URLProjectileDefinitionDataAsset* Definition, bool bAdvanced, bool bChain, bool bDischarge)
{
	// Two strafers, two rear flankers, then ordinary shooters. Only the leader duels.
	if (Enemies.IsEmpty() || !Enemies[0] || !StartRally(*Enemies[0], Definition, bAdvanced)) { return false; }
	auto* Practice = Enemies[0]->FindComponentByClass<URLChamberPracticeComponent>();
	Practice->bDischargeOnWin = bDischarge;
	if (bChain && !bDischarge) { Practice->ChainStage = 0; }
	for (int32 Index = 1; Index < Enemies.Num(); ++Index)
	{
		Practice->Escorts.Add(FEscort{Enemies[Index], Enemies[Index]->GetPoolActivationSerial()});
		auto* Attack = Enemies[Index]->FindComponentByClass<URLEnemyAttackComponent>();
		Attack->SetChamberBurst(1, 0.1f);
		if (Index <= 2) { Enemies[Index]->FindComponentByClass<URLEnemyMovementComponent>()->EnablePracticeStrafe(); }
		if (bAdvanced && Index == 1) { Attack->EnableBankRings(); }
	}
	return true;
}

void URLChamberPracticeComponent::OnDefeated()
{
	if (Role != ERole::Rally)
	{
		PauseEscorts(false);
		if (auto* Other = GetPartner()) { Other->Enrage(); }
		Partner.Reset();
		SetComponentTickEnabled(false);
		return;
	}
	if (Role != ERole::Rally || bBarrierLocked || (bSuccessor && ChainStage != 1)) { return; }
	TArray<TWeakObjectPtr<ARLEnemyCharacter>> Survivors;
	for (const auto& Entry : Escorts)
	{
		auto* Enemy = Entry.Enemy.Get();
		if (Enemy && Enemy->IsPoolActive() && Enemy->GetPoolActivationSerial() == Entry.Serial &&
			!Enemy->FindComponentByClass<URLHealthComponent>()->IsDead())
		{
			Survivors.Add(Enemy);
		}
	}
	if (Survivors.IsEmpty()) { return; }

	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Player)
	{
		if (auto* Old = Focus.Get()) { Old->DestroyComponent(); }
		Focus.Reset();
		auto* TransferPulse = NewObject<URLRallyFocusComponent>(Player);
		TransferPulse->RegisterComponent();
		FRLPlaytest::Event(this, bDischargeOnWin ? TEXT("rally_discharge") : TEXT("transfer"));
		TransferPulse->Transfer(*CastChecked<ARLEnemyCharacter>(GetOwner()), Survivors, RallyDefinition, bDischargeOnWin);
	}
	if (bDischargeOnWin)
	{
		// This wave spends all stored charge on the linked shooters. Never promote an heir.
		if (!Player)
		{
			for (const auto& Weak : Survivors)
			{
				Weak->TryAbsorbReflectedProjectile((Weak->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D());
			}
		}
		return;
	}

	// Prefer a shielded escort so a previously exposed target stays vulnerable.
	auto* Candidate = Survivors[0].Get();
	for (const auto& Weak : Survivors)
	{
		if (Weak->IsShieldEmitterActive()) { Candidate = Weak.Get(); break; }
	}
	URLChamberPracticeComponent* Next = nullptr;
	if (bAdvancedRally && StartRally(*Candidate, RallyDefinition, true))
	{
		Next = Candidate->FindComponentByClass<URLChamberPracticeComponent>();
		FRLPlaytest::Event(this, TEXT("successor"));
		Next->bSuccessor = true;
		if (ChainStage != INDEX_NONE)
		{
			Next->ChainStage = ChainStage + 1;
			if (Next->ChainStage == 2) { URLCampaignVera::Cue(this, TEXT("R03Heir")); }
			// Stun has already stopped firing and returned any held counter.
			Candidate->FindComponentByClass<URLEnemyAttackComponent>()->ClearOvercharge();
		}
		// Leave the entire transfer volley clear before the successor starts a duel.
		Next->NextActionTime += URLRallyFocusComponent::TransferCharge;
		if (ChainStage != 1)
		{
			Next->NextActionTime += FMath::Max(0, Survivors.Num() - 2) * URLEnemyAttackComponent::FEscortCounters::ShotGap;
		}
	}
	const auto Group = MakeShared<URLEnemyAttackComponent::FEscortCounters>();
	Group->Limit = bAdvancedRally ? 3 : 2;
	for (const auto& Weak : Survivors)
	{
		auto* Enemy = Weak.Get();
		if (Next && Enemy == Candidate) { continue; }
		if (Next) { Next->Escorts.Add(FEscort{Enemy, Enemy->GetPoolActivationSerial()}); }
		auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
		Attack->EnableOvercharge(Group->Shooters++, Group, Player ? URLRallyFocusComponent::TransferCharge : 0.f);
		if (!Player) { Attack->ShowOvercharge(); }
	}
}

bool URLChamberPracticeComponent::GetProjectileTint(FLinearColor& OutTint) const
{
	if (Role == ERole::Rally) { return false; }
	OutTint = Role == ERole::CrossSource ? CrossGold : CrossCyan;
	return true;
}

FText URLChamberPracticeComponent::GetProjectileIcon() const
{
	switch (Role)
	{
	case ERole::CrossSource: return FText::FromString(TEXT("+"));
	case ERole::CrossReceiver: return FText::FromString(TEXT("X"));
	default: return FText::GetEmpty();
	}
}

UTextRenderComponent* URLChamberPracticeComponent::CreateMarker(AActor& Actor, float Height, float WorldSize)
{
	auto* Text = NewObject<UTextRenderComponent>(&Actor);
	Text->SetupAttachment(Actor.GetRootComponent());
	Text->SetAbsolute(false, true, true);
	Text->SetRelativeLocation(FVector(0, 0, Height));
	Text->SetWorldRotation(FRotator(75, -90, 0));
	if (const auto* Camera = UGameplayStatics::GetPlayerCameraManager(&Actor, 0))
	{
		Text->SetWorldRotation((-Camera->GetCameraRotation().Vector()).Rotation());
	}
	Text->SetHorizontalAlignment(EHTA_Center);
	Text->SetVerticalAlignment(EVRTA_TextCenter);
	Text->SetWorldSize(WorldSize);
	Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Text->SetCanEverAffectNavigation(false);
	Text->SetCastShadow(false);
	Text->RegisterComponent();
	return Text;
}

void URLChamberPracticeComponent::UpdateMarker(const FText& Icon, const FLinearColor& Color)
{
	if (!Marker) { return; }
	Marker->SetText(Icon);
	Marker->SetTextRenderColor(Color.ToFColorSRGB());
}

ARLProjectile* URLChamberPracticeComponent::GetLiveShot() const
{
	auto* Shot = RallyShot.Get();
	return Shot && Shot->IsPoolActive() && !Shot->IsFadingOut() && Shot->GetLaunchSerial() == RallyShotSerial &&
		Shot->IsBossRallyShot() ? Shot : nullptr;
}

void URLChamberPracticeComponent::OnRallyParry(ARLProjectile& Shot, APawn& Player)
{
	if (Role != ERole::Rally || !bBarrierLocked || RallyPhase != ERallyPhase::Incoming ||
		GetLiveShot() != &Shot || !Player.IsPlayerControlled()) { return; }
	ReturnTarget.Reset();
	for (const auto& Entry : Escorts)
	{
		auto* Enemy = Entry.Enemy.Get();
		if (!Enemy || !Enemy->IsPoolActive() || Enemy->GetPoolActivationSerial() != Entry.Serial) { continue; }
		// Each ownership change clears movement ignores. Keep the duel lane clear on every return.
		Shot.GetCollisionSphere()->IgnoreActorWhenMoving(Enemy, true);
	}
	if (!bInDuel) { bOpeningReturned = true; }
	if (bInDuel && Focus.IsValid()) { Focus->ParryBeat(Returns + 1); }
}

void URLChamberPracticeComponent::BeginDuel(ARLProjectile& Shot, APawn& Player)
{
	TArray<TWeakObjectPtr<ARLEnemyCharacter>> Active;
	for (const auto& Entry : Escorts)
	{
		const auto* Enemy = Entry.Enemy.Get();
		if (Enemy && Enemy->IsPoolActive() && Enemy->GetPoolActivationSerial() == Entry.Serial)
		{
			Active.Add(Entry.Enemy);
		}
	}
	bInDuel = true;
	MissedOpeners = 0;
	bOpeningReturned = false;
	if (Focus.IsValid()) { Focus->DestroyComponent(); }
	auto* Effect = NewObject<URLRallyFocusComponent>(&Player);
	Focus = Effect;
	Effect->RegisterComponent();
	Effect->Start(*CastChecked<ARLEnemyCharacter>(GetOwner()), Active, RallyDefinition);
	Effect->ParryBeat(Returns + 1);
	// Clear only this room's hostile fire. Leave player returns and the rally itself intact.
	const auto IsEscort = [this](const AActor* Owner)
	{
		return Owner && Escorts.ContainsByPredicate([Owner](const FEscort& Entry)
		{
			return Entry.Enemy.Get() == Owner && Entry.Enemy->GetPoolActivationSerial() == Entry.Serial;
		});
	};
	for (TActorIterator<ARLProjectile> It(GetWorld()); It; ++It)
	{
		if (*It != &Shot && It->IsPoolActive() && !It->IsReflected() && IsEscort(It->GetOwner())) { It->ReturnForCleanup(); }
	}
	for (TActorIterator<ARLExpandingRingAttack> It(GetWorld()); It; ++It)
	{
		if (It->IsPoolActive() && IsEscort(It->GetOwner())) { It->ReturnToPool(); }
	}
}

bool URLChamberPracticeComponent::HandleProjectile(ARLProjectile& Projectile)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Projectile.IsReflected() || !Enemy->IsPoolActive() || Enemy->IsSpawning()) { return false; }

	if (Role != ERole::Rally)
	{
		auto* Source = Partner.Get();
		const auto* Definition = Projectile.GetProjectileDefinition();
		auto* Other = GetPartner();
		if (!Other || !Projectile.WasLaunchedBy(Source) ||
			!Definition || Definition->Behavior != ERLProjectileBehavior::Normal || Projectile.IsGuardProjectile())
		{
			return false;
		}
		const bool bGunner = Role == ERole::CrossSource;
		// One original shot can affect the pair once, even if its first fragment exposed the target.
		if (bAdvancedPair && !Projectile.TrySpendTwinHit())
		{
			Projectile.ReturnToPool();
			return true;
		}
		if (StaggerUntil > 0.) { return false; }
		FRLPlaytest::Event(this, bGunner ? TEXT("twin_cyan_return") : TEXT("twin_orange_return"));
		if (!bBarrierLocked && !bGunner) { return false; }
		const bool bShieldHit = bBarrierLocked;
		if (bShieldHit && CrossGroup == ECrossGroup::Synchronized && ShieldHits == 2 && Other->ShieldHits == 2)
		{
			// Stop both wind-ups once. Finish each remaining pip separately.
			auto* Gun = bGunner ? this : Other;
			Gun->BackflowUntil = GetWorld()->GetTimeSeconds() + .24;
			Gun->bBackflowFromGun = bGunner;
			BreakLinkShield(Projectile.GetVelocity(), .9f);
			Other->BreakLinkShield((Source->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D(), .9f);
			FRLPlaytest::Event(this, TEXT("twin_sync_interrupt"));
		}
		else if (bShieldHit) { BreakLinkShield(Projectile.GetVelocity()); }
		else { InterruptPairAttack(PairHitStun); }

		// A quick double break already pulses at both ends. Independent shots still deal their hits.
		if (bGunner && GetWorld()->GetTimeSeconds() >= NextOverloadAt)
		{
			DischargePair(EDischarge::GunnerOverload);
		}
		if (!bShieldHit) { return false; }
		Projectile.ReturnToPool();
		return true;
	}

	if (!bBarrierLocked || &Projectile != GetLiveShot()) { return false; }
	if (RallyPhase != ERallyPhase::Incoming) { return true; }
	if (!bInDuel)
	{
		auto* Player = Projectile.GetInstigator();
		if (IsValid(Player) && Player->IsPlayerControlled()) { BeginDuel(Projectile, *Player); }
	}
	const int32 CounterCount = UE_ARRAY_COUNT(Beats);
	const int32 RequiredReturns = ChainStage != INDEX_NONE ? 6 + ChainStage : (bSuccessor ? 8 : (bAdvancedRally ? 7 : 6));
	if (++Returns >= RequiredReturns)
	{
		FRLPlaytest::Event(this, TEXT("rally_win"));
		if (Focus.IsValid()) { Focus->ReleaseAfter(.4f, true); }
		bInDuel = false;
		// Keep the shield locked until death so no extra swing or contact can finish the duel twice.
		RallyPhase = ERallyPhase::Overloading;
		FinalImpact = Projectile.GetVelocity();
		Enemy->GetCharacterMovement()->StopMovementImmediately();
		Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(RallyViolet * 5.f);
		if (auto* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			if (auto* Feedback = Player->FindComponentByClass<URLParryFeedbackComponent>())
			{
				Feedback->TriggerHitStop(OverloadStopSeconds);
			}
		}
		Projectile.ReturnToPool();
		RallyShot.Reset();
		return true;
	}

	Projectile.HoldForBossReturn();
	Projectile.SetParryEnabled(false);
	if (!bRetryCounter) { CounterStage = CounterStage % CounterCount + 1; }
	bRetryCounter = false;
	RallyPhase = ERallyPhase::HeldReturn;
	bWarningEmphasized = false;
	const auto& Beat = Beats[CounterStage - 1];
	const double Now = GetWorld()->GetTimeSeconds();
	// A wide return replaces one normal beat, never the dodge pulse at hit two.
	const bool bIntro = !bAdvancedRally || ChainStage == 0;
	bPendingLane = bInDuel && (bIntro ? Returns == 4 : Returns == 1 || Returns == 5);
	const bool bCrossStep = bPendingLane && (bSuccessor || (bDischargeOnWin && Returns == 5));
	const bool bSidestep = bCrossStep || (ChainStage != 0 && bAdvancedRally && (bSuccessor || Returns % 2 == 0));
	// Sample once after accounting for movement, so a minimum hold cannot erase the variation.
	constexpr double SidestepDuration = .36;
	const double Delay = bSidestep && !Beat.bDelayed
		? SidestepDuration + FMath::FRandRange(.15f, .33f)
		: FMath::FRandRange(Beat.MinDelay, Beat.MaxDelay);
	const auto* Target = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Offset = Target ? Target->GetActorLocation() - Enemy->GetActorLocation() : FVector::ZeroVector;
	const FVector Forward = Offset.GetSafeNormal2D();
	const double Duration = bSidestep ? SidestepDuration : FMath::Min(.24, Delay);
	if (bSidestep)
	{
		const int32 Pair = bCrossStep ? (Returns == 1 ? 0 : 1) : (bSuccessor ? Returns - 1 : Returns / 2 - 1);
		StepVelocity = FVector::CrossProduct(FVector::UpVector, Forward) * ((Pair % 2 ? -1. : 1.) * (bSuccessor ? 600. : 500.) / Duration);
		if (Target)
		{
			// In concave rooms a legal sidestep can put a corner between the two opponents.
			const auto* Capsule = Enemy->GetCapsuleComponent();
			const FVector Start = Enemy->GetActorLocation();
			FCollisionQueryParams Query(SCENE_QUERY_STAT(RallySidestep), false, Enemy);
			Query.AddIgnoredActor(&Projectile);
			const auto Blocked = [&](const FVector& Delta)
			{
				const FVector End = Start + Delta;
				return GetWorld()->SweepTestByChannel(Start, End, FQuat::Identity,
					Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(-2.f), Query,
					FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())) ||
					GetWorld()->SweepTestByObjectType(End, Target->GetActorLocation(), FQuat::Identity,
						FCollisionObjectQueryParams(ECC_WorldStatic),
						FCollisionShape::MakeSphere(Projectile.GetCollisionSphere()->GetScaledSphereRadius()), Query);
			};
			if (Blocked(StepVelocity * Duration))
			{
				StepVelocity = Blocked(-StepVelocity * Duration) ? FVector::ZeroVector : -StepVelocity;
			}
		}
	}
	else
	{
		StepVelocity = Forward * (FMath::Clamp(Offset.Size2D() - 780., 0., 190.) / Duration);
	}
	if (bPendingLane && !bCrossStep) { StepVelocity = FVector::ZeroVector; }
	StepEnd = Now + (bPendingLane && StepVelocity.IsNearlyZero() ? 0. : Duration);
	double Hold = bPendingLane ? StepEnd - Now + FMath::FRandRange(.75f, .85f) : Delay;
	if (Returns == 2 && (ChainStage == INDEX_NONE || ChainStage == 2) && Focus.IsValid())
	{
		Hold = FMath::Max(Hold, double(Focus->BeginDodgeBeat()));
	}
	if (Beat.bDelayed && ChainStage != 0)
	{
		ChargeScale = Projectile.GetVisualMesh()->GetRelativeScale3D();
		if (!bPendingLane) { Hold += URLRallyFocusComponent::FeintDelay; }
	}
	NextActionTime = Now + Hold;
	Enemy->AttackComponent->PrepareShot(Hold);
	Projectile.RestartLifetime(5.f + Hold);
	const float Progress = static_cast<float>(Returns - 1) / (RequiredReturns - 2);
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(
		FLinearColor::LerpUsingHSV(FLinearColor(.42f, .008f, 1.f), FLinearColor(1.f, .002f, .006f), Progress));
	return true;
}

void URLChamberPracticeComponent::OpenBarrier(const FVector& Incoming)
{
	bBarrierLocked = false;
	SetComponentTickEnabled(false);
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->BreakBarrier(Incoming, Role == ERole::Rally);
	UpdateMarker(GetProjectileIcon(), OpenCyan);
	UE_LOG(LogTemp, Display, TEXT("[ChamberPractice] %s opened the practice barrier on %s."),
		Role == ERole::Rally ? TEXT("Rally") : TEXT("Cross return"), *Enemy->GetName());
}

void URLChamberPracticeComponent::AdvanceFormation(ARLEnemyCharacter& Enemy, APawn& Player, float Dt, double Now)
{
	if (Dt <= 0.f) { return; }
	const FVector Start = Enemy.GetActorLocation();
	const FVector ToPlayer = Player.GetActorLocation() - Start;
	const FVector Forward = ToPlayer.GetSafeNormal2D();
	if (RallyPhase == ERallyPhase::Charging && ToPlayer.Size2D() < 780.)
	{
		Enemy.AddActorWorldOffset(-Forward * FMath::Min(780. - ToPlayer.Size2D(), 2100. * Dt), true);
	}
	else if (RallyPhase == ERallyPhase::HeldReturn && GetLiveShot())
	{
		const double Step = FMath::Clamp(StepEnd - Now + Dt, 0., double(Dt));
		FVector Delta = StepVelocity * Step;
		const double Excess = Delta.Dot(Forward) - FMath::Max(0., ToPlayer.Size2D() - 780.);
		if (Excess > 0.) { Delta -= Forward * Excess; }
		Enemy.AddActorWorldOffset(Delta, true);
	}
	else if (RallyPhase == ERallyPhase::Ready && !Focus.IsValid())
	{
		Enemy.AddActorWorldOffset(Forward * FMath::Clamp(ToPlayer.Size2D() - 1100., 0., 340. * Dt), true);
	}
	Enemy.GetCharacterMovement()->Velocity = (Enemy.GetActorLocation() - Start) / Dt;
	if (RallyPhase == ERallyPhase::Charging || RallyPhase == ERallyPhase::HeldReturn)
	{
		if (auto* Shot = GetLiveShot())
		{
			if (bPendingLane && Now >= StepEnd)
			{
				bPendingLane = false;
				LockReturnLane(Enemy, Player, *Shot);
			}
			const FVector Aim = ReturnTarget.Get(Player.GetActorLocation()) - Enemy.GetActorLocation();
			Shot->SetActorLocation(Enemy.GetActorLocation() + Aim.GetSafeNormal2D() *
				FMath::Min(Enemy.GetSimpleCollisionRadius() + 28., Aim.Size2D() * .9));
		}
	}
	if (bInDuel || Focus.IsValid()) { return; }
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	for (int32 I = 2; I < FMath::Min(4, Escorts.Num()); ++I)
	{
		const auto& Entry = Escorts[I];
		auto* Guard = Entry.Enemy.Get();
		if (!Guard || !Guard->IsPoolActive() || Guard->GetPoolActivationSerial() != Entry.Serial ||
			Guard->IsSpawning() || Guard->FindComponentByClass<URLEnemyMovementComponent>()->IsRepositioning()) { continue; }
		const FVector Goal = Player.GetActorLocation() + Forward * 420. + Side * (I == 2 ? 680. : -680.);
		const FVector Path = Goal - Guard->GetActorLocation();
		Guard->AddActorWorldOffset(Path.GetSafeNormal2D() * FMath::Min(Path.Size2D(), 260. * Dt), true);
	}
}

void URLChamberPracticeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Enemy->IsPoolActive() || Enemy->IsSpawning() || !Player) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	if (Role != ERole::Rally)
	{
		UpdatePair(*Enemy, *Player, DeltaTime, Now);
		if (IsValid(Marker))
		{
			// Recompute from the enemy after movement and icon changes, never from last frame's correction.
			const FVector Anchor = Enemy->GetActorLocation() + FVector(0, 0, 68.) + Marker->GetUpVector() * 108.;
			const auto* PC = Cast<ARLPlayerController>(Player->GetController());
			const bool bPinWarning = JointPhase == EJointPhase::FollowUp || JointPhase == EJointPhase::Burst;
			Marker->SetWorldLocation(PC ? PC->PlaceCombatMarker(Anchor, *Marker, bPinWarning) : Anchor);
		}
		return;
	}
	if (RallyPhase == ERallyPhase::Overloading)
	{
		auto* Feedback = Player->FindComponentByClass<URLParryFeedbackComponent>();
		if (Feedback && Feedback->IsHitStopActive()) { return; }
		// The duelist's barrier owns the burst. Only reuse the player's contact flash and sparks.
		if (Feedback) { Feedback->PlayBatHit(Enemy->GetActorLocation()); }
		if (!bAdvancedRally) { URLCampaignVera::Cue(this, TEXT("R03FirstWin")); }
		OpenBarrier(FinalImpact);
		auto* Health = Enemy->FindComponentByClass<URLHealthComponent>();
		// OnDeath transfers the charge and returns this actor to its pool synchronously.
		Health->ApplyDamage(Health->GetCurrentHealth());
		return;
	}
	if (!bBarrierLocked) { return; }
	if (Role == ERole::Rally) { AdvanceFormation(*Enemy, *Player, DeltaTime, Now); }
	if (RallyPhase == ERallyPhase::HeldReturn)
	{
		if (auto* Shot = GetLiveShot())
		{
			const FVector ToPlayer = Player->GetActorLocation() - Shot->GetActorLocation();
			const auto& Beat = Beats[CounterStage - 1];
			if (Beat.bDelayed && !bPendingLane && !ReturnTarget && !bWarningEmphasized && NextActionTime - Now <= WarningEmphasisSeconds)
			{
				bWarningEmphasized = true;
				if (Warning) { Warning->SetVisibility(false); }
			}
			if (Beat.bDelayed && !bPendingLane && !ReturnTarget)
			{
				if (ChainStage != 0) { Shot->GetVisualMesh()->SetRelativeScale3D(ChargeScale * URLRallyFocusComponent::FeintScale(NextActionTime - Now)); }
				UpdateWarning(*Shot, ToPlayer.GetSafeNormal2D(), ToPlayer.Size2D());
			}
		}
		else if (Warning) { Warning->SetVisibility(false); }
	}
	if (RallyPhase == ERallyPhase::HeldReturn && Focus.IsValid() && Focus->HasMissedDodgeBeat(Now >= NextActionTime))
	{
		// Reuse the normal miss, escort volley and retry logic even with debug immunity.
		if (auto* Shot = GetLiveShot()) { Shot->ReturnToPool(); }
		if (Warning) { Warning->SetVisibility(false); }
		NextActionTime = Now;
	}
	if (Now >= NextActionTime) { UpdateRally(*Enemy, *Player, Now); }
}

void URLChamberPracticeComponent::UpdateRally(ARLEnemyCharacter& Enemy, APawn& Player, double Now)
{
	if (RallyPhase == ERallyPhase::Ready)
	{
		bWarningEmphasized = false;
		PrepareRallyShot(Enemy, Player, Now);
		return;
	}
	auto* Shot = GetLiveShot();
	if (Shot && ReturnTarget && RallyPhase == ERallyPhase::Incoming && !Shot->IsReflected())
	{
		// A wide shot may never touch the player. Resolve it as soon as it passes the catch zone.
		if (FVector::DotProduct(Shot->GetActorLocation() - *ReturnTarget, Shot->GetVelocity().GetSafeNormal2D()) > 180.)
		{
			Shot->ReturnToPool();
			Shot = nullptr;
		}
	}
	if (Shot && bInDuel && RallyPhase == ERallyPhase::Incoming && Shot->IsReflected() &&
		Shot->GetInstigator() == &Player)
	{
		const FVector Origin = Player.GetActorLocation();
		if (FVector::DistSquared2D(Origin, Shot->GetActorLocation()) > FVector::DistSquared2D(Origin, Enemy.GetActorLocation()))
		{
			// Resolve the miss now, before a wall hit or the projectile lifetime ends.
			Shot->ReturnToPool();
			Shot = nullptr;
		}
	}
	if (!Shot)
	{
		const bool bMissedLane = ReturnTarget.IsSet();
		HideReturnLane();
		ReturnTarget.Reset();
		bPendingLane = false;
		if (RallyPhase != ERallyPhase::Charging)
		{
			FRLPlaytest::Event(this, TEXT("rally_fail"), Returns > 0 ? static_cast<float>(CounterStage) : 0.f);
			// Distinguish a misdirected return from not parrying or missing the ring.
			if (!bInDuel)
			{
				MissedOpeners = bOpeningReturned ? MissedOpeners + 1 : 0;
				if (MissedOpeners == 2) { URLCampaignVera::Cue(this, TEXT("R03Miss")); }
				bOpeningReturned = false;
			}
			else if (!bMissedLane && RallyPhase == ERallyPhase::Incoming && ChainStage != 0 &&
				CounterStage > 0 && Beats[CounterStage - 1].bDelayed && ++MissedFeints == 2)
			{
				URLCampaignVera::Cue(this, TEXT("R03Feint"));
			}
		}
		// Delay the next rally until the warning and the synchronized shot have finished.
		const double VolleyDuration = bInDuel && Focus.IsValid() ? Focus->BeginVolley() : 0.;
		bInDuel = false;
		Returns = 0;
		CounterStage = FMath::Max(1, CounterStage - 1);
		bRetryCounter = true;
		RallyPhase = ERallyPhase::Ready;
		NextActionTime = Now + PracticeRallyRetryDelay + VolleyDuration;
		Enemy.FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(RallyViolet);
		return;
	}
	if (RallyPhase == ERallyPhase::Charging || RallyPhase == ERallyPhase::HeldReturn)
	{
		if (Warning) { Warning->SetVisibility(false); }
		const FVector Offset = ReturnTarget.Get(Player.GetActorLocation()) - Shot->GetActorLocation();
		HideReturnLane();
		const FVector Direction = Offset.GetSafeNormal2D();
		if (Direction.IsNearlyZero()) { Shot->ReturnToPool(); return; }
		if (RallyPhase == ERallyPhase::Charging)
		{
			RallyPhase = ERallyPhase::Incoming;
			FRLPlaytest::Event(this, TEXT("rally_start"));
			Shot->ReleaseBossRallyShot(Direction, RallySpeed);
		}
		else
		{
			RallyPhase = ERallyPhase::Incoming;
			const auto& Beat = Beats[CounterStage - 1];
			const float Speed = Beat.Speed * (ChainStage == 2 ? 1.15f : 1.f);
			if (!Shot->ReturnFromBossRally(Enemy, Direction, Speed)) { Shot->ReturnToPool(); return; }
			if (!ReturnTarget && ChainStage != 0 && bAdvancedRally && Beat.bSplit) { FireFlanks(Enemy, Shot->GetActorLocation(), Direction, Speed); }
		}
		Enemy.AttackComponent->PlayLaunchSound(RallyDefinition, Shot->GetActorLocation());
		Enemy.AttackComponent->OnShotSpawned.ExecuteIfBound();
	}
}

void URLChamberPracticeComponent::FireFlanks(ARLEnemyCharacter& Enemy, const FVector& Spawn, const FVector& Direction, float Speed)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	const auto* Attack = Enemy.FindComponentByClass<URLEnemyAttackComponent>();
	if (!Pool || !Attack) { return; }
	// Keep both flanks inside a single well-timed parry even across a large room.
	const auto* Target = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Target) { return; }
	const float Distance = FVector::Dist2D(Spawn, Target->GetActorLocation());
	constexpr float Width = 76.f;
	const float Spread = FMath::Min(12.f, FMath::RadiansToDegrees(FMath::Atan2(Width, Distance)));
	for (float Sign : {-1.f, 1.f})
	{
		const FVector Ray = Direction.RotateAngleAxis(Sign * Spread, FVector::UpVector);
		if (auto* Side = Pool->AcquireProjectile(Attack->GetProjectileClass(), FTransform(Ray.Rotation(), Spawn), &Enemy, &Enemy))
		{
			Side->InitializeFromDefinition(RallyDefinition, nullptr, false);
			Side->SetProjectileSpeed(Speed, Ray);
		}
	}
}

void URLChamberPracticeComponent::UpdateWarning(ARLProjectile& Shot, const FVector& Direction, float Length)
{
	// Use the shot's own mesh and material so the guide follows the BP's energy color.
	auto* Visual = Shot.GetVisualMesh();
	if (!Visual || !Visual->GetStaticMesh()) { return; }
	if (!Warning)
	{
		Warning = NewObject<UStaticMeshComponent>(GetOwner());
		Warning->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Warning->SetGenerateOverlapEvents(false);
		Warning->SetCastShadow(false);
		Warning->SetCanEverAffectNavigation(false);
		Warning->RegisterComponent();
	}
	if (!Warning->IsVisible() || !Warning->GetStaticMesh())
	{
		Warning->SetStaticMesh(Visual->GetStaticMesh());
		Shot.GetVisualComponent()->ApplySpecialColor(RallyViolet, bWarningEmphasized ? 14.f : 5.f);
		Warning->SetMaterial(0, Visual->GetMaterial(0));
		Warning->SetVisibility(true);
	}
	const FVector Size = Visual->GetStaticMesh()->GetBounds().BoxExtent * 2.;
	const float Width = bWarningEmphasized ? 9.f : 4.f;
	Warning->SetWorldLocationAndRotation(Shot.GetActorLocation() + Direction * (Length * 0.5f), Direction.Rotation());
	Warning->SetWorldScale3D(FVector(Length, Width, Width) / Size.ComponentMax(FVector(1.)));
}

void URLChamberPracticeComponent::PrepareRallyShot(ARLEnemyCharacter& Enemy, APawn& Player, double Now)
{
	NextActionTime = Now + PracticeRallyRetryDelay;
	const FVector Direction = (Player.GetActorLocation() - Enemy.GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return; }
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool) { return; }
	const FVector Spawn = Enemy.GetActorLocation() + Direction * (Enemy.GetSimpleCollisionRadius() + 28.0f);
	const auto* Attack = Enemy.FindComponentByClass<URLEnemyAttackComponent>();
	auto* Shot = Pool->AcquireProjectile(Attack->GetProjectileClass(), FTransform(Direction.Rotation(), Spawn), &Enemy, &Enemy);
	if (!Shot) { return; }
	Shot->InitializeFromDefinition(RallyDefinition, &Player, false);
	Shot->MarkBossRallyShot();
	Shot->HoldForBossReturn();
	Shot->SetParryEnabled(false);
	RallyShot = Shot;
	RallyShotSerial = Shot->GetLaunchSerial();
	RallyPhase = ERallyPhase::Charging;
	NextActionTime = Now + FMath::FRandRange(.30f, .48f);
	Enemy.AttackComponent->PrepareShot(NextActionTime - Now);
}

void URLChamberPracticeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed)
	{
		if (auto* Effect = Focus.Get())
		{
			if (!bBarrierLocked && GetOwner()->FindComponentByClass<URLHealthComponent>()->IsDead()) { Effect->ReleaseAfter(1.5f); }
			else { Effect->DestroyComponent(); }
		}
		if (Role == ERole::Rally)
		{
			CastChecked<ARLEnemyCharacter>(GetOwner())->GetMesh()->SetRelativeScale3D(OriginalMeshScale);
		}
		if (OriginalMaxHealth > 0.f)
		{
			GetOwner()->FindComponentByClass<URLHealthComponent>()->SetMaxHealth(OriginalMaxHealth);
		}
		if (auto* Shot = GetLiveShot()) { Shot->ReturnToPool(); }
	}
	if (Role != ERole::Rally) { CleanupPair(); }
	HideReturnLane();
	if (ReturnGuide) { ReturnGuide->DestroyComponent(); }
	if (Warning) { Warning->DestroyComponent(); }
	if (Marker) { Marker->DestroyComponent(); }
	Super::EndPlay(Reason);
}
