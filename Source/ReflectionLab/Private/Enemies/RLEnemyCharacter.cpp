#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyKitComponent.h"
#include "Player/Components/RLParryFeedbackComponent.h"
#include "Engine/DamageEvents.h"

#include "Animation/RLEnemyAnimInstance.h"
#include "Combat/RLProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Data/RLEnemyCombatRow.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLBossOverloadComponent.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLBossSummonComponent.h"
#include "Enemies/Components/RLPaperBurnComponent.h"
#include "Enemies/Components/RLEnemyFeedbackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLAssaultEnemyComponent.h"
#include "Enemies/Components/RLMirrorEnemyComponent.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Enemies/Components/RLEnemySpawnVisualComponent.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/RLEnemyAIController.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Player/Components/RLHealthComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ARLEnemyCharacter::ARLEnemyCharacter()
{
	static ConstructorHelpers::FObjectFinder<USoundBase> HitSoundFinder(
		TEXT("/Game/ReflectionLab/Audio/SFX/Combat/EnemyHit/SFX_EnemyHit.SFX_EnemyHit"));
	HitSound = HitSoundFinder.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DeathEffectShardMeshFinder(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	DeathEffectShardMesh = DeathEffectShardMeshFinder.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DeathEffectShardMaterialFinder(
		TEXT("/Game/ReflectionLab/Art/Materials/Projectiles/"
			 "MI_Projectile_Hostile.MI_Projectile_Hostile"));
	DeathEffectShardMaterial = DeathEffectShardMaterialFinder.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ShieldMeshFinder(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShieldMaterialFinder(
		TEXT("/Game/ReflectionLab/Art/Materials/Projectiles/"
			 "MI_Projectile_Reflected.MI_Projectile_Reflected"));

	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = ARLEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	GetMesh()->SetReceivesDecals(false);
	GetMesh()->SetAnimInstanceClass(URLEnemyAnimInstance::StaticClass());

	TrialKit = CreateDefaultSubobject<URLEnemyKitComponent>(TEXT("TrialKit"));
	HealthComponent = CreateDefaultSubobject<URLHealthComponent>(TEXT("HealthComponent"));
	AttackComponent = CreateDefaultSubobject<URLEnemyAttackComponent>(TEXT("AttackComponent"));
	EnemyMovementComponent = CreateDefaultSubobject<URLEnemyMovementComponent>(TEXT("EnemyMovementComponent"));
	ShieldComponent = CreateDefaultSubobject<URLEnemyShieldComponent>(TEXT("ShieldComponent"));
	FeedbackComponent = CreateDefaultSubobject<URLEnemyFeedbackComponent>(TEXT("FeedbackComponent"));
	SpawnVisualComponent = CreateDefaultSubobject<URLEnemySpawnVisualComponent>(TEXT("SpawnVisualComponent"));

	// Scene components stay actor-owned to preserve blueprint transforms and
	// avoid attachments to nested component templates.
	MuzzlePoint = CreateDefaultSubobject<USceneComponent>(TEXT("MuzzlePoint"));
	MuzzlePoint->SetupAttachment(GetRootComponent());

	ShieldVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldVisual"));
	ShieldVisual->SetupAttachment(GetRootComponent());
	ShieldVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldVisual->SetCanEverAffectNavigation(false);
	ShieldVisual->SetCastShadow(false);
	ShieldVisual->SetReceivesDecals(false);
	ShieldVisual->SetVisibility(false, true);
	ShieldCollision = CreateDefaultSubobject<USphereComponent>(TEXT("ShieldCollision"));
	ShieldCollision->SetupAttachment(ShieldVisual);
	ShieldCollision->InitSphereRadius(50.0f);
	ShieldCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldCollision->SetCollisionObjectType(URLEnemyShieldComponent::CollisionChannel);
	ShieldCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	ShieldCollision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	ShieldCollision->SetGenerateOverlapEvents(false);
	ShieldCollision->SetCanEverAffectNavigation(false);
	if (ShieldMeshFinder.Succeeded())
	{
		ShieldVisual->SetStaticMesh(ShieldMeshFinder.Object);
	}
	if (ShieldMaterialFinder.Succeeded())
	{
		ShieldVisual->SetMaterial(0, ShieldMaterialFinder.Object);
	}
}

void ARLEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();
	HealthComponent->OnHealthChanged.AddDynamic(this, &ThisClass::HandleHealthChanged);
	HealthComponent->OnDeath.AddDynamic(this, &ThisClass::HandleDeath);
	AttackComponent->OnFireShot.BindUObject(this, &ThisClass::Fire);
	AttackComponent->OnShotSpawned.BindUObject(FeedbackComponent.Get(), &URLEnemyFeedbackComponent::PlayShootAnimation);
	if (ShotChargeMaterial && GetNetMode() != NM_DedicatedServer)
	{
		FeedbackComponent->InitializeShotCharge(*AttackComponent, *MuzzlePoint, ShotChargeMaterial);
	}
	ConfigureEnemyComponents();
	SpawnVisualComponent->OnSpawnFinished.AddUObject(this, &ThisClass::HandleSpawnFinished);
	if (bIsPoolActive)
	{
		ShieldComponent->SetEmitter(UsesPersonalBarrier());
		BeginSpawnPresentation();
	}
}

void ARLEnemyCharacter::ConfigureEnemyComponents()
{
	FRLEnemyCombatRow Config;
	if (CombatConfig.DataTable && !CombatConfig.RowName.IsNone())
	{
		const FRLEnemyCombatRow* Row = CombatConfig.GetRow<FRLEnemyCombatRow>(
			TEXT("Enemy combat configuration"));
		if (Row) { Config = *Row; }
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Enemy combat config row '%s' could not be loaded for %s."),
				*CombatConfig.RowName.ToString(), *GetName());
		}
	}

	HealthComponent->InitializeHealth(FMath::Max(1.0f, Config.MaxHealth));
	if (!bIsPoolActive) { HealthComponent->ClearHealth(); }
	AttackComponent->Configure(Config, ProjectileClass, MuzzlePoint, bAutoStartFiring);
	EnemyMovementComponent->InitializeMovement();
	// Personal shields absorb one hit; their visual radius has no area-protection effect.
	ShieldComponent->Configure(ShieldVisual, ShieldCollision, ShieldVisualRadius, ShieldColor);

	FRLEnemyFeedbackSettings Feedback;
	Feedback.HitSound = HitSound;
	Feedback.HitSoundVolume = HitSoundVolume;
	Feedback.HitSoundPitchMin = HitSoundPitchMin;
	Feedback.HitSoundPitchMax = HitSoundPitchMax;
	Feedback.DeathEffectShardMesh = DeathEffectShardMesh;
	Feedback.DeathEffectShardMaterial = DeathEffectShardMaterial;
	Feedback.DeathEffectShardScale = DeathEffectShardScale;
	Feedback.DeathEffectRadius = DeathEffectRadius;
	Feedback.DeathEffectColor = DeathEffectColor;
	FeedbackComponent->Configure(Feedback);
}

