#include "Enemies/Components/RLChamberPracticeComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "EngineUtils.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Player/Components/RLHealthComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/TextRenderComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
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
	const FLinearColor CrossGold(1.0f, 0.62f, 0.06f);
	const FLinearColor CrossViolet(0.50f, 0.14f, 1.0f);
	const FLinearColor OpenCyan(0.12f, 0.85f, 1.0f);
	constexpr float RallySpeed = 750.f;
	constexpr float CounterSpeed = RallySpeed * 1.4f;
	constexpr double BreakWarningSeconds = 0.5;
	struct FPracticeBeat
	{
		double Delay;
		float Speed;
		bool bSplit;
		bool bDelayed;
	};
	constexpr FPracticeBeat Beats[] = {
		{0.25, CounterSpeed, false, false},
		{0.20, 1470.f, false, false},
		{0.65, 1680.f, false, true},
		{0.35, 1470.f, true, false}
	};
	constexpr double WarningEmphasisSeconds = 0.2;
	constexpr double PracticeInitialDelay = 0.55;
	constexpr double ChargeDelay = 0.35;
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
	URLProjectileDefinitionDataAsset* Definition, bool bAdvanced)
{
	// Two strafers, two rear flankers, then ordinary shooters. Only the leader duels.
	if (Enemies.IsEmpty() || !Enemies[0] || !StartRally(*Enemies[0], Definition, bAdvanced)) { return false; }
	auto* Practice = Enemies[0]->FindComponentByClass<URLChamberPracticeComponent>();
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

bool URLChamberPracticeComponent::StartCrossReturn(ARLEnemyCharacter& Receiver, ARLEnemyCharacter& Source)
{
	const auto* Attack = Source.FindComponentByClass<URLEnemyAttackComponent>();
	if (&Receiver == &Source || !Receiver.IsPoolActive() || !Source.IsPoolActive() || !Attack || !Attack->GetProjectileClass() ||
		Receiver.FindComponentByClass<URLChamberPracticeComponent>() || Source.FindComponentByClass<URLChamberPracticeComponent>())
	{
		return false;
	}
	auto* SourcePractice = Attach(Source, ERole::CrossSource);
	SourcePractice->UpdateMarker(SourcePractice->GetProjectileIcon(), CrossGold);
	Source.SetTutorialInvulnerable(true);
	Source.SetShieldEmitter(true);
	Source.FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(CrossGold);

	auto* ReceiverPractice = Attach(Receiver, ERole::CrossReceiver);
	ReceiverPractice->CrossSource = &Source;
	ReceiverPractice->CrossSourceSerial = Source.GetPoolActivationSerial();
	ReceiverPractice->bBarrierLocked = true;
	ReceiverPractice->UpdateMarker(ReceiverPractice->GetProjectileIcon(), CrossViolet);
	Receiver.SetShieldEmitter(true);
	Receiver.FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(CrossGold);
	return true;
}

void URLChamberPracticeComponent::OnDefeated()
{
	if (Role != ERole::Rally || bBarrierLocked || bSuccessor) { return; }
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
		auto* Pulse = NewObject<URLRallyFocusComponent>(Player);
		Pulse->RegisterComponent();
		Pulse->Transfer(*CastChecked<ARLEnemyCharacter>(GetOwner()), Survivors, RallyDefinition);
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
		Next->bSuccessor = true;
		// Leave the entire transfer volley clear before the successor starts a duel.
		Next->NextActionTime += URLRallyFocusComponent::TransferCharge +
			FMath::Max(0, Survivors.Num() - 2) * URLEnemyAttackComponent::FEscortCounters::ShotGap;
	}
	const auto Group = MakeShared<URLEnemyAttackComponent::FEscortCounters>();
	Group->Limit = bAdvancedRally ? 3 : 2;
	for (const auto& Weak : Survivors)
	{
		auto* Enemy = Weak.Get();
		if (Next && Enemy == Candidate) { continue; }
		if (Next) { Next->Escorts.Add(FEscort{Enemy, Enemy->GetPoolActivationSerial()}); }
		auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
		Attack->EnableOvercharge(Group->Shooters++, Group);
		if (!Player) { Attack->ShowOvercharge(); }
	}
}

