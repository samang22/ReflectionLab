#include "Enemies/Components/RLBossChargeComponent.h"

#include "Combat/RLProjectile.h"
#include "Framework/RLCampaignVera.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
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

namespace
{
	bool SweptIntoPartner(const UCapsuleComponent& Capsule, const ARLEnemyCharacter& Partner,
		const FVector& Start, const FVector& End, const FHitResult& Hit, float BodyRadius)
	{
		if (Hit.GetActor() == &Partner && Hit.bBlockingHit) { return true; }
		const auto* Other = Partner.GetCapsuleComponent();
		const FVector Target = Partner.GetActorLocation();
		// A later wall may clip the preview beyond the gunner. Never reach past the blocker.
		if (Hit.bBlockingHit && (BodyRadius <= 0.f || FVector::DotProduct(Target - End, (End - Start).GetSafeNormal2D()) >= 0.))
		{
			return false;
		}
		const float Radius = Capsule.GetScaledCapsuleRadius() + FMath::Max(BodyRadius, Other->GetScaledCapsuleRadius());
		return FMath::Abs(End.Z - Target.Z) < Capsule.GetScaledCapsuleHalfHeight() + Other->GetScaledCapsuleHalfHeight() &&
			RLBossCharge::IsWithinSweptContact(Start, End, Target, Radius);
	}
}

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
	else if (bTwinCharge) { UpdateDashGuide(); }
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

void URLBossChargeComponent::InitializeTwinCharge(UDecalComponent* InDecal, UStaticMesh* Shape, UMaterialInterface* GuideMaterial)
{
	bTwinCharge = bGuardCharge = true;
	InitializeShieldCharge(InDecal);
	if (!Shape || !GuideMaterial || !DashGuide.IsEmpty()) { return; }
	GuideLight = UMaterialInstanceDynamic::Create(GuideMaterial, this);
	for (int32 I = 0; I < GuideArrows*2 + 2; ++I)
	{
		auto* Piece = NewObject<UStaticMeshComponent>(GetOwner());
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetGenerateOverlapEvents(false);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetReceivesDecals(false);
		Piece->bDisallowNanite = true;
		Piece->SetCastShadow(false);
		Piece->SetStaticMesh(Shape);
		Piece->SetMaterial(0, GuideLight);
		Piece->SetVisibility(false);
		Piece->RegisterComponent();
		DashGuide.Add(Piece);
	}
}

bool URLBossChargeComponent::StartTwinCharge(double ShotPath, bool bRescue)
{
	if (!bTwinCharge || !Settings || IsActive()) { return false; }
	// Both twin encounters own transient settings. Allow for the shot and its return trip.
	// A rescue is already signalled at one pip. Retain the same fixed-direction dodge window.
	Settings->PreparationDuration = bRescue ? .6f : FMath::Max(1.6f, .65f + float(ShotPath) / 1050.f);
	if (!StartShieldCharge()) { return false; }
	CastChecked<ARLEnemyCharacter>(GetOwner())->GetCharacterMovement()->StopMovementImmediately();
	return true;
}

float URLBossChargeComponent::GetWarningDuration() const
{
	return Settings ? Settings->PreparationDuration + (bTwinCharge ? TwinLockSeconds : 0.f) : 0.f;
}

void URLBossChargeComponent::HideDashGuide()
{
	if (!DashGuide.IsEmpty() && DashGuide[0]->IsVisible())
	{
		for (auto& Piece : DashGuide) { Piece->SetVisibility(false); }
	}
}