void ARLEnemyCharacter::HandleHealthChanged(float NewHealth, float NewMaxHealth)
{
	// Compatibility mirror for existing blueprint readers, never the source of truth.
	CurrentHealth = NewHealth;
}

void ARLEnemyCharacter::HandleDeath()
{
	if (bIsPoolActive) { Die(); }
}

float ARLEnemyCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	return ReceiveDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser, false);
}

float ARLEnemyCharacter::TakeBatHit(float DamageAmount, APawn* Attacker)
{
	if (!IsValid(Attacker) || !Attacker->IsPlayerControlled()) { return 0.0f; }
	const bool bAssault = FindComponentByClass<URLAssaultEnemyComponent>() != nullptr;
	const float Applied = ReceiveDamage(DamageAmount, FDamageEvent(), Attacker->GetController(), Attacker, true);
	if (Applied > 0.f && IsPoolActive())
	{
		if (auto* Practice = FindComponentByClass<URLChamberPracticeComponent>()) { Practice->OnExposedBatHit(); }
	}
	if (bAssault && Applied > 0 && !IsPoolActive())
	{
		if (auto* Player = Cast<ARLPlayerCharacter>(Attacker)) { Player->GetDodgeRollComponent()->ResetCooldown(); }
	}
	return Applied;
}

float ARLEnemyCharacter::GetBatTargetRadius() const
{
	// The R01 optic is a separate BP sphere. The pawn capsule only covers its pedestal.
	static const FName OpticName(TEXT("OpticBody"));
	for (const auto* Component : GetComponents())
	{
		if (Component && Component->GetFName() == OpticName)
		{
			if (const auto* Optic = Cast<USphereComponent>(Component)) { return Optic->GetScaledSphereRadius(); }
		}
	}
	return 0.f;
}

