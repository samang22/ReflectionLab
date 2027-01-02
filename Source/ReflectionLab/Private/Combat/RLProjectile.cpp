#include "Combat/RLProjectile.h"
#include "Combat/RLImpactMarks.h"
#include "Framework/RLPlaytest.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Enemies/RLOverloadRallyBoss.h"
#include "Combat/RLProjectileFieldResponseComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Combat/RLAccelerationBarrier.h"
#include "Combat/RLEnergyCanister.h"

#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectileFeedbackComponent.h"
#include "Combat/RLProjectileVisualComponent.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Combat/RLProjectileExplosionComponent.h"
#include "Combat/RLProjectileRallyComponent.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Enemies/Components/RLBossOverloadComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Engine/World.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraComponent.h"
#include "TimerManager.h"

namespace
{
	constexpr float GlobalProjectileLifeSeconds = 999.0f;
}

ARLProjectile::ARLProjectile()
{
	FieldResponse = CreateDefaultSubobject<URLProjectileFieldResponseComponent>(TEXT("FieldResponse"));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionComponent"));
	SetRootComponent(CollisionComponent);
	CollisionComponent->InitSphereRadius(16.0f);
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CollisionComponent->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionComponent->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CollisionComponent->SetCanEverAffectNavigation(false);
	CollisionComponent->OnComponentHit.AddDynamic(this, &ThisClass::HandleProjectileHit);
	CollisionComponent->OnComponentBeginOverlap.AddDynamic(
		this,
		&ThisClass::HandleProjectileOverlap);

	VisualComponent = CreateDefaultSubobject<URLProjectileVisualComponent>(TEXT("VisualComponent"));
	ExplosionComponent = CreateDefaultSubobject<URLProjectileExplosionComponent>(TEXT("ExplosionComponent"));
	SpecialComponent = CreateDefaultSubobject<URLProjectileSpecialComponent>(TEXT("SpecialComponent"));
	RallyComponent = CreateDefaultSubobject<URLProjectileRallyComponent>(TEXT("RallyComponent"));
	ContactComponent = CreateDefaultSubobject<URLProjectileContactComponent>(TEXT("ContactComponent"));
	FeedbackComponent = CreateDefaultSubobject<URLProjectileFeedbackComponent>(TEXT("FeedbackComponent"));
	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProjectileMesh"));
	ProjectileMesh->SetupAttachment(CollisionComponent);
	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMesh->SetCanEverAffectNavigation(false);
	// Projectile materials use translucency for blinking and pool fade-out.
	ProjectileMesh->bDisallowNanite = true;

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionComponent;
	ProjectileMovement->InitialSpeed = ProjectileSpeed;
	ProjectileMovement->MaxSpeed = ProjectileSpeed;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->ProjectileGravityScale = 0.0f;
	ProjectileMovement->bAutoActivate = false;
	ProjectileMovement->OnProjectileBounce.AddDynamic(this, &ThisClass::HandleProjectileBounce);

	ReflectedTrailComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("ReflectedTrailComponent"));
	ReflectedTrailComponent->SetupAttachment(CollisionComponent);
	ReflectedTrailComponent->SetAutoActivate(false);
	ReflectedTrailComponent->SetAutoDestroy(false);

}

void ARLProjectile::BeginPlay()
{
	Super::BeginPlay();
	// Enforce this for existing blueprint component defaults as well.
	if (!ProjectileMesh->bDisallowNanite)
	{
		ProjectileMesh->bDisallowNanite = true;
		ProjectileMesh->MarkRenderStateDirty();
	}

	SpecialComponent->InitializeFeedback();

	DefaultProjectileMeshScale = ProjectileMesh->GetRelativeScale3D();
	DefaultCollisionRadius = CollisionComponent->GetUnscaledSphereRadius();
	VisualComponent->CreateReflectedAfterimages();

	DeactivateForPool();
}

void ARLProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsActive)
	{
		return;
	}

	if (bIsFadingOut)
	{
		if (VisualComponent->UpdateFadeOut(DeltaTime))
		{
			CompleteReturnToPool();
		}
		return;
	}

	// Freeze fuse and special behavior while aiming, but allow pool fade-out above.
	if (bAimHeld) { return; }

	if (SpecialComponent->IsHoming()) { SpecialComponent->UpdateHoming(DeltaTime); }

	if (IsOutsidePlayArea())
	{
		UE_LOG(
			LogTemp,
			Verbose,
			TEXT("Projectile %s left the play area and was returned to the pool."),
			*GetName());
		ReturnToPool();
		return;
	}

	if (SpecialComponent->IsExplosive())
	{
		SpecialComponent->UpdateExplosive(DeltaTime);
	}

	if (!bIsActive || bIsFadingOut)
	{
		return;
	}

	if (SpecialComponent->IsDelayedExplosive())
	{
		SpecialComponent->UpdateDelayedExplosive(DeltaTime);
	}

	if (SpecialComponent->IsFakeProjectile())
	{
		SpecialComponent->UpdateFake(DeltaTime);
	}

	if (RallyComponent->IsRallyProjectile())
	{
		RallyComponent->UpdateRally(DeltaTime);
	}
	if (!bIsActive || bIsFadingOut) { return; }

	if (bIsReflected || RallyComponent->IsRallyProjectile())
	{
		VisualComponent->UpdateReflectedTrailLocation();
		VisualComponent->UpdateReflectedAfterimages(DeltaTime);
	}
}

void ARLProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(LifetimeTimerHandle);

	Super::EndPlay(EndPlayReason);
}

void ARLProjectile::ActivateProjectile(
	const FTransform& SpawnTransform,
	AActor* NewOwner,
	APawn* NewInstigator)
{
	++LaunchSerial;
	TwinHitSpent.Reset();
	PairedVolley = 0;
	OnMirrorSeed.Unbind();
	FanCounter.Reset();
	LaunchOrigin = NewOwner;
	const auto* EnemyOrigin = Cast<ARLEnemyCharacter>(NewOwner);
	LaunchOriginSerial = EnemyOrigin ? EnemyOrigin->GetPoolActivationSerial() : 0;
	bOvercharged = false;
	bEscortCounter = false;
	bBossRallyShot = false;
	bTakenByBossMirror = false;
	LastPlayerParryAttempt.Invalidate();
	LifeSeconds = GlobalProjectileLifeSeconds;
	const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	CampaignPlayArea = Mode ? Mode->GetCampaignProjectilePlayArea() : FBox2D(ForceInit);
	SetActorTickEnabled(false);
	bCoreBlast = false;
	bIsReflected = false;
	bIsFadingOut = false;
	bCanBeReflected = true;
	FieldResponse->BeginLaunch(SpawnTransform.GetLocation());
	SpecialComponent->ResetRuntimeState();
	RallyComponent->ResetRuntimeState(ProjectileSpeed);
	VisualComponent->ResetRuntimeState();
	ReflectionState.RemainingPierces = 0;
	ReflectionState.DamageMultiplier = 1.0f;
	ReflectionState.BlockedParryAttemptId.Invalidate();
	ReflectionState.ReflectionChain = 0;
	ReflectionState.bAimedReturn = false;
	ReflectionState.bWasPerfectParried = false;
	ReflectionState.bWasCloseRangeParried = false;
	ReflectionState.bWasOverdriveReflected = false;
	ActiveDefinition = nullptr;
	ProjectileMesh->SetRelativeScale3D(DefaultProjectileMeshScale);
	ProjectileMesh->SetVisibility(true, true);
	CollisionComponent->SetSphereRadius(DefaultCollisionRadius, false);
	VisualComponent->UpdateProjectileMaterial();
	SetOwner(NewOwner);
	SetInstigator(NewInstigator);
	SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);

	CollisionComponent->ClearMoveIgnoreActors();
	if (NewOwner)
	{
		CollisionComponent->IgnoreActorWhenMoving(NewOwner, true);

		if (UPrimitiveComponent* OwnerRootComponent =
			Cast<UPrimitiveComponent>(NewOwner->GetRootComponent()))
		{
			OwnerRootComponent->IgnoreActorWhenMoving(this, true);
		}
	}

	SetActorHiddenInGame(false);
	CollisionComponent->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CollisionComponent->SetCollisionResponseToChannel(URLEnemyShieldComponent::CollisionChannel, ECR_Ignore);
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->SetUpdatedComponent(CollisionComponent);
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->InitialSpeed = ProjectileSpeed;
	ProjectileMovement->MaxSpeed = ProjectileSpeed;
	ProjectileMovement->Activate(true);
	ProjectileMovement->Velocity =
		GetActorForwardVector() * ProjectileSpeed;
	ProjectileMovement->UpdateComponentVelocity();

	bAimHeld = false;
	bIsActive = true;
	FeedbackComponent->ResetForActivation();
	SetActorTickEnabled(true);
	GetWorldTimerManager().SetTimer(
		LifetimeTimerHandle,
		this,
		&ThisClass::ReturnToPool,
		FMath::Max(0.1f, LifeSeconds),
		false);
}

void ARLProjectile::InitializeFromDefinition(
	URLProjectileDefinitionDataAsset* Definition,
	AActor* TargetActor,
	bool bConfigureBehavior)
{
	if (!bIsActive || !Definition)
	{
		return;
	}

	ActiveDefinition = Definition;
	ApplyDefinitionStats(*Definition);

	if (!bConfigureBehavior)
	{
		return;
	}

	switch (Definition->Behavior)
	{
	case ERLProjectileBehavior::Explosive:
		SpecialComponent->ConfigureAsExplosive();
		break;
	case ERLProjectileBehavior::DelayedExplosive:
		SpecialComponent->ConfigureAsDelayedExplosive(TargetActor);
		break;
	case ERLProjectileBehavior::Fake:
		SpecialComponent->ConfigureAsFake(TargetActor);
		break;
	case ERLProjectileBehavior::Guard:
		SpecialComponent->ConfigureAsGuard();
		break;
	case ERLProjectileBehavior::ParrySplit:
		SpecialComponent->ConfigureAsParrySplit();
		break;
	case ERLProjectileBehavior::Rally:
		RallyComponent->ConfigureAsRally(
			TargetActor,
			Definition->RallyRelayCount,
			Definition->RallySpeedMultiplierPerRelay);
		break;
	case ERLProjectileBehavior::Normal:
	default:
		break;
	}
}