void URLBossChargeComponent::UpdateDashGuide()
{
	if (DashGuide.IsEmpty()) { return; }
	// Use the exact swept preview, including the endpoint clipped by a wall.
	const FVector Origin = GetOwner()->GetActorLocation();
	const FVector Center = Decal->GetComponentLocation();
	const FVector Forward = (Center - Origin).GetSafeNormal2D();
	const double Length = Decal->DecalSize.Z * 2.;
	if (Length < 80. || Forward.IsNearlyZero())
	{
		Decal->SetHiddenInGame(false);
		HideDashGuide();
		return;
	}
	constexpr int32 Arrows = GuideArrows;
	// Keep the original decal as a fallback, but never add its yellow emission to the guide.
	Decal->SetHiddenInGame(true);
	const bool bLocked = IsDirectionLocked();
	const float Progress = GetLockProgress();
	const FLinearColor Color = bLocked ? FLinearColor(1.f,.008f,.003f) :
		IsPartnerInPath() ? FLinearColor(.008f,1.f,.055f) : FLinearColor(.005f,.55f,1.f);
	GuideLight->SetVectorParameterValue(TEXT("ProjectileColor"), Color);
	GuideLight->SetScalarParameterValue(TEXT("EmissiveIntensity"), bLocked ? 2.5f + 1.5f*Progress : 1.8f);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector Start(Origin.X, Origin.Y, Center.Z - 18.);
	const FVector Size = (DashGuide[0]->GetStaticMesh()->GetBounds().BoxExtent * 2.).ComponentMax(FVector::OneVector);
	auto Place = [&](int32 Index, FVector A, FVector B, double Width)
	{
		const FVector D = B - A;
		DashGuide[Index]->SetWorldTransform(FTransform(D.Rotation(), (A+B)*.5, FVector(D.Size(),Width,5.) / Size));
		DashGuide[Index]->SetVisibility(true);
	};
	const double Arm = FMath::Min(42., Length * .1);
	for (int32 I = 0; I < Arrows; ++I)
	{
		const FVector Tip = Start + Forward * (Length * (I + .75) / Arrows);
		const FVector Tail = Tip - Forward * Arm;
		Place(2*I, Tail + Side * Arm * .78, Tip, 15.);
		Place(2*I+1, Tail - Side * Arm * .78, Tip, 15.);
	}
	// The rails fill only after lock. Their motion gives a timing cue even without colour.
	for (int32 I = 0; I < 2; ++I)
	{
		const FVector A = Start + Side * ((I ? 1. : -1.) * Decal->DecalSize.Y);
		const double Fill = bLocked ? .15 + .85*Progress : 1.;
		Place(2*Arrows+I, A, A + Forward * Length * Fill, bLocked ? 15. : 6.);
	}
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
	// Predict the route after a sidestep. The live sweep still decides whether the player got clear.
	if (const auto* Partner = ChargePartner.Get(); Partner && bTwinCharge)
	{
		bPartnerInPath = SweptIntoPartner(*Enemy->GetCapsuleComponent(), *Partner, Origin, End, Obstacle, PartnerBodyRadius);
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
	if (Partner && Partner->IsPoolActive() && !Partner->IsSpawning() &&
		SweptIntoPartner(*Capsule, *Partner, Start, End, Hit, PartnerBodyRadius))
	{
		Cancel();
		OnPartnerImpact.ExecuteIfBound();
		return;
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
	else if (IsPreparingCharge())
	{
		if (Phase == EPhase::Preparing)
		{
			const bool bShieldBoss = Enemy->IsA<ARLDirectionalShieldBoss>();
			const float LockedSeconds = bShieldBoss ? 0.25f : 0.3f;
			const bool bTrack = bTwinCharge ||
				(!bGuardCharge && (!(bAssaultCharge || bShieldBoss) || Remaining + StepTime > LockedSeconds));
			if (bTrack && !UpdatePreview()) { Cancel(true); return; }
			if (Remaining <= 0.f && bTwinCharge)
			{
				Phase = EPhase::Locked;
				Remaining = TwinLockSeconds;
			}
		}
		if (Remaining <= 0.0f)
		{
			Phase = EPhase::Charging;
			Decal->SetVisibility(false);
			HideDashGuide();
		}
		else if (bTwinCharge) { UpdateDashGuide(); }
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
	bPartnerInPath = false;
	if (bShieldCharge) { SetComponentTickEnabled(false); }
	if (Decal) { Decal->SetVisibility(false); }
	HideDashGuide();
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
	for (auto& Piece : DashGuide) { if (IsValid(Piece)) { Piece->DestroyComponent(); } }
	DashGuide.Reset();
	Super::EndPlay(EndPlayReason);
}