bool ARLEnemyCharacter::ProvokeBatCounter()
{
	if (ShieldComponent->CanBatArmor())
	{
		ShieldComponent->HitRobotArmor(3, -GetActorForwardVector());
		UE_LOG(LogTemp, Display, TEXT("R05 cooling bat"));
		return true;
	}
	if (auto* Laser = FindComponentByClass<URLBossLaserComponent>(); Laser && Laser->IsPractice())
	{
		return Laser->RequestLaser();
	}
	return AttackComponent->ProvokeBatCounter();
}

bool ARLEnemyCharacter::TryGetBatHit(const APawn& Attacker, FHitResult& OutHit, bool bAllowCounter, bool* OutBlocked) const
{
	if (OutBlocked) { *OutBlocked = false; }
	if (!IsPoolActive() || IsSpawning() || bTutorialInvulnerable ||
		ShieldComponent->IsSupportProtected()) { return false; }
	const auto* Laser = bAllowCounter ? FindComponentByClass<URLBossLaserComponent>() : nullptr;
	if (ShieldComponent->IsEmitterActive() && (!bAllowCounter ||
		!(Laser && Laser->IsPractice() ? (ShieldComponent->CanBatArmor() || Laser->CanRequestLaser()) : AttackComponent->CanProvokeBatCounter())))
	{
		if (!bAllowCounter || !OutBlocked || !AttackComponent->CanShowBatBlock()) { return false; }
		*OutBlocked = true;
	}
	if (!CanReceiveCombatHit(nullptr, &Attacker)) { return false; }

	const FVector Start = Attacker.GetActorLocation();
	const FVector End = GetActorLocation();
	const FVector TowardEnemy = (End - Start).GetSafeNormal2D();
	constexpr float HalfAngle = 65.0f;
	const float TargetRadius = Laser && Laser->IsLaserHub() && ShieldComponent->IsEmitterActive()
		? ShieldComponent->GetShieldRadius() : GetBatTargetRadius();
	if (FVector::DistSquared2D(Start, End) > FMath::Square(BatStrikeRange + TargetRadius) ||
		FVector::DotProduct(Attacker.GetActorForwardVector().GetSafeNormal2D(), TowardEnemy) <
			FMath::Cos(FMath::DegreesToRadians(HalfAngle)))
	{
		return false;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(BatStrike), false, &Attacker);
	Query.AddIgnoredActor(this);
	if (TargetRadius > 0.f)
	{
		// Projectiles block WorldStatic for wall impacts. They must not occlude a swing at the optic.
		TArray<FHitResult> Hits;
		GetWorld()->LineTraceMultiByObjectType(Hits, Start, End, FCollisionObjectQueryParams::AllObjects, Query);
		for (const FHitResult& Hit : Hits)
		{
			const auto* Component = Hit.GetComponent();
			if (Component && Component->GetCollisionResponseToChannel(ECC_WorldStatic) == ECR_Block &&
				!Cast<ARLProjectile>(Hit.GetActor())) { return false; }
		}
	}
	else if (GetWorld()->LineTraceTestByChannel(Start, End, ECC_WorldStatic, Query)) { return false; }

	OutHit.ImpactNormal = -TowardEnemy;
	OutHit.ImpactPoint = End + OutHit.ImpactNormal * (FMath::Max(GetSimpleCollisionRadius(), TargetRadius) + 4.0f) + FVector(0, 0, 24);
	return true;
}