void ARLProjectile::ApplyDefinitionStats(
	const URLProjectileDefinitionDataAsset& Definition)
{
	DamageAmount = FMath::Max(0.0f, Definition.DamageAmount);
	ProjectileSpeed = FMath::Max(1.0f, Definition.ProjectileSpeed);
	ReflectedSpeedMultiplier = FMath::Max(1.0f, Definition.ReflectedSpeedMultiplier);
	// Projectile definitions share one long safety lifetime. Escaped projectiles
	// are recycled by the play-area bounds check instead of short per-type timers.
	LifeSeconds = GlobalProjectileLifeSeconds;
	VisualComponent->ApplyDefinitionSettings(Definition);
	FeedbackComponent->ApplyDefinitionSettings(Definition);
	SpecialComponent->ApplyDefinitionSettings(Definition);
	RallyComponent->ApplyDefinitionSettings(Definition);

	const float VisualScale = GetDefinitionScale();
	ProjectileMesh->SetRelativeScale3D(DefaultProjectileMeshScale * VisualScale);
	CollisionComponent->SetSphereRadius(DefaultCollisionRadius * VisualScale, false);
	VisualComponent->UpdateProjectileMaterial();
	SetProjectileSpeed(ProjectileSpeed, GetActorForwardVector());
	GetWorldTimerManager().SetTimer(
		LifetimeTimerHandle,
		this,
		&ThisClass::ReturnToPool,
		LifeSeconds,
		false);
}

bool ARLProjectile::CanArmCore() const
{
	return bIsActive && !bIsFadingOut && bIsReflected && !bBossRallyShot && !bCoreBlast &&
		(!ActiveDefinition || ActiveDefinition->Behavior == ERLProjectileBehavior::Normal) &&
		!IsExplosive() && !IsGuardProjectile() && !IsRallyProjectile() &&
		!SpecialComponent->IsOrbitShot() && !SpecialComponent->ExplodesOnEnemyImpact() &&
		!SpecialComponent->SplitsOnParry() && !SpecialComponent->IsFakeProjectile();
}

void ARLProjectile::ArmCore()
{
	if (!CanArmCore()) { return; }
	bCoreBlast = true;
	ReflectionState.RemainingPierces = 0;
	VisualComponent->UpdateProjectileMaterial();
}