bool URLChamberPracticeComponent::GetProjectileTint(FLinearColor& OutTint) const
{
	if (Role == ERole::Rally) { return false; }
	OutTint = Role == ERole::CrossSource ? CrossGold : CrossViolet;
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
	TArray<TWeakObjectPtr<ARLEnemyCharacter>> Active;
	for (const auto& Entry : Escorts)
	{
		auto* Enemy = Entry.Enemy.Get();
		if (!Enemy || !Enemy->IsPoolActive() || Enemy->GetPoolActivationSerial() != Entry.Serial) { continue; }
		// Each ownership change clears movement ignores. Keep the duel lane clear on every return.
		Shot.GetCollisionSphere()->IgnoreActorWhenMoving(Enemy, true);
		if (!bInDuel) { Active.Add(Enemy); }
	}
	if (bInDuel) { return; }
	bInDuel = true;
	if (Focus.IsValid()) { Focus->DestroyComponent(); }
	auto* Effect = NewObject<URLRallyFocusComponent>(&Player);
	Focus = Effect;
	Effect->RegisterComponent();
	Effect->Start(*CastChecked<ARLEnemyCharacter>(GetOwner()), Active, RallyDefinition);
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
		if (*It != &Shot && It->IsPoolActive() && !It->IsReflected() && IsEscort(It->GetOwner())) { It->ReturnToPool(); }
	}
	for (TActorIterator<ARLExpandingRingAttack> It(GetWorld()); It; ++It)
	{
		if (It->IsPoolActive() && IsEscort(It->GetOwner())) { It->ReturnToPool(); }
	}
}

bool URLChamberPracticeComponent::HandleProjectile(ARLProjectile& Projectile)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!bBarrierLocked || !Projectile.IsReflected() || !Enemy->IsPoolActive() || Enemy->IsSpawning()) { return false; }

	if (Role == ERole::CrossReceiver)
	{
		auto* Source = CrossSource.Get();
		const auto* Definition = Projectile.GetProjectileDefinition();
		if (!Source || Source->GetPoolActivationSerial() != CrossSourceSerial || !Projectile.WasLaunchedBy(Source) ||
			!Definition || Definition->Behavior != ERLProjectileBehavior::Normal || Projectile.IsGuardProjectile())
		{
			return false;
		}
		OpenBarrier(Projectile.GetVelocity());
		Source->SetTutorialInvulnerable(false);
		Projectile.ReturnToPool();
		return true;
	}

	if (&Projectile != GetLiveShot()) { return false; }
	if (RallyPhase != ERallyPhase::Incoming) { return true; }
	const int32 CounterCount = UE_ARRAY_COUNT(Beats);
	if (++Returns > CounterCount + (bSuccessor ? 1 : 0))
	{
		bInDuel = false;
		if (Focus.IsValid()) { Focus->ReleaseAfter(3.f, true); }
		OpenBarrier(Projectile.GetVelocity());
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
	double Delay = Beat.bDelayed ? FMath::FRandRange(.55f, .85f) : Beat.Delay;
	const bool bSidestep = bAdvancedRally && (bSuccessor || Returns % 2 == 0);
	const auto* Target = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Offset = Target ? Target->GetActorLocation() - Enemy->GetActorLocation() : FVector::ZeroVector;
	const FVector Forward = Offset.GetSafeNormal2D();
	const double Duration = bSidestep ? .36 : FMath::Min(.24, Delay);
	if (bSidestep)
	{
		const int32 Pair = bSuccessor ? Returns - 1 : Returns / 2 - 1;
		StepVelocity = FVector::CrossProduct(FVector::UpVector, Forward) * ((Pair % 2 ? -1. : 1.) * (bSuccessor ? 600. : 500.) / Duration);
		Delay = FMath::Max(Delay, Duration + .15);
	}
	else
	{
		StepVelocity = Forward * (FMath::Clamp(Offset.Size2D() - 780., 0., 190.) / Duration);
	}
	StepEnd = Now + Duration;
	NextActionTime = Now + Delay;
	const float Progress = static_cast<float>(Returns - 1) / (CounterCount - 1 + (bSuccessor ? 1 : 0));
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(
		FMath::Lerp(FLinearColor(1.f, 0.04f, 0.45f), FLinearColor(1.f, 0.15f, 0.01f), Progress));
	return true;
}