float ARLEnemyCharacter::ReceiveDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser, bool bBatHit)
{
	const ARLProjectile* Projectile = Cast<ARLProjectile>(DamageCauser);
	const bool bReflectedRally = Projectile && Projectile->IsReflected() && Projectile->IsRallyProjectile();
	auto RejectDamage = [this, DamageAmount, DamageCauser, bReflectedRally](const TCHAR* Reason)
	{
		if (bReflectedRally)
		{
			UE_LOG(LogTemp, Display,
				TEXT("[RallyDamage] rejected=%s enemy=%s projectile=%s requested=%.3f health=%.3f active=%d tutorialInvulnerable=%d"),
				Reason, *GetName(), *GetNameSafe(DamageCauser), DamageAmount,
				HealthComponent->GetCurrentHealth(), bIsPoolActive, bTutorialInvulnerable);
		}
		return 0.0f;
	};
	if (!bIsPoolActive) { return RejectDamage(TEXT("InactiveEnemy")); }
	if (IsSpawning()) { return RejectDamage(TEXT("SpawningEnemy")); }
	if (bTutorialInvulnerable)
	{
		if (Projectile && Projectile->IsReflected() && Projectile->WasAimedReturn()) { ++TutorialAimHits; }
		if (bTutorialShieldPractice && Projectile && Projectile->IsReflected()) { TryAbsorbReflectedProjectile(Projectile->GetVelocity()); }
		return RejectDamage(TEXT("TutorialInvulnerability"));
	}
	if (bRequiresBatHit && !bBatHit) { return RejectDamage(TEXT("RequiresBatHit")); }
	if (HealthComponent->IsDead()) { return RejectDamage(TEXT("DeadEnemy")); }
	if (ShieldComponent->IsSupportProtected()) { return RejectDamage(TEXT("SupportProtection")); }
	if (!FMath::IsFinite(DamageAmount) || DamageAmount <= 0.0f) { return RejectDamage(TEXT("InvalidDamage")); }
	if (!CanReceiveCombatHit(Projectile, bBatHit ? Cast<APawn>(DamageCauser) : nullptr)) { return 0.0f; }
	if (Projectile) { Projectile->NotifyPracticeRicochetHit(*this); }
	if (ShieldComponent->IsEmitterActive())
	{
		if (Projectile && Projectile->IsReflected()) { TryAbsorbReflectedProjectile(Projectile->GetVelocity(), Projectile); }
		return RejectDamage(TEXT("Shield"));
	}

	const float AppliedDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	// Super broadcasts damage events; a listener may have returned the enemy to the pool.
	if (!bIsPoolActive || HealthComponent->IsDead()) { return RejectDamage(TEXT("DamageEventChangedEnemy")); }
	if (!FMath::IsFinite(AppliedDamage) || AppliedDamage <= 0.0f) { return RejectDamage(TEXT("NoAppliedDamage")); }

	if (bTutorialShieldPractice && bBatHit)
	{
		bTutorialShieldPractice = false;
		bRequiresBatHit = false;
	}
	const float PreviousHealth = HealthComponent->GetCurrentHealth();
	DeathDirection = Projectile && !Projectile->IsExplosive() ? Projectile->GetVelocity().GetSafeNormal2D() : FVector::ZeroVector;
	if (DeathDirection.IsNearlyZero() && DamageCauser)
	{
		DeathDirection = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal2D();
	}
	bBatFinisher = bBatHit && AppliedDamage >= PreviousHealth;
	FeedbackComponent->PlayBodyHit(DeathDirection, Projectile, bBatHit, AppliedDamage >= PreviousHealth);
	ApplyCombatDamage(AppliedDamage);
	if (bReflectedRally)
	{
		UE_LOG(LogTemp, Display, TEXT("[RallyDamage] enemy=%s projectile=%s applied=%.3f health=%.3f->%.3f active=%d"),
			*GetName(), *GetNameSafe(DamageCauser), AppliedDamage,
			PreviousHealth, HealthComponent->GetCurrentHealth(), bIsPoolActive);
	}
	return AppliedDamage;
}

void ARLEnemyCharacter::ApplyCombatDamage(float DamageAmount)
{
	HealthComponent->ApplyDamage(DamageAmount);
}

void ARLEnemyCharacter::ApplyDifficultyPhase(const FRLDifficultyPhase& DifficultyPhase)
{
	AttackComponent->ApplyDifficultyPhase(DifficultyPhase);
}

void ARLEnemyCharacter::ApplyWaveDefinition(const FRLWaveDefinition& WaveDefinition)
{
	AttackComponent->ApplyWaveDefinition(WaveDefinition);
}

void ARLEnemyCharacter::StartFiring()
{
	AttackComponent->StartFiring();
}

void ARLEnemyCharacter::StopFiring()
{
	AttackComponent->StopFiring();
}

bool ARLEnemyCharacter::IsPreparingShot() const
{
	return bIsPoolActive && AttackComponent && AttackComponent->IsPreparingShot();
}

void ARLEnemyCharacter::Fire()
{
	AttackComponent->Fire();
}

void ARLEnemyCharacter::SetTutorialMovementLocked(bool bLocked)
{
	EnemyMovementComponent->SetTutorialMovementLocked(bLocked);
}

void ARLEnemyCharacter::SetTutorialCombatControlled(bool bControlled)
{
	AttackComponent->SetTutorialCombatControlled(bControlled);
}

void ARLEnemyCharacter::SetTutorialInvulnerable(bool bInvulnerable)
{
	bTutorialInvulnerable = bInvulnerable;
}