bool ARLProjectile::Reflect(
	AActor* NewOwner,
	APawn* NewInstigator,
	const FVector& NewDirection,
	const FRLProjectileReflectionParams& ReflectionParams)
{
	if (!bIsActive || bIsFadingOut || !bCanBeReflected || !NewOwner || !NewInstigator || NewDirection.IsNearlyZero())
	{
		return false;
	}
	AActor* OriginalOwner = GetOwner();
	FieldResponse->ClearPlayerBanks();
	APawn* OriginalInstigator = GetInstigator();
	const bool bShouldSpawnParryFragments = SpecialComponent->SplitsOnParry();

	if (AActor* PreviousOwner = GetOwner())
	{
		if (UPrimitiveComponent* PreviousOwnerRoot =
			Cast<UPrimitiveComponent>(PreviousOwner->GetRootComponent()))
		{
			PreviousOwnerRoot->IgnoreActorWhenMoving(this, false);
		}
	}

	SetOwner(NewOwner);
	SetInstigator(NewInstigator);

	CollisionComponent->ClearMoveIgnoreActors();
	CollisionComponent->IgnoreActorWhenMoving(NewOwner, true);
	if (UPrimitiveComponent* NewOwnerRoot =
		Cast<UPrimitiveComponent>(NewOwner->GetRootComponent()))
	{
		NewOwnerRoot->IgnoreActorWhenMoving(this, true);
	}

	FVector ReflectedDirection = NewDirection.GetSafeNormal();
	// Close-range commitment stops steering, but the projectile retains its orbit identity.
	if (SpecialComponent->IsOrbitShot())
	{
		AActor* Source = LaunchOrigin.Get();
		if (!WasLaunchedBy(Source)) { Source = nullptr; }
		SpecialComponent->RetargetOrbitShot(Source);
		if (Source)
		{
			const FVector Aim = (Source->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			if (!Aim.IsNearlyZero()) { ReflectedDirection = Aim; }
		}
	}
	const float IncomingSpeed = GetTravelSpeed();
	FieldResponse->ResetForActivation(GetActorLocation());
	const float ReflectedSpeed = bBossRallyShot ? IncomingSpeed : SpecialComponent->CalculateReturnSpeed(
		ReflectionParams.SpeedMultiplier, ReflectedSpeedMultiplier) * FieldResponse->GetSpeedMultiplier();
	LastPlayerParryAttempt = ReflectionParams.ParryAttemptId;
	SetActorRotation(ReflectedDirection.Rotation());
	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->InitialSpeed = ReflectedSpeed;
	OnMirrorSeed.Unbind();
	ProjectileMovement->MaxSpeed = ReflectedSpeed;
	ProjectileMovement->Velocity = ReflectedDirection * ReflectedSpeed;
	ProjectileMovement->Activate(true);
	ProjectileMovement->UpdateComponentVelocity();
	bIsReflected = true;
	bTakenByBossMirror = false;
	if (IsExplosive()) { FRLPlaytest::Event(this, TEXT("explosive_return")); }
	CollisionComponent->SetCollisionResponseToChannel(URLEnemyShieldComponent::CollisionChannel, ECR_Block);
	SpecialComponent->PrepareForReflection();
	RallyComponent->ResetTargetsForReflection();
	// Rally returns may hit one additional enemy, but cannot form a long relay chain.
	ReflectionState.RemainingPierces = RallyComponent->IsRallyProjectile()
		? FMath::Clamp(ReflectionParams.PierceCount, 0, 1)
		: FMath::Max(0, ReflectionParams.PierceCount);
	ReflectionState.ReflectionChain = FMath::Max(0, ReflectionParams.ReflectionChain);
	ReflectionState.DamageMultiplier = FMath::IsFinite(ReflectionParams.DamageMultiplier)
		? FMath::Max(1.0f, ReflectionParams.DamageMultiplier) : 1.0f;
	ReflectionState.bAimedReturn = false;
	ReflectionState.bWasPerfectParried = ReflectionParams.bPerfectParry;
	ReflectionState.bWasCloseRangeParried = ReflectionParams.bCloseRangeParry;
	ReflectionState.bWasOverdriveReflected = ReflectionParams.bOverdrive;
	const float RequestedVisualScale = FMath::Max(
		0.1f,
		ReflectionParams.VisualScaleMultiplier);
	float ReflectedScale;
	float CollisionScale;
	SpecialComponent->CalculateReturnScales(RequestedVisualScale, ReflectedScale, CollisionScale);
	if (bOvercharged) { ReflectedScale *= 1.3f; }
	if (bBossRallyShot)
	{
		CollisionScale = GetDefinitionScale();
		ReflectedScale = CollisionScale * BossRallyMeshMultiplier;
	}
	ProjectileMesh->SetRelativeScale3D(
		DefaultProjectileMeshScale * ReflectedScale);
	CollisionComponent->SetSphereRadius(
		DefaultCollisionRadius * CollisionScale,
		false);
	VisualComponent->UpdateProjectileMaterial();
	SpecialComponent->RestartReflectedFuse();
	RallyComponent->BeginReflectedReturn(ReflectedSpeed);
	VisualComponent->ActivateReflectedTrail(ReflectedScale);
	VisualComponent->ResetReflectedAfterimages();
	SetActorTickEnabled(true);

	// A reflected projectile starts a fresh lifetime so it has enough time to
	// travel back toward an enemy before being returned to the pool.
	GetWorldTimerManager().SetTimer(
		LifetimeTimerHandle,
		this,
		&ThisClass::ReturnToPool,
		bBossRallyShot ? 5.0f : FMath::Max(0.1f, LifeSeconds),
		false);
	if (bBossRallyShot && IsValid(OriginalOwner))
	{
		if (auto* Practice = OriginalOwner->FindComponentByClass<URLChamberPracticeComponent>())
		{
			Practice->OnRallyParry(*this, *NewInstigator);
		}
		else if (auto* Boss = Cast<ARLOverloadRallyBoss>(OriginalOwner))
		{
			Boss->OnRallyParry(*this, *NewInstigator);
		}
	}
	else if (!bBossRallyShot && IsValid(OriginalOwner))
	{
		if (auto* Boss = Cast<ARLOverloadRallyBoss>(OriginalOwner)) { Boss->OnOrdinaryParry(*NewInstigator); }
	}
	// All five pellets share one counter. A normal return only drops this pellet's claim.
	auto Counter = MoveTemp(FanCounter);
	if (ReflectionParams.bPerfectParry && Counter && Counter->IsBound())
	{
		FFanCounter Trigger = MoveTemp(*Counter);
		Counter->Unbind();
		Trigger.ExecuteIfBound(*NewInstigator);
	}
	if (bShouldSpawnParryFragments)
	{
		SpecialComponent->SpawnParrySplitFragments(OriginalOwner, OriginalInstigator, NewOwner, ReflectionParams.ParryAttemptId);
	}
	// Reflection inside an existing overlap does not emit another BeginOverlap.
	CollisionComponent->UpdateOverlaps();
	TArray<AActor*> OverlappingActors;
	CollisionComponent->GetOverlappingActors(OverlappingActors);
	for (AActor* Actor : OverlappingActors)
	{
		if (const auto* Cell = Cast<ARLEnergyCanister>(Actor); Cell && (Cell->CanReflectIntoSupply() || (IsExplosive() && !Cell->IsSupply())))
		{
			ContactComponent->ResolveProjectileContact(Actor);
			break;
		}
		if (auto* Overload = Actor->FindComponentByClass<URLBossOverloadComponent>())
		{
			if (Overload->TryAbsorb(this)) { break; }
		}
	}

	return true;
}

void ARLProjectile::ReturnForCleanup()
{
	if (!bIsActive) { return; }
	FeedbackComponent->SilenceReturn();
	ReturnToPool();
}

void ARLProjectile::ReturnToPool()
{
	if (!bIsActive || bIsFadingOut)
	{
		return;
	}

	if (IsReflected() && GetPlayerRicochets() > 0 && !FieldResponse->HasBankHit())
	{
		ReportBankAttempt(nullptr, nullptr);
	}
	bIsFadingOut = true;
	bCanBeReflected = false;
	GetWorldTimerManager().ClearTimer(LifetimeTimerHandle);
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Deactivate();
	VisualComponent->ResetReflectedAfterimages();
	VisualComponent->BeginFadeOut();
	SetActorTickEnabled(true);

	if (VisualComponent->HasImmediateFadeOut())
	{
		CompleteReturnToPool();
	}
}

void ARLProjectile::CompleteReturnToPool()
{
	if (!bIsActive)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (URLProjectilePoolSubsystem* PoolSubsystem =
			World->GetSubsystem<URLProjectilePoolSubsystem>())
		{
			if (PoolSubsystem->AdoptActiveProjectile(this)) { PoolSubsystem->ReleaseProjectile(this); }
			else { Destroy(); }
			return;
		}
	}

	Destroy();
}

