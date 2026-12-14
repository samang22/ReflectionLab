#include "Enemies/RLDirectionalShieldBoss.h"

#include "Combat/RLProjectile.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/RLHealthComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Enemies/Components/RLMirrorBossPresentationComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"

ARLDirectionalShieldBoss::ARLDirectionalShieldBoss()
{
	HoverPresentation = CreateDefaultSubobject<URLMirrorBossPresentationComponent>(TEXT("HoverPresentation"));
	StaggerPresentation = CreateDefaultSubobject<URLExplosiveBossPresentationComponent>(TEXT("MirrorStaggerPresentation"));
	EnemyMovementComponent->EnableStrafeBetweenBursts();
	FrontalShield = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrontalShield"));
	FrontalShield->SetupAttachment(GetRootComponent());
	FrontalShield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FrontalShield->SetCanEverAffectNavigation(false);
	FrontalShield->SetCastShadow(false);
	FrontalShield->SetReceivesDecals(false);
	FrontalShield->bDisallowNanite = true;
	FrontalShield->SetRelativeLocation(FVector(66, 0, 20));
	FrontalShield->SetRelativeScale3D(FVector(0.14, 1.65, 1.15));
	auto CreatePart = [this](FName Name, USceneComponent* Parent)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetReceivesDecals(false);
		Part->bDisallowNanite = true;
		return Part;
	};
	HoverHull = CreatePart(TEXT("HoverHull"), GetRootComponent());
	HoverRotor = CreatePart(TEXT("HoverRotor"), HoverHull);
	HoverLift = CreatePart(TEXT("HoverLift"), HoverHull);
	HoverIris = CreatePart(TEXT("HoverIris"), HoverHull);
	HoverFrame = CreatePart(TEXT("HoverFrame"), FrontalShield);
	HoverRams = CreatePart(TEXT("HoverRams"), GetRootComponent());
	SweepPreview = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SweepPreview"));
	SweepPreview->SetupAttachment(GetRootComponent());
	SweepPreview->SetAbsolute(true, true, true);
	SweepPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SweepPreview->SetCanEverAffectNavigation(false);
	SweepPreview->SetCastShadow(false);
	SweepPreview->SetVisibility(false);
	ShieldCharge = CreateDefaultSubobject<URLBossChargeComponent>(TEXT("ShieldCharge"));
	ShieldChargeWarning = CreateDefaultSubobject<UDecalComponent>(TEXT("ShieldChargeWarning"));
	ShieldChargeWarning->SetupAttachment(GetRootComponent());
	ShieldChargeWarning->SetAbsolute(true, true, true);
	ShieldChargeWarning->SetVisibility(false);
}

void ARLDirectionalShieldBoss::BeginPlay()
{
	Super::BeginPlay();
	if (HoverHull->GetStaticMesh())
	{
		HoverPresentation->InitializeMaterials(*HoverIris, *HoverLift);
	}
	// Apply the channel at runtime so existing Blueprint defaults migrate too.
	FrontalShield->SetCollisionObjectType(URLEnemyShieldComponent::CollisionChannel);
	FrontalShield->SetCollisionResponseToAllChannels(ECR_Ignore);
	FrontalShield->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	FrontalShield->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ShieldCharge->InitializeShieldCharge(ShieldChargeWarning);
}

void ARLDirectionalShieldBoss::ConfigureChamberStrafe(const FVector& RoomCenter)
{
	// Always start from the Blueprint width, including on pooled retries.
	FVector ShieldScale = FrontalShield->GetRelativeScale3D();
	ShieldScale.Y = GetClass()->GetDefaultObject<ARLDirectionalShieldBoss>()->FrontalShield->GetRelativeScale3D().Y * 0.8;
	FrontalShield->SetRelativeScale3D(ShieldScale);
	EnemyMovementComponent->ConfigureSweepingStrafe(RoomCenter, SweepPreview);
	HoverPresentation->ResetMotion();
	UpdateHoverPresentation(0.f, false);
	PatternIndex = 0;
	AttackComponent->OnAlternateAttack.BindUObject(this, &ThisClass::TryAlternateAttack);
	AttackComponent->SetChamberBurst(3, 0.18f);
	AttackComponent->SetOpeningShotDelay(0.15f);
}

FTransform ARLDirectionalShieldBoss::GetShieldShotTransform(float ProjectileRadius) const
{
	const FVector Forward = FrontalShield->GetForwardVector().GetSafeNormal2D();
	const FBox LocalBounds = FrontalShield->CalcLocalBounds().GetBox();
	FVector Face = LocalBounds.GetCenter();
	Face.X = LocalBounds.Max.X;
	const FVector Origin = FrontalShield->GetComponentTransform().TransformPosition(Face);
	return FTransform(Forward.Rotation(), Origin + Forward * (ProjectileRadius + 2.0f));
}

bool ARLDirectionalShieldBoss::IsFrontalShield(const UPrimitiveComponent* Surface) const
{
	return Surface && Surface == FrontalShield.Get();
}