void ARLEnemyCharacter::SetTutorialShieldPractice(bool bEnabled)
{
	bTutorialShieldPractice = bEnabled;
	if (bEnabled) { SetShieldEmitter(true); }
}

bool ARLEnemyCharacter::FireTutorialProjectile(URLProjectileDefinitionDataAsset* ProjectileDefinition)
{
	return AttackComponent->FireTutorialProjectile(ProjectileDefinition);
}

ARLExpandingRingAttack* ARLEnemyCharacter::PrepareScriptedRingAttack()
{
	return AttackComponent->PrepareScriptedRingAttack();
}

void ARLEnemyCharacter::SetShieldEmitter(bool bEnabled)
{
	ShieldComponent->SetEmitter(bEnabled);
}

bool ARLEnemyCharacter::IsShieldEmitterActive() const
{
	return ShieldComponent->IsEmitterActive();
}

bool ARLEnemyCharacter::TryAbsorbReflectedProjectile(const FVector& Incoming, const ARLProjectile* /*Shot*/)
{
	if (IsSpawning() || (bTutorialInvulnerable && !bTutorialShieldPractice)) { return false; }
	if (const auto* Practice = FindComponentByClass<URLChamberPracticeComponent>(); Practice && Practice->IsBarrierLocked())
	{
		return true;
	}
	return ShieldComponent->TryAbsorbReflectedProjectile(Incoming);
}

bool ARLEnemyCharacter::TryHandleReflectedProjectile(ARLProjectile& Projectile)
{
	if (auto* Practice = FindComponentByClass<URLChamberPracticeComponent>()) { return Practice->HandleProjectile(Projectile); }
	if (!AttackComponent->IsOvercharged()) { return false; }
	// Holding the shot changes its owner and location.
	auto* Player = Projectile.GetInstigator();
	const FVector Impact = Projectile.GetActorLocation();
	if (!AttackComponent->TryCounterShot(Projectile)) { return false; }
	PlayOverloadShieldHit(Player, Impact, .75f);
	return true;
}

void ARLEnemyCharacter::PlayOverloadShieldHit(APawn* Player, const FVector& Impact, float Pitch)
{
	if (!Player) { return; }
	if (auto* Feedback = Player->FindComponentByClass<URLParryFeedbackComponent>())
	{
		Feedback->PlayBarrierHit(*this, (Impact - GetActorLocation()).GetSafeNormal2D(), true, Pitch);
	}
}

bool ARLEnemyCharacter::GetProjectileOriginTint(FLinearColor& OutTint) const
{
	const auto* Practice = FindComponentByClass<URLChamberPracticeComponent>();
	return Practice && Practice->GetProjectileTint(OutTint);
}

FText ARLEnemyCharacter::GetProjectileOriginIcon() const
{
	const auto* Practice = FindComponentByClass<URLChamberPracticeComponent>();
	return Practice ? Practice->GetProjectileIcon() : FText::GetEmpty();
}

void ARLEnemyCharacter::Die()
{
	if (auto* Laser = FindComponentByClass<URLBossLaserComponent>(); Laser && Laser->IsPractice()) { Laser->PassModules(); }
	if (auto* Mirror = FindComponentByClass<URLMirrorEnemyComponent>()) { Mirror->OnKilled(); }
	if (auto* Assault = FindComponentByClass<URLAssaultEnemyComponent>()) { Assault->OnKilled(); }
	if (auto* Practice = FindComponentByClass<URLChamberPracticeComponent>()) { Practice->OnDefeated(); }
	URLEnemyPoolSubsystem* Pool = GetWorld()->GetSubsystem<URLEnemyPoolSubsystem>();
	if ((DeathParts.IsEmpty() && TrialKit->ActiveParts().IsEmpty()) || !Pool || !Pool->ScatterParts(*GetMesh(), DeathParts, DeathDirection))
	{
		FeedbackComponent->SpawnDeathEffect();
	}
	ReturnToPool();
}

void ARLEnemyCharacter::ReturnToPool()
{
	if (!bIsPoolActive)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (URLEnemyPoolSubsystem* PoolSubsystem =
			World->GetSubsystem<URLEnemyPoolSubsystem>())
		{
			if (PoolSubsystem->AdoptActiveEnemy(this)) { PoolSubsystem->ReleaseEnemy(this); }
			else { Destroy(); }
			return;
		}
	}

	Destroy();
}