void ARLProjectile::DeactivateForPool()
{
	const bool bWasActive = bIsActive;
	bIsActive = false;
	if (bWasActive) { FeedbackComponent->PlayPoolReturnEffect(ProjectileMesh); }
	OnMirrorSeed.Unbind();
	FanCounter.Reset();
	LaunchOrigin.Reset();
	TwinHitSpent.Reset();
	LaunchOriginSerial = 0;
	PairedVolley = 0;
	bOvercharged = false;
	bEscortCounter = false;
	bBossRallyShot = false;
	bTakenByBossMirror = false;
	LastPlayerParryAttempt.Invalidate();
	bIsFadingOut = false;
	bCoreBlast = false;
	bIsReflected = false;
	bCanBeReflected = true;
	SpecialComponent->ResetRuntimeState();
	RallyComponent->ResetRuntimeState();
	VisualComponent->ResetRuntimeState();
	ReflectionState.RemainingPierces = 0;
	ReflectionState.ReflectionChain = 0;
	ReflectionState.bWasPerfectParried = false;
	ReflectionState.bWasCloseRangeParried = false;
	ReflectionState.bWasOverdriveReflected = false;
	ActiveDefinition = nullptr;
	ProjectileMesh->SetRelativeScale3D(DefaultProjectileMeshScale);
	ProjectileMesh->SetVisibility(true, true);
	CollisionComponent->SetSphereRadius(DefaultCollisionRadius, false);
	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(LifetimeTimerHandle);

	if (AActor* OwningActor = GetOwner())
	{
		if (UPrimitiveComponent* OwnerRootComponent =
			Cast<UPrimitiveComponent>(OwningActor->GetRootComponent()))
		{
			OwnerRootComponent->IgnoreActorWhenMoving(this, false);
		}
	}

	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Deactivate();
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CollisionComponent->ClearMoveIgnoreActors();
	FieldResponse->RemoveMirrorGrowth(*this);
	SetActorHiddenInGame(true);
	SetOwner(nullptr);
	SetInstigator(nullptr);
}

void ARLProjectile::SetProjectileOwnerAndIgnore(AActor* NewOwner)
{
	if (AActor* PreviousOwner = GetOwner())
	{
		if (UPrimitiveComponent* PreviousOwnerRoot =
			Cast<UPrimitiveComponent>(PreviousOwner->GetRootComponent()))
		{
			PreviousOwnerRoot->IgnoreActorWhenMoving(this, false);
		}
	}

	SetOwner(NewOwner);
	CollisionComponent->ClearMoveIgnoreActors();
	if (NewOwner)
	{
		CollisionComponent->IgnoreActorWhenMoving(NewOwner, true);
		if (UPrimitiveComponent* NewOwnerRoot =
			Cast<UPrimitiveComponent>(NewOwner->GetRootComponent()))
		{
			NewOwnerRoot->IgnoreActorWhenMoving(this, true);
		}
	}
}

void ARLProjectile::CopyLaunchOrigin(ARLProjectile& Source)
{
	LaunchOrigin = Source.LaunchOrigin;
	LaunchOriginSerial = Source.LaunchOriginSerial;
	PairedVolley = Source.PairedVolley;
	if (!Source.TwinHitSpent && LaunchOrigin.IsValid())
	{
		auto* Practice = LaunchOrigin->FindComponentByClass<URLChamberPracticeComponent>();
		if (Cast<ARLCrossReturnBoss>(LaunchOrigin.Get()) || (Practice && Practice->IsAdvancedPair()))
		{
			Source.TwinHitSpent = MakeShared<bool>(false);
		}
	}
	TwinHitSpent = Source.TwinHitSpent;
}

bool ARLProjectile::TrySpendTwinHit()
{
	if (!TwinHitSpent) { return true; }
	if (*TwinHitSpent) { return false; }
	*TwinHitSpent = true;
	return true;
}

bool ARLProjectile::WasLaunchedBy(const AActor* Shooter) const
{
	if (!Shooter || LaunchOrigin.Get() != Shooter) { return false; }
	const auto* Enemy = Cast<ARLEnemyCharacter>(Shooter);
	return !Enemy || (Enemy->IsPoolActive() && Enemy->GetPoolActivationSerial() == LaunchOriginSerial);
}