float ARLDirectionalShieldBoss::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	const auto* Shot = Cast<ARLProjectile>(DamageCauser);
	const int32 Banks = Shot ? Shot->GetPlayerRicochets() : 0;
	if (Shot && OnBankHit.IsBound())
	{
		// Replace the generic +10% per bounce on this target only. Keep parry bonuses.
		DamageAmount *= (Banks == 0 ? 0.25f : Banks == 1 ? 1.f : 1.5f) / Shot->GetMirrorGrowthMultiplier();
	}
	if (bStaggered)
	{
		if (!FMath::IsFinite(DamageAmount)) { return 0.f; }
		DamageAmount = FMath::Min(DamageAmount, HealthComponent->GetCurrentHealth() - StaggerEndHealth);
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

bool ARLDirectionalShieldBoss::TryAbsorbReflectedProjectile(const FVector& Incoming, const ARLProjectile* Shot)
{
	if (!IsShieldEmitterActive()) { return false; }
	// The chamber removes this barrier only on full stagger. Even the triggering bank is absorbed.
	const int32 Banks = Shot && Shot->IsReflected() ? Shot->GetPlayerRicochets() : 0;
	if (Banks == 1 || Banks == 2) { OnBankHit.ExecuteIfBound(); }
	return true;
}

float ARLDirectionalShieldBoss::TakeBatHit(float DamageAmount, APawn* Attacker)
{
	if (!bStaggered) { return Super::TakeBatHit(DamageAmount, Attacker); }
	const float Remaining = HealthComponent->GetCurrentHealth() - StaggerEndHealth;
	if (Remaining <= 0.f || !FMath::IsFinite(DamageAmount)) { return 0.f; }
	return Super::TakeBatHit(FMath::Min(DamageAmount * 1.5f, Remaining), Attacker);
}

void ARLDirectionalShieldBoss::ApplyCombatDamage(float DamageAmount)
{
	Super::ApplyCombatDamage(DamageAmount);
	// Melee and ricochets share the same per-stagger damage limit.
	if (bStaggered && IsPoolActive() && !HealthComponent->IsDead() &&
		HealthComponent->GetCurrentHealth() <= StaggerEndHealth + KINDA_SMALL_NUMBER)
	{
		FinishShieldRecovery();
	}
}

void ARLDirectionalShieldBoss::ReleaseMirror(ARLProjectileMirrorWall& Wall)
{
	Wall.SetPossession(nullptr);
	if (!IsShieldDisabled())
	{
		const FVector Normal = FrontalShield->GetForwardVector();
		FHitResult Impact;
		Impact.Location = Impact.ImpactPoint = FrontalShield->GetComponentLocation();
		Impact.ImpactNormal = Normal;
		Wall.PlayRicochetFeedback(Impact, -Normal);
	}
	Wall.PlayCapturePulse(DeathEffectShardMesh, DeathEffectShardMaterial, 900.f);
}

void ARLDirectionalShieldBoss::FacePlayer()
{
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		const FVector Aim = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (!Aim.IsNearlyZero()) { SetActorRotation(Aim.Rotation()); }
	}
}

void ARLDirectionalShieldBoss::FireAfterCharge()
{
	if (!IsPoolActive() || IsShieldDisabled() || !OnBankHit.IsBound()) { return; }
	FacePlayer();
	AttackComponent->Fire();
}

void ARLDirectionalShieldBoss::BeginCaptureCounter()
{
	ShieldCharge->Cancel();
	EnemyMovementComponent->CancelShieldReturn();
	SetTutorialCombatControlled(true);
	SetTutorialMovementLocked(true);
	EnemyMovementComponent->SetFacingLocked(true);
	// Never shorten the exposed window if a bank lands during a wall crash.
	CounterDelay = IsShieldDisabled() ? 0.f : 0.25f;
	bCounterBurst = true;
}

void ARLDirectionalShieldBoss::DisableShield(float Duration, bool bFullStagger)
{
	CounterDelay = 0.f;
	bCounterBurst = false;
	ShieldCharge->Cancel();
	SetTutorialCombatControlled(true);
	SetTutorialMovementLocked(true);
	EnemyMovementComponent->SetFacingLocked(true);
	FrontalShield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FrontalShield->SetVisibility(false, true);
	HoverRams->SetVisibility(false);
	RecoveryRemaining = FMath::Max(RecoveryRemaining, Duration);
	if (bFullStagger && !bStaggered)
	{
		SetShieldEmitter(false);
		bStaggered = true;
		StaggerEndHealth = HealthComponent->GetCurrentHealth() - HealthComponent->GetMaxHealth() * 0.25f;
		// A brief wall crash only exposes the boss. Reserve stars for the two-bank reward.
		StaggerPresentation->StartStagger();
	}
	UE_LOG(LogTemp, Display, TEXT("[R02Shield] begin=%s duration=%.2f hp=%.2f"),
		bStaggered ? TEXT("Stagger") : TEXT("WallCrash"), RecoveryRemaining, HealthComponent->GetCurrentHealth());
}