void ARLEnemyCharacter::ResetOptionalCombatComponents()
{
	if (auto* Burn = FindComponentByClass<URLPaperBurnComponent>()) { Burn->Cancel(); }
	if (auto* Summon = FindComponentByClass<URLBossSummonComponent>()) { Summon->Reset(); }
	if (auto* Charge = FindComponentByClass<URLBossChargeComponent>()) { Charge->Cancel(); }
	if (auto* Laser = FindComponentByClass<URLBossLaserComponent>()) { Laser->ResetPractice(); Laser->Cancel(); }
	if (auto* Overload = FindComponentByClass<URLBossOverloadComponent>()) { Overload->Reset(); }
}

void ARLEnemyCharacter::ActivateFromPool(const FTransform& SpawnTransform)
{
	++PoolActivationSerial;
	DeathDirection = FVector::ZeroVector;
	bBatFinisher = false;
	ResetOptionalCombatComponents();
	// Reset attack timers before making this instance active again.
	AttackComponent->StopFiring();
	SpawnVisualComponent->CancelSpawn();
	FeedbackComponent->ResetCombatAnimation();
	SetActorEnableCollision(false);
	SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
	// Restore gameplay state before the spawn presentation eventually enables collision.
	bIsPoolActive = true;
	TutorialAimHits = 0;
	bTutorialInvulnerable = false;
	bTutorialShieldPractice = false;
	bRequiresBatHit = false;
	HealthComponent->InitializeHealth(HealthComponent->GetMaxHealth());
	ShieldComponent->SetSupportSource(nullptr);
	ShieldComponent->SetEmitter(UsesPersonalBarrier());
	SetActorHiddenInGame(false);
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	BeginSpawnPresentation();
	// An immediate overlap may have killed and returned this instance to the pool.
	if (!bIsPoolActive) { return; }
	SetActorTickEnabled(true);
}

bool ARLEnemyCharacter::IsSpawning() const
{
	return SpawnVisualComponent->IsSpawning();
}

void ARLEnemyCharacter::BeginSpawnPresentation()
{
	SetActorEnableCollision(false);
	EnemyMovementComponent->ActivateForPool();
	if (TrialKit->Meshes.Contains(TEXT("Chassis"))) { TrialKit->Equip(ERLEnemyKit::Laser); }
	if (SpawnVisualComponent->StartSpawn(GetMesh()))
	{
		ShieldComponent->UpdateVisual();
		// Reset pool combat state now, before tutorial/wave setup can override it.
		AttackComponent->ActivateForPool();
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
	}
	else
	{
		HandleSpawnFinished();
		if (bIsPoolActive) { AttackComponent->ActivateForPool(); }
	}
}

void ARLEnemyCharacter::HandleSpawnFinished()
{
	if (!bIsPoolActive) { return; }
	EnemyMovementComponent->ResumeAfterSpawn();
	ShieldComponent->UpdateVisual();
	ShieldComponent->BeginSpawnReveal();
	SetActorEnableCollision(true);
	if (bIsPoolActive) { AttackComponent->StartFiring(); }
}

void ARLEnemyCharacter::DeactivateForPool()
{
	TrialKit->ResetKit();
	if (auto* MirrorRole = FindComponentByClass<URLMirrorEnemyComponent>())
	{
		MirrorRole->DestroyComponent();
		ShieldComponent->SetPersonalColor(ShieldColor);
	}
	if (auto* Assault = FindComponentByClass<URLAssaultEnemyComponent>())
	{
		Assault->DestroyComponent();
		ShieldComponent->SetPersonalColor(ShieldColor);
	}
	if (auto* Practice = FindComponentByClass<URLChamberPracticeComponent>())
	{
		Practice->DestroyComponent();
		ShieldComponent->SetPersonalColor(ShieldColor);
	}
	ShieldComponent->ResetSupply();
	ShieldComponent->SetPersonalColor(ShieldColor);
	ShieldComponent->SetSupportSource(nullptr);
	ResetOptionalCombatComponents();
	SpawnVisualComponent->CancelSpawn();
	AttackComponent->DeactivateForPool();
	FeedbackComponent->ResetCombatAnimation();
	bIsPoolActive = false;
	bTutorialInvulnerable = false;
	bTutorialShieldPractice = false;
	bRequiresBatHit = false;
	HealthComponent->ClearHealth();
	ShieldComponent->SetEmitter(false);
	EnemyMovementComponent->DeactivateForPool();
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}
