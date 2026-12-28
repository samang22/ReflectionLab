#include "Enemies/Components/RLBossChargeComponent.h"

#include "Combat/RLProjectile.h"
#include "Framework/RLCampaignVera.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLBossAimComponent.h"
#include "Enemies/Components/RLBossChargeMath.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/Components/RLBossOverloadComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/RLPlayerCharacter.h"

URLBossChargeComponent::URLBossChargeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void URLBossChargeComponent::Initialize(USkeletalMeshComponent* InMesh, UDecalComponent* InDecal,
	TSubclassOf<ARLProjectile> InProjectileClass)
{
	Mesh = InMesh;
	Decal = InDecal;
	ProjectileClass = InProjectileClass;
	if (!Settings || !Mesh || !Decal || !ProjectileClass || !Settings->ProjectileDefinition ||
		!Settings->DecalMaterial || !Mesh->DoesSocketExist(TEXT("muzzle")))
	{
		UE_LOG(LogTemp, Error, TEXT("Boss %s charge settings/socket incomplete; charge disabled."), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}
	for (const float Value : {Settings->PreparationDuration, Settings->Distance, Settings->Speed,
		Settings->BrakingDuration, Settings->RecoveryDuration, Settings->Cooldown,
		Settings->ContactDamage, Settings->CounterSpreadDegrees})
	{
		if (!FMath::IsFinite(Value))
		{
			UE_LOG(LogTemp, Error, TEXT("Boss %s charge tuning contains non-finite values."), *GetNameSafe(GetOwner()));
			SetComponentTickEnabled(false);
			return;
		}
	}
	Decal->SetDecalMaterial(Settings->DecalMaterial);
	Decal->FadeScreenSize = 0.0f;
	Decal->SetSortOrder(17);
	Cancel();
}

void URLBossChargeComponent::BeginPreparation()
{
	Phase = EPhase::Preparing;
	Remaining = FMath::Max(0.1f, Settings->PreparationDuration);
	MirrorBounces = 0;
	bContactAttempted = false;
	if (auto* Attack = GetOwner()->FindComponentByClass<URLEnemyAttackComponent>()) { Attack->StopFiring(); }
	if (auto* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetTutorialMovementLocked(true);
		Movement->SetFacingLocked(true);
	}
	Decal->SetVisibility(true);
	if (!UpdatePreview()) { Cancel(true); }
}

void URLBossChargeComponent::InitializeShieldCharge(UDecalComponent* InDecal)
{
	bShieldCharge = true;
	Decal = InDecal;
	if (Decal && Settings && Settings->DecalMaterial)
	{
		Decal->SetDecalMaterial(Settings->DecalMaterial);
		Decal->FadeScreenSize = 0.0f;
		Decal->SetSortOrder(17);
	}
	Cancel();
}

bool URLBossChargeComponent::StartShieldCharge()
{
	if (!bShieldCharge || !Settings || !Decal || !Settings->DecalMaterial || IsActive() ||
		!UGameplayStatics::GetPlayerPawn(this, 0)) { return false; }
	BeginPreparation();
	SetComponentTickEnabled(IsActive());
	return IsActive();
}

bool URLBossChargeComponent::UpdatePreview()
{
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Enemy || !PlayerPawn) { return false; }
	if (auto* Aim = GetOwner()->FindComponentByClass<URLBossAimComponent>()) { Aim->AimAtPlayer(TEXT("muzzle")); }
	const FVector Origin = Enemy->GetActorLocation();
	ChargeDirection = (PlayerPawn->GetActorLocation() - Origin).GetSafeNormal2D();
	if (ChargeDirection.IsNearlyZero()) { ChargeDirection = Enemy->GetActorForwardVector().GetSafeNormal2D(); }
	if (bShieldCharge) { Enemy->SetActorRotation(ChargeDirection.Rotation()); }
	// For the ordinary charger, freeze the warning length and direction together at lock-on.
	TravelRemaining = FMath::Max(1.0f, Settings->Distance);
	if (const auto* Partner = ChargePartner.Get())
	{
		// Reach the gunner even when the player baits the rush at point-blank range.
		TravelRemaining = static_cast<float>(FMath::Max(FVector::Dist2D(Origin, PlayerPawn->GetActorLocation()) + 260.,
			FVector::Dist2D(Origin, Partner->GetActorLocation()) + 100.));
	}
	else if (bAssaultCharge)
	{
		TravelRemaining = static_cast<float>(FVector::Dist2D(Origin, PlayerPawn->GetActorLocation())) + 400.f;
	}
	// The shield boss commits to the arena boundary even on a short-range bait.
	if (Enemy->IsA<ARLDirectionalShieldBoss>()) { TravelRemaining = FMath::Max(TravelRemaining, 4000.f); }
	const FVector DesiredEnd = Origin + ChargeDirection * TravelRemaining;
	// Match the warning to the same swept capsule used by the actual charge.
	FHitResult Obstacle;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BossChargePreview), false, Enemy);
	Query.AddIgnoredActor(PlayerPawn);
	FVector End = DesiredEnd;
	if (GetWorld()->SweepSingleByChannel(Obstacle, Origin, DesiredEnd, FQuat::Identity,
		Enemy->GetCapsuleComponent()->GetCollisionObjectType(), Enemy->GetCapsuleComponent()->GetCollisionShape(), Query))
	{
		End = Obstacle.Location;
	}
	FVector Center = (Origin + End) * 0.5f;
	FHitResult Floor;
	if (GetWorld()->LineTraceSingleByChannel(Floor, Center + FVector(0, 0, 100),
		Center - FVector(0, 0, 2000), ECC_WorldStatic, Query)) { Center.Z = Floor.ImpactPoint.Z + 30.0f; }
	else { Center.Z = Origin.Z - Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.0f; }
	Decal->SetWorldLocation(Center);
	Decal->SetWorldRotation(FRotator(-90.0f, ChargeDirection.Rotation().Yaw, 0.0f));
	Decal->DecalSize = FVector(64.0f, Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(),
		FMath::Max(1.0f, FVector::Dist2D(Origin, End)) * 0.5f);
	return true;
}