bool ARLProjectile::GetLaunchOriginPresentation(FLinearColor& OutTint, FText& OutIcon) const
{
	if (bOvercharged && !bIsReflected)
	{
		OutTint = URLChamberPracticeComponent::OverchargeMagenta;
		OutIcon = FText::GetEmpty();
		return true;
	}
	const auto* Enemy = Cast<ARLEnemyCharacter>(LaunchOrigin.Get());
	if (!WasLaunchedBy(Enemy) || !Enemy->GetProjectileOriginTint(OutTint)) { return false; }
	OutIcon = Enemy->GetProjectileOriginIcon();
	return true;
}

void ARLProjectile::HoldForBossReturn()
{
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PauseMotion();
}

float ARLProjectile::GetDefinitionScale() const
{
	return ActiveDefinition ? FMath::Max(0.1f, ActiveDefinition->VisualScale) : 1.0f;
}

void ARLProjectile::Overcharge()
{
	if (bOvercharged || !bIsActive || bIsReflected) { return; }
	bOvercharged = true;
	ProjectileMesh->SetRelativeScale3D(DefaultProjectileMeshScale * (GetDefinitionScale() * 1.3f));
	SetProjectileSpeed(GetTravelSpeed() * 1.35f, GetActorForwardVector());
	VisualComponent->UpdateProjectileMaterial();
}

void ARLProjectile::HoldEscortCounter(ARLEnemyCharacter& Shooter)
{
	HoldForBossReturn();
	RestoreHostileOwnership(Shooter);
	bCanBeReflected = false;
	bEscortCounter = true;
	bOvercharged = true;
	LaunchOrigin = &Shooter;
	TwinHitSpent.Reset();
	PairedVolley = 0;
	LaunchOriginSerial = Shooter.GetPoolActivationSerial();
	FieldResponse->ResetForActivation(GetActorLocation());
	VisualComponent->ResetRuntimeState();
	ProjectileMesh->SetRelativeScale3D(DefaultProjectileMeshScale * GetDefinitionScale() * 1.3f);
	CollisionComponent->SetSphereRadius(DefaultCollisionRadius * GetDefinitionScale(), false);
	VisualComponent->ApplySpecialColor(FLinearColor(.62f, .07f, 1.f), 16.f);
	RestartLifetime(1.f);
}

void ARLProjectile::LaunchEscortCounter(const FVector& Direction, float Speed)
{
	VisualComponent->UpdateProjectileMaterial();
	ReleaseBossRallyShot(Direction, Speed);
}

void ARLProjectile::MarkBossRallyShot()
{
	bBossRallyShot = true;
	ProjectileMesh->SetRelativeScale3D(DefaultProjectileMeshScale * (GetDefinitionScale() * BossRallyMeshMultiplier));
	VisualComponent->UpdateProjectileMaterial();
}

