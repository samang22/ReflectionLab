#include "Enemies/Components/RLChamberPracticeComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/TextRenderComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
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
	constexpr float RallySpeed = 725.0f;
	constexpr double PracticeInitialDelay = 0.55;
	constexpr double ChargeDelay = 0.35;
	constexpr double ReturnDelay = 0.20;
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

bool URLChamberPracticeComponent::StartRally(ARLEnemyCharacter& Enemy, URLProjectileDefinitionDataAsset* Definition)
{
	const auto* Attack = Enemy.FindComponentByClass<URLEnemyAttackComponent>();
	if (!Enemy.IsPoolActive() || !Enemy.GetWorld() || !Attack || !Attack->GetProjectileClass() || !Definition ||
		Definition->Behavior != ERLProjectileBehavior::Normal || Enemy.FindComponentByClass<URLChamberPracticeComponent>())
	{
		return false;
	}
	auto* Practice = Attach(Enemy, ERole::Rally);
	Practice->RallyDefinition = Definition;
	Practice->bBarrierLocked = true;
	Practice->NextActionTime = Enemy.GetWorld()->GetTimeSeconds() + PracticeInitialDelay;
	Enemy.SetTutorialCombatControlled(true);
	Enemy.SetRequiresBatHit(true);
	Enemy.SetShieldEmitter(true);
	Enemy.FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(RallyViolet);
	Practice->SetComponentTickEnabled(true);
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
		Shot->WasLaunchedBy(GetOwner()) ? Shot : nullptr;
}

bool URLChamberPracticeComponent::HandleProjectile(ARLProjectile& Projectile)
{
	const auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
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
	if (RallyPhase == ERallyPhase::HeldReturn) { return true; }
	if (RallyPhase == ERallyPhase::Outgoing)
	{
		OpenBarrier(Projectile.GetVelocity());
		Projectile.ReturnToPool();
		return true;
	}

	RallyPhase = ERallyPhase::HeldReturn;
	NextActionTime = GetWorld()->GetTimeSeconds() + ReturnDelay;
	Projectile.HoldForBossReturn();
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(CrossGold);
	return true;
}

void URLChamberPracticeComponent::OpenBarrier(const FVector& Incoming)
{
	bBarrierLocked = false;
	SetComponentTickEnabled(false);
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->BreakBarrier(Incoming);
	UpdateMarker(GetProjectileIcon(), OpenCyan);
	UE_LOG(LogTemp, Display, TEXT("[ChamberPractice] %s opened the practice barrier on %s."),
		Role == ERole::Rally ? TEXT("Rally") : TEXT("Cross return"), *Enemy->GetName());
}

void URLChamberPracticeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Enemy->IsPoolActive() || Enemy->IsSpawning() || !Player) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextActionTime) { UpdateRally(*Enemy, *Player, Now); }
}

void URLChamberPracticeComponent::UpdateRally(ARLEnemyCharacter& Enemy, APawn& Player, double Now)
{
	if (RallyPhase == ERallyPhase::Ready)
	{
		PrepareRallyShot(Enemy, Player, Now);
		return;
	}
	auto* Shot = GetLiveShot();
	if (!Shot)
	{
		RallyPhase = ERallyPhase::Ready;
		NextActionTime = Now + PracticeRallyRetryDelay;
		Enemy.FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(RallyViolet);
		return;
	}
	if (RallyPhase == ERallyPhase::Charging || RallyPhase == ERallyPhase::HeldReturn)
	{
		const FVector Direction = (Player.GetActorLocation() - Shot->GetActorLocation()).GetSafeNormal2D();
		if (Direction.IsNearlyZero()) { Shot->ReturnToPool(); return; }
		if (RallyPhase == ERallyPhase::Charging)
		{
			RallyPhase = ERallyPhase::Incoming;
			Shot->ReleaseBossRallyShot(Direction, RallySpeed);
		}
		else
		{
			RallyPhase = ERallyPhase::Outgoing;
			if (!Shot->ReturnFromBossRally(Enemy, Direction, RallySpeed)) { Shot->ReturnToPool(); return; }
		}
		Enemy.FindComponentByClass<URLEnemyAttackComponent>()->PlayLaunchSound(RallyDefinition, Shot->GetActorLocation());
	}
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
		if (auto* Shot = GetLiveShot()) { Shot->ReturnToPool(); }
	}
	if (Marker) { Marker->DestroyComponent(); }
	Super::EndPlay(Reason);
}
