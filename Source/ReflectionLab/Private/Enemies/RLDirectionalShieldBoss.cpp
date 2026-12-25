#include "Enemies/RLDirectionalShieldBoss.h"
#include "Framework/RLCampaignVera.h"
#include "Framework/RLPlaytest.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectileFieldResponseComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Player/Components/RLHealthComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/RLPlayerCharacter.h"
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
		HoverPresentation->InitializeMaterials(*HoverHull, *HoverIris, *HoverLift);
		PlateMaterial = HoverFrame->CreateDynamicMaterialInstance(0);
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
	CancelShieldThrow();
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
	// Shots always originate at the chassis, even while the plate is airborne.
	const FTransform Socket = IsThrowingShield() ? ShieldHome * GetActorTransform() : FrontalShield->GetComponentTransform();
	const FVector Forward = Socket.GetUnitAxis(EAxis::X).GetSafeNormal2D();
	const FBox LocalBounds = FrontalShield->CalcLocalBounds().GetBox();
	FVector Face = LocalBounds.GetCenter();
	Face.X = LocalBounds.Max.X;
	const FVector Origin = Socket.TransformPosition(Face);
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
	if (Banks == 1 || Banks == 2)
	{
		const bool bDouble = Shot->GetFieldResponse()->HasAimedDoubleBank();
		OnBankHit.ExecuteIfBound(bDouble);
		if (bStaggered)
		{
			if (Banks == 2) { URLCampaignVera::Cue(this, TEXT("R02Double")); }
			FRLPlaytest::Event(this, bDouble ? TEXT("stagger_double_bank") : TEXT("stagger_bank"));
		}
	}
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
	const float Before = HealthComponent->GetCurrentHealth();
	if (bStaggered && DamageAmount > 0.f) { FRLPlaytest::Event(this, TEXT("stagger_damage"), FMath::Min(Before, DamageAmount)); }
	Super::ApplyCombatDamage(DamageAmount);
	if (IsPoolActive() && !HealthComponent->IsDead() && HealthComponent->GetCurrentHealth() < Before)
	{
		HoverPresentation->PlayDamageHit();
	}
	// Melee and ricochets share the same per-stagger damage limit.
	if (bStaggered && IsPoolActive() && !HealthComponent->IsDead() &&
		HealthComponent->GetCurrentHealth() <= StaggerEndHealth + KINDA_SMALL_NUMBER)
	{
		FinishShieldRecovery();
	}
}

void ARLDirectionalShieldBoss::PlayMirrorClaimSound() const
{
	if (MirrorClaimSound) { UGameplayStatics::PlaySound2D(this, MirrorClaimSound, 0.8f); }
}

void ARLDirectionalShieldBoss::ReleaseMirror(ARLProjectileMirrorWall& Wall)
{
	HoverPresentation->PlayMirrorRelease();
	if (Wall.GetPossessor() == this && MirrorReclaimSound)
	{
		UGameplayStatics::PlaySound2D(this, MirrorReclaimSound, 0.9f);
	}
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
	// A crash already owns the return movement and follow-up attack.
	if (IsShieldDisabled()) { return; }
	CancelShieldThrow();
	ShieldCharge->Cancel();
	EnemyMovementComponent->CancelShieldReturn();
	SetTutorialCombatControlled(true);
	SetTutorialMovementLocked(true);
	EnemyMovementComponent->SetFacingLocked(true);
	CounterDelay = 0.25f;
	bCounterBurst = true;
}

void ARLDirectionalShieldBoss::DisableShield(float Duration, bool bFullStagger)
{
	CancelShieldThrow();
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
		FRLPlaytest::Event(this, TEXT("stagger"));
		bStaggered = true;
		StaggerEndHealth = HealthComponent->GetCurrentHealth() - HealthComponent->GetMaxHealth() * 0.25f;
		// Only full stagger opens the barrier and displays stars.
		StaggerPresentation->StartStagger(HoverHull->GetStaticMesh() ? HoverHull.Get() : nullptr);
	}
	UE_LOG(LogTemp, Display, TEXT("[R02Shield] begin=%s duration=%.2f hp=%.2f"),
		bStaggered ? TEXT("Stagger") : TEXT("WallCrash"), RecoveryRemaining, HealthComponent->GetCurrentHealth());
}