void URLBossChargeComponent::UpdateCharge(float DeltaTime)
{
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	const FVector Start = Enemy->GetActorLocation();
	auto* ShieldBoss = Cast<ARLDirectionalShieldBoss>(Enemy);
	const float Speed = FMath::Max(1.f, Settings->Speed) * (ShieldBoss ? 1.3f : 1.f);
	const float Step = FMath::Min(TravelRemaining, Speed * DeltaTime);
	auto* PlayerCharacter = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	auto* Capsule = Enemy->GetCapsuleComponent();
	// Allow a roll through the boss. The contact test below still awards perfect dodge.
	auto* Partner = ChargePartner.Get();
	const bool bPassThrough = (ShieldBoss || Partner) && PlayerCharacter && PlayerCharacter->IsRolling() &&
		!Capsule->GetMoveIgnoreActors().Contains(PlayerCharacter);
	if (bPassThrough) { Capsule->IgnoreActorWhenMoving(PlayerCharacter, true); }
	FHitResult Hit;
	Enemy->SetActorLocation(Start + ChargeDirection * Step, true, &Hit);
	if (bPassThrough) { Capsule->IgnoreActorWhenMoving(PlayerCharacter, false); }
	// Swept root collision prevents tunnelling and stops the charge at obstacles.
	if (!Enemy->IsPoolActive()) { Cancel(); return; }
	const FVector End = Enemy->GetActorLocation();
	// Translation is swept explicitly while navigation is locked; expose actual
	// speed to the existing locomotion AnimInstance without enabling AI movement.
	Enemy->GetCharacterMovement()->Velocity = (End - Start) / DeltaTime;
	TravelRemaining = FMath::Max(0.0f, TravelRemaining - FVector::Dist2D(Start, End));
	if (!bContactAttempted)
	{
		if (PlayerCharacter)
		{
			const float Radius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() +
				PlayerCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius();
			const FVector ContactEnd = bShieldCharge && !bAssaultCharge && !Hit.bBlockingHit ? End + ChargeDirection * 28.0f : End;
			// A blocking sweep can stop just short of geometric overlap due to
			// collision pullback. Its actual hit actor is authoritative for contact.
			if (Hit.GetActor() == PlayerCharacter ||
				RLBossCharge::IsWithinSweptContact(Start, ContactEnd, PlayerCharacter->GetActorLocation(), Radius + 1.0f))
			{
				bContactAttempted = true;
				const bool bPerfect = PlayerCharacter->TryRewardPerfectDodge(Settings->ContactDamage);
				if (Partner && !PlayerCharacter->IsRolling()) { TravelRemaining = 0.f; }
				const bool bBodyHit = ShieldBoss && !bPerfect && !PlayerCharacter->IsRolling();
				if (bAssaultCharge && bPerfect)
				{
					// The stagger callback cancels the charge and starts the vulnerable window.
					OnChargerStagger.ExecuteIfBound();
					return;
				}
				UGameplayStatics::ApplyDamage(PlayerCharacter, FMath::Max(0.0f, Settings->ContactDamage),
					Enemy->GetController(), Enemy, nullptr);
				if (!Enemy->IsPoolActive() || Phase != EPhase::Charging) { return; }
				if (bBodyHit)
				{
					Cancel(true);
					ShieldBoss->FireAfterCharge();
					return;
				}
			}
		}
	}
	// Only the travelled part of the sweep counts. A wall or a non-dodged player stops the rush.
	if (Partner && Partner->IsPoolActive() && !Partner->IsSpawning())
	{
		const auto* OtherCapsule = Partner->GetCapsuleComponent();
		const float ContactRadius = Capsule->GetScaledCapsuleRadius() + OtherCapsule->GetScaledCapsuleRadius();
		if (Hit.GetActor() == Partner || (!Hit.bBlockingHit &&
			FMath::Abs(End.Z - Partner->GetActorLocation().Z) < Capsule->GetScaledCapsuleHalfHeight() + OtherCapsule->GetScaledCapsuleHalfHeight() &&
			RLBossCharge::IsWithinSweptContact(Start, End, Partner->GetActorLocation(), ContactRadius)))
		{
			Cancel();
			OnPartnerImpact.ExecuteIfBound();
			return;
		}
	}
	auto* Mirror = Cast<ARLProjectileMirrorWall>(Hit.GetActor());
	const bool bArenaHit = ShieldBoss && Mirror && Hit.IsValidBlockingHit() && Mirror->ActorHasTag(TEXT("DeployableMirror"));
	if (bArenaHit && !Mirror->GetPossessor())
	{
		Mirror->PlayRicochetFeedback(Hit, ChargeDirection * Speed);
	}
	const bool bRedRebound = bArenaHit && Mirror->GetPossessor() == Enemy && MirrorBounces == 0;
	if (bRedRebound || (bMirrorCharge && Mirror && !bContactAttempted && Hit.IsValidBlockingHit() && MirrorBounces < 2))
	{
		const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
		if (FVector::DotProduct(ChargeDirection, Normal) < -0.01)
		{
			++MirrorBounces;
			Mirror->PlayRicochetFeedback(Hit, ChargeDirection * Speed);
			if (bRedRebound)
			{
				// Track the second pass separately, including a fresh contact check.
				Enemy->GetCharacterMovement()->StopMovementImmediately();
				bContactAttempted = false;
				Phase = EPhase::Preparing;
				Remaining = 0.6f;
				Decal->SetVisibility(true);
				if (!UpdatePreview()) { Cancel(true); }
				return;
			}
			ChargeDirection = ChargeDirection.MirrorByVector(Normal).GetSafeNormal2D();
			Enemy->SetActorRotation(ChargeDirection.Rotation());
			// The capsule sweep already stopped just outside the surface.
			TravelRemaining = 1600.f;
			return;
		}
	}
	if (((bAssaultCharge || (bGuardCharge && !Partner)) && bContactAttempted) || Hit.bBlockingHit || TravelRemaining <= 1.0f || FVector::DistSquared2D(Start, End) < 0.01f)
	{
		Phase = EPhase::Braking;
		Enemy->GetCharacterMovement()->StopMovementImmediately();
		Remaining = FMath::Max(0.1f, Settings->BrakingDuration);
		Decal->SetVisibility(false);
		if (bAssaultCharge && !(bMirrorCharge && Mirror) && !bContactAttempted && Hit.IsValidBlockingHit() &&
			!Cast<APawn>(Hit.GetActor()) && FMath::Abs(Hit.ImpactNormal.Z) < 0.7f)
		{
			URLCampaignVera::Cue(this, TEXT("R01Rush"));
			OnChargerStagger.ExecuteIfBound();
		}
	}
}