void ARLDirectionalShieldBoss::UpdateShieldRecovery(float DeltaSeconds)
{
	if (IsReformingBarrier())
	{
		ReformRemaining = FMath::Max(0.f, ReformRemaining - DeltaSeconds);
		ShieldComponent->ShowFormingShield(1.f - ReformRemaining / ReformDuration);
		if (!IsReformingBarrier())
		{
			SetShieldEmitter(true);
			SetTutorialInvulnerable(false);
			ResumeMirrorAttacks();
		}
		return;
	}
	if (CounterDelay > 0.f)
	{
		CounterDelay = FMath::Max(0.f, CounterDelay - DeltaSeconds);
		if (CounterDelay > 0.f) { return; }
		ResumeMirrorAttacks();
		return;
	}
	if (!IsShieldDisabled()) { return; }
	RecoveryRemaining -= DeltaSeconds;
	if (!IsShieldDisabled()) { FinishShieldRecovery(); }
}

void ARLDirectionalShieldBoss::FinishShieldRecovery()
{
	const bool bWallCrash = !bStaggered;
	UE_LOG(LogTemp, Display, TEXT("[R02Shield] end=%s reason=%s remaining=%.2f hp=%.2f"),
		bWallCrash ? TEXT("WallCrash") : TEXT("Stagger"),
		RecoveryRemaining > 0.f ? TEXT("DamageLimit") : TEXT("Timeout"),
		FMath::Max(0.f, RecoveryRemaining), HealthComponent->GetCurrentHealth());
	RecoveryRemaining = 0.f;
	StaggerPresentation->StopStagger();
	bStaggered = false;
	StaggerEndHealth = 0.f;
	if (!bWallCrash)
	{
		ReformRemaining = ReformDuration;
		SetTutorialInvulnerable(true);
		ShieldComponent->ShowFormingShield(0.f);
		return;
	}
	ResumeMirrorAttacks();
	if (!bCounterBurst) { FireAfterCharge(); }
}

void ARLDirectionalShieldBoss::ResumeMirrorAttacks()
{
	FrontalShield->SetVisibility(true, true);
	HoverRams->SetVisibility(true);
	FrontalShield->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	if (bCounterBurst) { FacePlayer(); }
	EnemyMovementComponent->SetFacingLocked(false);
	SetTutorialMovementLocked(false);
	AttackComponent->SetOpeningShotDelay(bCounterBurst ? 0.01f : 0.25f);
	SetTutorialCombatControlled(false);
}

// Driven by the existing mirror encounter update. Never move the capsule or shot origin.
void ARLDirectionalShieldBoss::UpdateHoverPresentation(float DeltaTime, bool bOccupied)
{
	const FRLMirrorHoverPose Pose{ ReformRemaining / ReformDuration, CounterDelay, bStaggered, bOccupied,
		ShieldCharge->IsPreparingCharge(), ShieldCharge->IsCharging() };
	HoverPresentation->Update(DeltaTime, Pose, *HoverHull, *HoverRams, *HoverRotor, *HoverIris);
}

void ARLDirectionalShieldBoss::StopMirrorFight()
{
	CounterDelay = 0.f;
	bCounterBurst = false;
	if (IsReformingBarrier())
	{
		ReformRemaining = 0.f;
		SetTutorialInvulnerable(false);
		SetShieldEmitter(false);
	}
	OnBankHit.Unbind();
	ShieldCharge->Cancel();
	StaggerPresentation->StopStagger();
	RecoveryRemaining = 0.f;
	bStaggered = false;
	StaggerEndHealth = 0.f;
	FrontalShield->SetVisibility(true, true);
	HoverRams->SetVisibility(true);
	FrontalShield->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	EnemyMovementComponent->SetFacingLocked(false);
}

bool ARLDirectionalShieldBoss::TryAlternateAttack()
{
	if (bCounterBurst)
	{
		bCounterBurst = false;
		FacePlayer();
		return false;
	}
	const int32 AttackIndex = PatternIndex;
	PatternIndex = (PatternIndex + 1) % 4;
	if (AttackIndex == 1) { AttackComponent->FireStandaloneRing(); } // Continue into the standard three shots.
	if (AttackIndex == 3) { return ShieldCharge->StartShieldCharge(); }
	return false;
}

bool ARLDirectionalShieldBoss::IsFacingIncoming(const FVector& TowardSource) const
{
	const FVector Direction = TowardSource.GetSafeNormal2D();
	const float Boundary = FMath::Cos(FMath::DegreesToRadians(ShieldHalfAngle));
	return FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), Direction) >= Boundary;
}

bool ARLDirectionalShieldBoss::CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const
{
	if (MeleeAttacker)
	{
		const FVector TowardSource = MeleeAttacker->GetActorLocation() - GetActorLocation();
		return !TowardSource.GetSafeNormal2D().IsNearlyZero() && (IsShieldDisabled() || !IsFacingIncoming(TowardSource));
	}
	return Projectile && Projectile->IsReflected() && !Projectile->IsExplosive() &&
		!Projectile->GetSpecialComponent()->ExplodesOnEnemyImpact();
}