void ARLDirectionalShieldBoss::UpdateShieldRecovery(float DeltaSeconds)
{
	if (IsThrowingShield()) { UpdateShieldThrow(DeltaSeconds); return; }
	if (IsReformingBarrier())
	{
		ReformRemaining = FMath::Max(0.f, ReformRemaining - DeltaSeconds);
		const float Progress = 1.f - ReformRemaining / ReformDuration;
		ShieldComponent->ShowFormingShield(Progress);
		if (auto* Ring = ReformRing.Get(); Ring && Ring->GetOwner() == this)
		{
			Ring->ShowWarning(Progress);
		}
		if (!IsReformingBarrier())
		{
			SetShieldEmitter(true);
			SetTutorialInvulnerable(false);
			auto* Ring = ReformRing.Get();
			ReformRing.Reset();
			bCounterBurst = true;
			if (Ring && Ring->GetOwner() == this && Ring->IsPoolActive())
			{
				Ring->StartAttackAtSpeed(1.6f);
				if (!IsPoolActive() || !OnMirrorCounter.IsBound()) { return; }
			}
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
		ReformRing = PrepareScriptedRingAttack();
		if (ReformRing.IsValid()) { ReformRing->ShowWarning(0.f); }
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
	if (auto* Ring = ReformRing.Get(); Ring && Ring->GetOwner() == this) { Ring->ReturnToPool(); }
	ReformRing.Reset();
	CancelShieldThrow();
	CounterDelay = 0.f;
	bCounterBurst = false;
	if (IsReformingBarrier())
	{
		ReformRemaining = 0.f;
		SetTutorialInvulnerable(false);
		SetShieldEmitter(false);
	}
	OnBankHit.Unbind();
	OnMirrorCounter.Unbind();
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

bool ARLDirectionalShieldBoss::BeginShieldThrow()
{
	const auto* Target = UGameplayStatics::GetPlayerPawn(this, 0);
	if (IsThrowingShield() || IsShieldDisabled() || ShieldCharge->IsActive() ||
		!FrontalShield->GetStaticMesh() || !Target) { return false; }

	FacePlayer();
	ShieldHome = FrontalShield->GetRelativeTransform();
	ThrowDirection = GetActorForwardVector().GetSafeNormal2D();
	ThrowPhase = EThrowPhase::Warning;
	SetPlateTint(FLinearColor(2.f, 0.42f, 0.06f));
	ThrowTime = 0.f;
	bThrowContact = false;
	bPlateParried = false;
	SetTutorialCombatControlled(true);
	SetTutorialMovementLocked(true);
	EnemyMovementComponent->SetFacingLocked(true);

	// Reuse the charge decal. Lock the line before launch so the player can roll across it.
	const FVector Start = FrontalShield->GetComponentLocation();
	FVector End = Start + ThrowDirection * 3400.f;
	FHitResult Wall;
	FCollisionQueryParams Query(NAME_None, false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Wall, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Query))
	{
		End = Wall.ImpactPoint;
	}
	FVector Center = (Start + End) * 0.5;
	Center.Z = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.;
	ShieldChargeWarning->SetWorldLocationAndRotation(Center, FRotator(-90., ThrowDirection.Rotation().Yaw, 0.));
	ShieldChargeWarning->DecalSize = FVector(64., FrontalShield->CalcLocalBounds().BoxExtent.Y *
		FMath::Abs(FrontalShield->GetComponentScale().Y), FVector::Dist2D(Start, End) * 0.5);
	ShieldChargeWarning->SetVisibility(true);
	// Keep the faster plate behind the second shot at the original target distance.
	const float Distance = FVector::Dist2D(Start, Target->GetActorLocation());
	ThrowWindup = FMath::Max(0.65f, LeadShotInterval + 0.30f +
		Distance * (1.f / LeadShotSpeed - 1.f / PlateLaunchSpeed));
	AttackComponent->FireControlledShot(LeadShotSpeed);
	return true;
}

void ARLDirectionalShieldBoss::CancelShieldThrow()
{
	if (!IsThrowingShield()) { return; }
	ThrowPhase = EThrowPhase::Idle;
	SetPlateTint(FLinearColor::White);
	ShieldChargeWarning->SetVisibility(false);
	FrontalShield->SetAbsolute(false, false, false);
	FrontalShield->SetRelativeTransform(ShieldHome);
}

void ARLDirectionalShieldBoss::SetPlateTint(const FLinearColor& Tint)
{
	if (PlateMaterial) { PlateMaterial->SetVectorParameterValue(TEXT("Tint"), Tint); }
}

bool ARLDirectionalShieldBoss::CanParryPlate() const
{
	return IsPoolActive() && !bThrowContact &&
		(ThrowPhase == EThrowPhase::Outbound || ThrowPhase == EThrowPhase::Rebound || ThrowPhase == EThrowPhase::Returning);
}

FVector ARLDirectionalShieldBoss::GetPlateLocation() const
{
	return FrontalShield->GetComponentLocation();
}

void ARLDirectionalShieldBoss::ParryPlate(const FVector& Direction, bool bHold)
{
	if (!CanParryPlate()) { return; }
	bPlateParried = true;
	ThrowDirection = Direction.GetSafeNormal2D();
	ThrowPhase = EThrowPhase::Held;
	SetPlateTint(FLinearColor(0.03f, 2.f, 2.5f));
	if (!bHold) { LaunchPlate(Direction, false); }
}

void ARLDirectionalShieldBoss::LaunchPlate(const FVector& Direction, bool bDiscard)
{
	if (!IsPlateHeld()) { return; }
	if (bDiscard)
	{
		CancelShieldThrow();
		ResumeMirrorAttacks();
		return;
	}
	if (!Direction.IsNearlyZero()) { ThrowDirection = Direction.GetSafeNormal2D(); }
	ThrowPhase = EThrowPhase::Reflected;
	PlateBanks = 0;
	ThrowTime = 0.f;
	FrontalShield->SetWorldRotation(ThrowDirection.Rotation());
}

// The reticle and flight share the same swept plate, including its full width at a glancing hit.
ARLDirectionalShieldBoss::EPlateHit ARLDirectionalShieldBoss::TracePlate(
	const FVector& Start, const FVector& Direction, float Distance, FHitResult& Hit) const
{
	const FVector Extent = FrontalShield->CalcLocalBounds().BoxExtent * FrontalShield->GetComponentScale().GetAbs();
	const FVector End = Start + Direction * Distance;
	const bool bWall = GetWorld()->SweepSingleByObjectType(Hit, Start, End, Direction.Rotation().Quaternion(),
		FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(Extent.X, Extent.Y, 8.)),
		FCollisionQueryParams(NAME_None, false, this));
	const FVector ToBody = ShieldCollision->GetComponentLocation() - Start;
	const double Along = ToBody.Dot(Direction);
	const double Across = FMath::Max(0., FMath::Abs(ToBody.Dot(FVector::CrossProduct(FVector::UpVector, Direction))) - Extent.Y);
	const double Radius = ShieldCollision->GetScaledSphereRadius();
	if (Across <= Radius)
	{
		const double Reach = Extent.X + FMath::Sqrt(Radius * Radius - Across * Across);
		const double Entry = FMath::Max(0., Along - Reach);
		if (Along >= -Reach && Entry <= (bWall ? Hit.Distance : Distance))
		{
			Hit.Location = Start + Direction * Entry;
			return EPlateHit::Body;
		}
	}
	if (!bWall) { Hit.Location = End; return EPlateHit::None; }
	auto* Wall = Cast<ARLProjectileMirrorWall>(Hit.GetActor());
	if (!Wall || Hit.bStartPenetrating || !Wall->ActorHasTag(TEXT("DeployableMirror"))) { return EPlateHit::Solid; }
	return Wall->GetPossessor() ? EPlateHit::Hostile : EPlateHit::Neutral;
}

bool ARLDirectionalShieldBoss::PreviewPlate(const FVector& Direction, TArray<FVector>& Path) const
{
	Path.Reset();
	FVector From = GetPlateLocation();
	FVector Ray = Direction;
	Path.Add(From);
	for (int32 Leg = 0; Leg <= MaxPlateBanks; ++Leg)
	{
		FHitResult Hit;
		const EPlateHit Result = TracePlate(From, Ray, 5500.f, Hit);
		Path.Add(Hit.Location);
		if (Result != EPlateHit::Neutral) { return Result == EPlateHit::Body; }
		const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
		From = Hit.Location + Normal * 2.f;
		Ray = Ray.MirrorByVector(Normal);
	}
	return false;
}

void ARLDirectionalShieldBoss::UpdateReturnedPlate(float DeltaSeconds)
{
	ThrowTime += DeltaSeconds;
	FHitResult Hit;
	const EPlateHit Result = TracePlate(GetPlateLocation(), ThrowDirection, DeltaSeconds * 2300.f, Hit);
	FrontalShield->SetWorldLocation(Hit.Location);
	if (Result == EPlateHit::Body)
	{
		CancelShieldThrow();
		OnMirrorCounter.ExecuteIfBound();
		if (!IsShieldDisabled()) { ResumeMirrorAttacks(); }
		return;
	}
	if (Result == EPlateHit::Hostile || (Result == EPlateHit::Neutral && PlateBanks < MaxPlateBanks))
	{
		CastChecked<ARLProjectileMirrorWall>(Hit.GetActor())->PlayRicochetFeedback(Hit, ThrowDirection * 2300.f);
		const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
		ThrowDirection = ThrowDirection.MirrorByVector(Normal);
		FrontalShield->SetWorldLocationAndRotation(Hit.Location + Normal * 2.f, ThrowDirection.Rotation());
		++PlateBanks;
		ThrowPhase = EThrowPhase::Banked;
		if (Result == EPlateHit::Hostile)
		{
			SetPlateTint(FLinearColor(2.f, 0.06f, 0.02f));
			ThrowPhase = EThrowPhase::Rebound;
			ThrowTime = ThrowWindup + 0.45f;
		}
		return;
	}
	if (Result != EPlateHit::None || ThrowTime >= 4.f)
	{
		bThrowContact = true;
		ThrowPhase = EThrowPhase::Returning;
		ThrowTime = 3.f;
	}
}

void ARLDirectionalShieldBoss::UpdateShieldThrow(float DeltaSeconds)
{
	if (IsPlateHeld()) { return; }
	if (ThrowPhase == EThrowPhase::Reflected || ThrowPhase == EThrowPhase::Banked)
	{
		UpdateReturnedPlate(DeltaSeconds);
		return;
	}
	const float Windup = ThrowWindup;
	constexpr float FlightLimit = 2.2f;
	constexpr float LaunchSpeed = PlateLaunchSpeed;
	constexpr float RecallSpeed = 2300.f;
	const float PreviousTime = ThrowTime;
	ThrowTime += DeltaSeconds;
	if (ThrowPhase == EThrowPhase::Warning)
	{
		if (PreviousTime < LeadShotInterval && ThrowTime >= LeadShotInterval)
		{
			AttackComponent->FireControlledShot(LeadShotSpeed);
			if (ThrowPhase != EThrowPhase::Warning) { return; }
		}
		if (ThrowTime < Windup) { return; }
		ShieldChargeWarning->SetVisibility(false);
		const FTransform InitialPose = FrontalShield->GetComponentTransform();
		FrontalShield->SetAbsolute(true, true, false);
		FrontalShield->SetWorldLocationAndRotation(InitialPose.GetLocation(), InitialPose.GetRotation());
		ThrowPhase = EThrowPhase::Outbound;
		SetPlateTint(FLinearColor::White);
		DeltaSeconds = ThrowTime - Windup;
	}
	const FVector Start = FrontalShield->GetComponentLocation();
	const FVector Home = GetActorTransform().TransformPosition(ShieldHome.GetLocation());
	const FVector Extent = FrontalShield->CalcLocalBounds().BoxExtent * FrontalShield->GetComponentScale().GetAbs();
	if (ThrowTime >= Windup + FlightLimit) { ThrowPhase = EThrowPhase::Returning; }
	FVector End;
	const bool bReturning = ThrowPhase == EThrowPhase::Returning;
	if (bReturning)
	{
		End = FMath::VInterpConstantTo(Start, Home, DeltaSeconds, RecallSpeed);
		ThrowDirection = (Home - Start).GetSafeNormal2D();
	}
	else
	{
		End = Start + ThrowDirection * LaunchSpeed * DeltaSeconds;
		FHitResult Hit;
		FCollisionQueryParams Query(NAME_None, false, this);
		if (GetWorld()->SweepSingleByObjectType(Hit, Start, End, ThrowDirection.Rotation().Quaternion(),
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(Extent.X, Extent.Y, 8.)), Query))
		{
			End = Hit.Location;
			if (ThrowPhase == EThrowPhase::Outbound && Hit.GetActor() && Hit.GetActor()->IsA<ARLProjectileMirrorWall>() &&
				!Hit.bStartPenetrating)
			{
				ThrowDirection = ThrowDirection.MirrorByVector(Hit.ImpactNormal).GetSafeNormal2D();
				End += Hit.ImpactNormal * 2.;
				ThrowPhase = EThrowPhase::Rebound;
			}
			else { ThrowPhase = EThrowPhase::Returning; }
		}
	}
	FrontalShield->SetWorldLocationAndRotation(End, ThrowDirection.Rotation());
	if (!bThrowContact)
	{
		if (auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			// Sweep the full width through this frame. One hit or perfect dodge consumes the throw.
			const FVector Travel = (End - Start).GetSafeNormal2D();
			const FVector Offset = Player->GetActorLocation() - Start;
			const double Along = FVector::DotProduct(Offset, Travel);
			const double Across = FVector::DotProduct(Offset, FVector::CrossProduct(FVector::UpVector, Travel));
			const double Dx = Along - FMath::Clamp(Along, -Extent.X, FVector::Dist2D(Start, End) + Extent.X);
			const double Dy = FMath::Max(0., FMath::Abs(Across) - Extent.Y);
			if (!Travel.IsNearlyZero() && Dx * Dx + Dy * Dy <= FMath::Square(Player->GetCapsuleComponent()->GetScaledCapsuleRadius()))
			{
				bThrowContact = true;
				if (!Player->TryRewardPerfectDodge(1.f))
				{
					UGameplayStatics::ApplyDamage(Player, 1.f, GetController(), this, nullptr);
				}
				if (!IsPoolActive() || !IsThrowingShield()) { return; }
			}
		}
	}
	if (bReturning && End.Equals(Home, 1.))
	{
		if (!bPlateParried) { URLCampaignVera::Cue(this, TEXT("R02Shield")); }
		CancelShieldThrow();
		ResumeMirrorAttacks();
	}
}

bool ARLDirectionalShieldBoss::TryAlternateAttack()
{
	if (bCounterBurst)
	{
		bCounterBurst = false;
		FacePlayer();
		return false;
	}
	// Repeat the four attack slots twice, replacing every other charge with a stationary shot.
	const int32 AttackIndex = PatternIndex % 4;
	const bool bStationaryShot = PatternIndex == 7;
	PatternIndex = (PatternIndex + 1) % 8;
	if (bStationaryShot)
	{
		FacePlayer();
		AttackComponent->Fire();
		return true;
	}
	if (AttackIndex == 1) { AttackComponent->FireStandaloneRing(); } // Continue into the standard three shots.
	if (AttackIndex == 2) { return BeginShieldThrow(); }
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