void ARLProjectile::ReleaseBossRallyShot(const FVector& Direction, float Speed)
{
	bCanBeReflected = true;
	ProjectileMovement->SetUpdatedComponent(CollisionComponent);
	RestartLifetime(5.0f);
	SetProjectileSpeed(Speed, Direction);
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

bool ARLProjectile::ReturnFromBossRally(APawn& Boss, const FVector& Direction, float Speed)
{
	if (!bIsActive || bIsFadingOut || !bIsReflected || !bBossRallyShot || Direction.IsNearlyZero()) { return false; }
	RestoreHostileOwnership(Boss);
	FieldResponse->ResetForActivation(GetActorLocation());
	VisualComponent->ResetRuntimeState();
	MarkBossRallyShot();
	CollisionComponent->SetSphereRadius(DefaultCollisionRadius * GetDefinitionScale(), false);
	ReleaseBossRallyShot(Direction, Speed);
	return true;
}

void ARLProjectile::RestoreHostileOwnership(APawn& NewOwner)
{
	FieldResponse->ClearPlayerBanks();
	SetProjectileOwnerAndIgnore(&NewOwner);
	SetInstigator(&NewOwner);
	bCoreBlast = false;
	bIsReflected = false;
	CollisionComponent->SetCollisionResponseToChannel(URLEnemyShieldComponent::CollisionChannel, ECR_Ignore);
	bCanBeReflected = true;
	ReflectionState = FRLProjectileReflectionState();
	ExcludeParryAttempt(LastPlayerParryAttempt);
}

float ARLProjectile::GetTravelSpeed() const
{
	const float CurrentSpeed = ProjectileMovement->Velocity.Size();
	// A paused bomb keeps its last configured travel speed.
	return CurrentSpeed > UE_SMALL_NUMBER ? CurrentSpeed : ProjectileMovement->InitialSpeed;
}

void ARLProjectile::SetAimHeld(bool bHeld)
{
	bAimHeld = bHeld;
	if (bHeld)
	{
		GetWorldTimerManager().PauseTimer(LifetimeTimerHandle);
		CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ProjectileMovement->Deactivate();
	}
	else
	{
		GetWorldTimerManager().UnPauseTimer(LifetimeTimerHandle);
		ProjectileMovement->Activate();
		CollisionComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
}

void ARLProjectile::SetProjectileSpeed(float NewSpeed, const FVector& Direction)
{
	const FVector SafeDirection = Direction.GetSafeNormal();
	if (SafeDirection.IsNearlyZero())
	{
		return;
	}

	const float SafeSpeed = FMath::Max(1.0f, NewSpeed) * FieldResponse->GetSpeedMultiplier();
	SetActorRotation(SafeDirection.Rotation());
	ProjectileMovement->InitialSpeed = SafeSpeed;
	ProjectileMovement->MaxSpeed = SafeSpeed;
	ProjectileMovement->Velocity = SafeDirection * SafeSpeed;
	if (!ProjectileMovement->IsActive())
	{
		ProjectileMovement->Activate(true);
	}
	ProjectileMovement->UpdateComponentVelocity();
}

int32 ARLProjectile::GetPlayerRicochets() const
{
	return FieldResponse->GetPlayerRicochets();
}

float ARLProjectile::GetMirrorGrowthMultiplier() const
{
	return FieldResponse->GetMirrorGrowthMultiplier();
}

void ARLProjectile::ReportBankAttempt(APawn* Target, APawn* BlockingGuard) const
{
	if (!LastPlayerParryAttempt.IsValid()) { return; }
	auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (!Mode || Mode->GetRunState() != ERLRunState::PlayingRound ||
		Mode->GetCurrentChamberEncounter() != ERLChamberEncounter::Mirror) { return; }
	if (auto* Chamber = Mode->FindComponentByClass<URLLinearChamberComponent>())
	{
		Chamber->ObserveBankAttempt(LastPlayerParryAttempt, *this, Target, BlockingGuard);
	}
}

void ARLProjectile::NotifyPracticeRicochetHit(APawn& Target) const
{
	if (!IsReflected()) { return; }
	ReportBankAttempt(&Target, nullptr);
	FieldResponse->NotifyPracticeHit(Target);
}

static APawn* GetReflectingShieldOwner(AActor* Actor, UPrimitiveComponent* Surface)
{
	if (!Surface) { return nullptr; }
	if (Surface->ComponentHasTag(TEXT("RL.FixedGuard"))) { return Cast<APawn>(Actor); }
	auto* Boss = Cast<ARLDirectionalShieldBoss>(Actor);
	return Boss && Boss->IsFrontalShield(Surface) ? Boss : nullptr;
}

void ARLProjectile::HandleProjectileBounce(const FHitResult& Hit, const FVector& ImpactVelocity)
{
	if (!bIsActive || bIsFadingOut) { return; }
	APawn* HostileOwner = nullptr;
	if (auto* Mirror = Cast<ARLProjectileMirrorWall>(Hit.GetActor()))
	{
		HostileOwner = FieldResponse->ApplyMirrorBounce(*Mirror, Hit, ImpactVelocity, *ProjectileMovement, IsReflected());
	}
	else
	{
		HostileOwner = GetReflectingShieldOwner(Hit.GetActor(), Hit.GetComponent());
	}
	if (!IsReflected() || !HostileOwner) { return; }
	bTakenByBossMirror = Hit.GetActor() && Hit.GetActor()->IsA<ARLProjectileMirrorWall>() && HostileOwner->IsA<ARLDirectionalShieldBoss>();
	if (Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("RL.FixedGuard")))
	{
		ReportBankAttempt(nullptr, HostileOwner);
		const float Speed = ImpactVelocity.Size() * 1.3f;
		ProjectileMovement->MaxSpeed = Speed;
		ProjectileMovement->Velocity = ProjectileMovement->Velocity.GetSafeNormal() * Speed;
		ProjectileMovement->UpdateComponentVelocity();
	}
	RestoreHostileOwnership(*HostileOwner);
	VisualComponent->ResetRuntimeState();
	VisualComponent->UpdateProjectileMaterial();
	if (IsRallyProjectile()) { RallyComponent->SuspendTrackingAfterBounce(); }
}

bool ARLProjectile::IsOutsidePlayArea() const
{
	const FVector Location = GetActorLocation();
	if (CampaignPlayArea.bIsValid) { return !CampaignPlayArea.IsInside(FVector2D(Location)); }
	return FMath::Abs(Location.X - PlayAreaCenter.X) >
			FMath::Max(1.0f, PlayAreaHalfExtent.X) ||
		FMath::Abs(Location.Y - PlayAreaCenter.Y) >
			FMath::Max(1.0f, PlayAreaHalfExtent.Y);
}

void ARLProjectile::HandleProjectileHit(
	UPrimitiveComponent* HitComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (auto* Mirror = Cast<ARLProjectileMirrorWall>(OtherActor))
	{
		if (!Mirror->AllowsBounce(IsReflected()) || !FieldResponse->TryConsumeMirrorBounce(Mirror->GetBounceLimit()))
		{
			ProjectileMovement->bShouldBounce = false;
			ReturnToPool();
			return;
		}
		if (Hit.IsValidBlockingHit() && !IsReflected() && OnMirrorSeed.IsBound()
			&& OnMirrorSeed.Execute(*Mirror, Hit))
		{
			ProjectileMovement->bShouldBounce = false;
			ReturnToPool();
			return;
		}
		// SafeMove emits this hit before ProjectileMovement handles its remaining
		// substep. Let the engine reflect and sweep the rest, preserving ownership.
		Mirror->ConfigureBounce(ProjectileMovement);
		if (IsReflected() && Hit.bBlockingHit) { Mirror->PlayRicochetFeedback(Hit, ProjectileMovement->Velocity); }
		return;
	}
	if (GetReflectingShieldOwner(OtherActor, OtherComponent))
	{
		constexpr int32 ShieldBounceLimit = 4;
		if (!bIsActive || bIsFadingOut || !IsReflected() || !FieldResponse->TryConsumeMirrorBounce(ShieldBounceLimit))
		{
			ReturnToPool();
			return;
		}
		ProjectileMovement->bShouldBounce = true;
		ProjectileMovement->Bounciness = 1.0f;
		ProjectileMovement->Friction = 0.0f;
		ProjectileMovement->BounceVelocityStopSimulatingThreshold = 0.0f;
		return;
	}
	ProjectileMovement->bShouldBounce = false;
	if (bIsActive && !bIsFadingOut && !IsExplosive() && !IsGuardProjectile() && !IsRallyProjectile() &&
		(!ActiveDefinition || ActiveDefinition->Behavior == ERLProjectileBehavior::Normal))
	{
		GetWorld()->GetSubsystem<URLImpactMarks>()->AddHit(Hit, IsReflected());
	}
	const bool bDoor = OtherComponent && OtherComponent->ComponentHasTag(TEXT("RLChamberDoor"));
	ContactComponent->ResolveProjectileContact(OtherActor);
	// Resolve explosive damage first, then skip the remaining fade at a closed door.
	if (bDoor && bIsActive && bIsFadingOut) { CompleteReturnToPool(); }
}

void ARLProjectile::HandleProjectileOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (auto* Barrier = Cast<ARLAccelerationBarrier>(OtherActor))
	{
		Barrier->HandleProjectile(this, bFromSweep ? FVector(SweepResult.Location) : GetActorLocation());
		return;
	}
	if (IsValid(OtherActor))
	{
		if (auto* Overload = OtherActor->FindComponentByClass<URLBossOverloadComponent>())
		{
			// The aura is a sensor, never a normal enemy hit (including hostile bullets).
			if (Overload->OwnsVolume(OtherComponent))
			{
				Overload->TryAbsorb(this);
				return;
			}
		}
	}
	ContactComponent->ResolveProjectileContact(OtherActor);
}