void URLChamberPracticeComponent::OpenBarrier(const FVector& Incoming)
{
	bBarrierLocked = false;
	SetComponentTickEnabled(false);
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->BreakBarrier(Incoming);
	if (Role == ERole::Rally)
	{
		Enemy->GetCharacterMovement()->StopMovementImmediately();
		if (auto* Ring = Enemy->PrepareScriptedRingAttack())
		{
			BreakRing = Ring;
			Ring->ShowWarning(0.f);
			NextActionTime = GetWorld()->GetTimeSeconds() + BreakWarningSeconds;
			SetComponentTickEnabled(true);
		}
	}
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
			const FVector Aim = Player.GetActorLocation() - Enemy.GetActorLocation();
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
	if (!bBarrierLocked)
	{
		auto* Ring = BreakRing.Get();
		if (Ring && Ring->IsPoolActive() && Ring->GetOwner() == Enemy)
		{
			if (Now < NextActionTime)
			{
				Ring->ShowWarning(1.f - (NextActionTime - Now) / BreakWarningSeconds);
				return;
			}
			if (!Ring->StartAttack()) { Ring->ReturnToPool(); }
		}
		BreakRing.Reset();
		SetComponentTickEnabled(false);
		return;
	}
	if (Role == ERole::Rally) { AdvanceFormation(*Enemy, *Player, DeltaTime, Now); }
	if (RallyPhase == ERallyPhase::HeldReturn)
	{
		if (auto* Shot = GetLiveShot())
		{
			const FVector ToPlayer = Player->GetActorLocation() - Shot->GetActorLocation();
			const auto& Beat = Beats[CounterStage - 1];
			if (Beat.bDelayed && !bWarningEmphasized && NextActionTime - Now <= WarningEmphasisSeconds)
			{
				bWarningEmphasized = true;
				if (Warning) { Warning->SetVisibility(false); }
			}
			if (Beat.bDelayed) { UpdateWarning(*Shot, ToPlayer.GetSafeNormal2D(), ToPlayer.Size2D()); }
		}
		else if (Warning) { Warning->SetVisibility(false); }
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
	if (!Shot)
	{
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
		const FVector Offset = Player.GetActorLocation() - Shot->GetActorLocation();
		const FVector Direction = Offset.GetSafeNormal2D();
		if (Direction.IsNearlyZero()) { Shot->ReturnToPool(); return; }
		if (RallyPhase == ERallyPhase::Charging)
		{
			RallyPhase = ERallyPhase::Incoming;
			Shot->ReleaseBossRallyShot(Direction, RallySpeed);
		}
		else
		{
			RallyPhase = ERallyPhase::Incoming;
			const auto& Beat = Beats[CounterStage - 1];
			const float Speed = Beat.Speed;
			if (!Shot->ReturnFromBossRally(Enemy, Direction, Speed)) { Shot->ReturnToPool(); return; }
			if (bAdvancedRally && Beat.bSplit) { FireFlanks(Enemy, Shot->GetActorLocation(), Direction, Speed); }
		}
		Enemy.FindComponentByClass<URLEnemyAttackComponent>()->PlayLaunchSound(RallyDefinition, Shot->GetActorLocation());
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
	NextActionTime = Now + ChargeDelay;
}

void URLChamberPracticeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed)
	{
		if (auto* Ring = BreakRing.Get(); Ring && Ring->GetOwner() == GetOwner()) { Ring->ReturnToPool(); }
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
	if (Warning) { Warning->DestroyComponent(); }
	if (Marker) { Marker->DestroyComponent(); }
	Super::EndPlay(Reason);
}