void URLBossChargeComponent::FireCounterShots()
{
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Enemy || !Pool || !Mesh->DoesSocketExist(TEXT("muzzle"))) { return; }
	const FTransform Socket = Mesh->GetSocketTransform(TEXT("muzzle"), RTS_World);
	FVector Forward = Socket.GetUnitAxis(EAxis::X).GetSafeNormal2D();
	if (Forward.IsNearlyZero()) { Forward = ChargeDirection; }
	const int32 Count = FMath::Clamp(Settings->CounterShotCount, 1, 31);
	const float Spread = FMath::Clamp(Settings->CounterSpreadDegrees, 0.0f, 180.0f);
	bool bSpawned = false;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Angle = RLBossCharge::GetFanAngle(Index, Count, Spread);
		const FVector Direction = Forward.RotateAngleAxis(Angle, FVector::UpVector);
		if (ARLProjectile* Projectile = Pool->AcquireProjectile(ProjectileClass,
			FTransform(Direction.Rotation(), Socket.GetLocation()), Enemy, Enemy))
		{
			Projectile->InitializeFromDefinition(Settings->ProjectileDefinition, nullptr);
			if (auto* Attack = GetOwner()->FindComponentByClass<URLEnemyAttackComponent>()) { Attack->PlayLaunchSound(Settings->ProjectileDefinition, Projectile->GetActorLocation()); }
			bSpawned = true;
		}
	}
	if (bSpawned)
	{
		if (auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>()) { Attack->OnShotSpawned.ExecuteIfBound(); }
	}
}

void URLBossChargeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy || !Enemy->IsPoolActive() || Enemy->IsSpawning()) { Cancel(); return; }
	const auto* Overload = GetOwner()->FindComponentByClass<URLBossOverloadComponent>();
	if (Overload && Overload->WantsOverload()) { if (IsActive()) { Cancel(); } return; }
	const auto* Laser = GetOwner()->FindComponentByClass<URLBossLaserComponent>();
	if (Laser && (Laser->IsPreparing() || Laser->IsFiring() || Laser->IsFading())) { return; }
	const float StepTime = FMath::Max(0.0f, DeltaTime);
	Remaining -= StepTime;
	if (Phase == EPhase::Waiting)
	{
		if (!bShieldCharge && Remaining <= 0.0f) { BeginPreparation(); }
	}
	else if (Phase == EPhase::Preparing)
	{
		const bool bShieldBoss = Enemy->IsA<ARLDirectionalShieldBoss>();
		const float LockedSeconds = bShieldBoss ? 0.25f : 0.3f;
		const bool bTrack = ChargePartner.IsValid() ? Remaining + StepTime > .5f :
			!bGuardCharge && (!(bAssaultCharge || bShieldBoss) || Remaining + StepTime > LockedSeconds);
		if (bTrack && !UpdatePreview()) { Cancel(true); return; }
		if (Remaining <= 0.0f)
		{
			Phase = EPhase::Charging;
			Decal->SetVisibility(false);
		}
	}
	else if (Phase == EPhase::Charging) { if (StepTime > 0.0f) { UpdateCharge(StepTime); } }
	else if (Phase == EPhase::Braking)
	{
		// Reacquire the player after passing them; shots still follow socket +X.
		if (auto* Aim = GetOwner()->FindComponentByClass<URLBossAimComponent>()) { Aim->AimAtPlayer(TEXT("muzzle")); }
		if (Remaining <= 0.0f)
		{
			if (!bShieldCharge) { FireCounterShots(); }
			Phase = EPhase::Recovering;
			Remaining = FMath::Max(0.1f, Settings->RecoveryDuration);
		}
	}
	else if (Remaining <= 0.0f) { Cancel(true); }
}

void URLBossChargeComponent::Cancel(bool bResumeCombat)
{
	const EPhase PreviousPhase = Phase;
	const bool bWasActive = IsActive();
	Phase = EPhase::Waiting;
	Remaining = Settings ? FMath::Max(0.1f, Settings->Cooldown) : 8.0f;
	TravelRemaining = 0.0f;
	bContactAttempted = false;
	if (bShieldCharge) { SetComponentTickEnabled(false); }
	if (Decal) { Decal->SetVisibility(false); }
	if (!bWasActive) { return; }
	if (auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner())) { Enemy->GetCharacterMovement()->StopMovementImmediately(); }
	if (auto* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetFacingLocked(false);
		Movement->StartShieldReturn();
		if (bResumeCombat && !bGuardCharge) { Movement->SetTutorialMovementLocked(false); }
	}
	if (bResumeCombat)
	{
		if (auto* Attack = GetOwner()->FindComponentByClass<URLEnemyAttackComponent>())
		{
			if (bShieldCharge) { Attack->SetOpeningShotDelay(0.25f); }
			Attack->StartFiring();
			if (bShieldCharge && PreviousPhase == EPhase::Braking)
			{
				if (auto* Boss = Cast<ARLDirectionalShieldBoss>(GetOwner())) { Boss->FireAfterCharge(); }
			}
		}
	}
}

void URLBossChargeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Cancel();
	Super::EndPlay(EndPlayReason);
}