void ARLProjectile::ConfigureAsExplosive()
{
	SpecialComponent->ConfigureAsExplosive();
}

bool ARLProjectile::IsGuardProjectile() const
{
	return SpecialComponent->IsGuardProjectile();
}

bool ARLProjectile::IsExplosive() const
{
	return SpecialComponent->IsExplosive();
}

bool ARLProjectile::IsRallyProjectile() const
{
	return RallyComponent->IsRallyProjectile();
}

float ARLProjectile::GetExplosionRadius() const
{
	return SpecialComponent->GetExplosionRadius();
}

float ARLProjectile::GetExplosiveFuseRemainingSeconds() const
{
	return SpecialComponent->GetFuseRemainingSeconds();
}

void ARLProjectile::ConfigureAsDelayedExplosive(AActor* TargetActor)
{
	SpecialComponent->ConfigureAsDelayedExplosive(TargetActor);
}

void ARLProjectile::ConfigureAsFake(AActor* TargetActor)
{
	SpecialComponent->ConfigureAsFake(TargetActor);
}

void ARLProjectile::ConfigureAsGuard()
{
	SpecialComponent->ConfigureAsGuard();
}

void ARLProjectile::ConfigureAsParrySplit()
{
	SpecialComponent->ConfigureAsParrySplit();
}

bool ARLProjectile::Detonate()
{
	return SpecialComponent->Detonate();
}

void ARLProjectile::ConfigureAsRally(
	AActor* FinalTarget,
	int32 InMaxRallies,
	float InSpeedMultiplierPerRally)
{
	RallyComponent->ConfigureAsRally(FinalTarget, InMaxRallies, InSpeedMultiplierPerRally);
}

void ARLProjectile::PauseMotion()
{
	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Deactivate();
}

void ARLProjectile::RestartLifetime(float Duration)
{
	GetWorldTimerManager().SetTimer(
		LifetimeTimerHandle, this, &ThisClass::ReturnToPool, Duration, false);
}

void ARLProjectile::NotifyExplosion(const FVector& Location, float Radius)
{
	FeedbackComponent->MarkExplosionPlayed();
	GetWorld()->GetSubsystem<URLImpactMarks>()->AddBlast(Location, Radius);
	OnExploded(Location, Radius);
}

bool ARLProjectile::TryConsumePierce(float AppliedDamage)
{
	if (!bIsReflected || ReflectionState.RemainingPierces <= 0 || AppliedDamage <= 0.0f)
	{
		return false;
	}
	--ReflectionState.RemainingPierces;
	return true;
}
