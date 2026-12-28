#include "Combat/RLProjectileExplosionComponent.h"
#include "Framework/RLPlaytest.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Combat/RLProjectileFeedbackComponent.h"
#include "Combat/RLBreakableWall.h"
#include "Combat/RLEnergyCanister.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Engine/OverlapResult.h"
#include "Combat/RLProjectile.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Combat/RLProjectileVisualComponent.h"
#include "Combat/RLProjectileRallyComponent.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLExplosionVisual.h"
#include "Combat/RLVFXPoolSubsystem.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

namespace
{
	const FName SpecialProjectileColorParameterName(TEXT("ProjectileColor"));
	const FName SpecialEmissiveIntensityParameterName(TEXT("EmissiveIntensity"));
}

URLProjectileExplosionComponent::URLProjectileExplosionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}
void URLProjectileExplosionComponent::ApplyDefinitionSettings(const URLProjectileDefinitionDataAsset& Definition)
{
	bExplodesOnEnemyImpact = Definition.bExplodesOnEnemyImpact;

	Settings.ExplosiveSpeedMultiplier = FMath::Clamp(Definition.ExplosiveSpeedMultiplier, 0.1f, 1.0f);
	Settings.ExplosiveVisualScale = FMath::Max(1.0f, Definition.ExplosiveVisualScale);
	Settings.ExplosiveFuseDuration = FMath::Max(0.1f, Definition.ExplosiveFuseDuration);
	const URLProjectileDefinitionDataAsset& ExplosionDefinition =
		Definition.EnemyImpactExplosionDefinition
			? *Definition.EnemyImpactExplosionDefinition
			: Definition;
	Settings.ExplosionRadius = FMath::Max(1.0f, ExplosionDefinition.ExplosionRadius);
	ReflectedExplosionRadius = FMath::Max(1.0f, ExplosionDefinition.ReflectedExplosionRadius);
	Settings.ExplosionDamage = FMath::Max(0.0f, ExplosionDefinition.ExplosionDamage);
	Settings.ExplosionSound = ExplosionDefinition.ExplosionSound;
	Settings.ExplosionSoundVolume = FMath::Clamp(
		ExplosionDefinition.ExplosionSoundVolume,
		0.0f,
		2.0f);
	ExplosionVFX = ExplosionDefinition.ExplosionVFX;
	ExplosionVFXScale = FMath::Clamp(ExplosionDefinition.ExplosionVFXScale, 0.1f, 5.0f);
	Settings.ExplosiveBlinkStartInterval = FMath::Max(0.01f, Definition.ExplosiveBlinkStartInterval);
	Settings.ExplosiveBlinkEndInterval = FMath::Max(0.01f, Definition.ExplosiveBlinkEndInterval);
	Settings.ExplosiveBaseColor = Definition.ExplosiveBaseColor;
	Settings.ExplosiveDecalColor = ExplosionDefinition.ExplosiveDecalColor;
	Settings.ExplosiveWarningColor = Definition.ExplosiveWarningColor;
	Settings.ExplosiveBaseEmissiveIntensity = FMath::Max(0.0f, Definition.ExplosiveBaseEmissiveIntensity);
	Settings.ExplosiveWarningEmissiveIntensity = FMath::Max(0.0f, Definition.ExplosiveWarningEmissiveIntensity);

	Settings.DelayedExplosiveTriggerDistance = FMath::Max(1.0f, Definition.DelayedExplosiveTriggerDistance);
	Settings.DelayedExplosivePauseDuration = FMath::Max(0.0f, Definition.DelayedExplosivePauseDuration);
	Settings.DelayedExplosiveResumeSpeedMultiplier = FMath::Max(0.1f, Definition.DelayedExplosiveResumeSpeedMultiplier);
}

void URLProjectileExplosionComponent::InitializeFeedback()
{
	static USoundConcurrency* SharedExplosionSoundConcurrency = nullptr;
	if (!SharedExplosionSoundConcurrency)
	{
		SharedExplosionSoundConcurrency = NewObject<USoundConcurrency>(
			GetTransientPackage(), TEXT("RLExplosionSoundConcurrency"));
		if (!SharedExplosionSoundConcurrency)
		{
			return;
		}
		SharedExplosionSoundConcurrency->AddToRoot();
		SharedExplosionSoundConcurrency->Concurrency.MaxCount = 3;
		SharedExplosionSoundConcurrency->Concurrency.bLimitToOwner = false;
		SharedExplosionSoundConcurrency->Concurrency.ResolutionRule =
			EMaxConcurrentResolutionRule::StopQuietest;
		SharedExplosionSoundConcurrency->Concurrency.RetriggerTime = 0.06f;
	}
	ExplosionSoundConcurrency = SharedExplosionSoundConcurrency;
}

void URLProjectileExplosionComponent::ConfigureAsExplosive()
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!Projectile->IsPoolActive())
	{
		return;
	}

	Projectile->SetParryEnabled(true);
	bIsExplosive = true;
	Projectile->GetVisualComponent()->UpdateProjectileMaterial();
	bIsDelayedExplosive = false;
	Projectile->GetRallyComponent()->DisableRally(true);
	ExplosiveElapsedTime = 0.0f;
	ExplosiveNextBlinkTime = FMath::Max(0.01f, Settings.ExplosiveBlinkStartInterval);
	bExplosiveBlinkWarning = false;
	Projectile->GetVisualMesh()->SetVisibility(true, true);
	Projectile->GetVisualMesh()->SetRelativeScale3D(
		Projectile->GetDefaultVisualScale() * FMath::Max(1.0f, Settings.ExplosiveVisualScale));
	Projectile->GetCollisionSphere()->SetGenerateOverlapEvents(true);
	Projectile->GetCollisionSphere()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Projectile->GetCollisionSphere()->SetSphereRadius(
		Projectile->GetDefaultCollisionRadius() * FMath::Sqrt(FMath::Max(1.0f, Settings.ExplosiveVisualScale)),
		false);
	ApplyExplosiveBlinkColor(false);
	Projectile->SetProjectileSpeed(
		Projectile->GetBaseSpeed() * FMath::Clamp(Settings.ExplosiveSpeedMultiplier, 0.1f, 1.0f),
		Projectile->GetActorForwardVector());
	Projectile->RestartLifetime(FMath::Max(Projectile->GetLifetimeSeconds(), Settings.ExplosiveFuseDuration + 0.5f));
	Projectile->SetActorTickEnabled(true);
}

void URLProjectileExplosionComponent::ConfigureAsDelayedExplosive(AActor* TargetActor)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!Projectile->IsPoolActive() || !IsValid(TargetActor))
	{
		return;
	}

	ConfigureAsExplosive();
	bIsDelayedExplosive = true;
	bDelayedExplosivePaused = false;
	bDelayedExplosiveResumed = false;
	DelayedExplosivePauseElapsedTime = 0.0f;
	DelayedExplosiveTarget = TargetActor;
}

bool URLProjectileExplosionComponent::Detonate()
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!Projectile->IsPoolActive() || !bIsExplosive)
	{
		return false;
	}

	Explode();
	return true;
}

void URLProjectileExplosionComponent::UpdateExplosive(float DeltaTime)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	ExplosiveElapsedTime += FMath::Max(0.0f, DeltaTime);
	const float FuseDuration = FMath::Max(0.1f, Settings.ExplosiveFuseDuration);
	if (ExplosiveElapsedTime >= FuseDuration)
	{
		Explode();
		return;
	}

	if (ExplosiveElapsedTime < ExplosiveNextBlinkTime)
	{
		return;
	}

	bExplosiveBlinkWarning = !bExplosiveBlinkWarning;
	ApplyExplosiveBlinkColor(bExplosiveBlinkWarning);
	const float FuseAlpha = FMath::Clamp(ExplosiveElapsedTime / FuseDuration, 0.0f, 1.0f);
	const float BlinkInterval = FMath::Lerp(
		FMath::Max(0.01f, Settings.ExplosiveBlinkStartInterval),
		FMath::Max(0.01f, Settings.ExplosiveBlinkEndInterval),
		FuseAlpha * FuseAlpha);
	ExplosiveNextBlinkTime = ExplosiveElapsedTime + BlinkInterval;
}

void URLProjectileExplosionComponent::RefreshExplosiveMaterial()
{
	if (!bIsExplosive) { return; }
	auto* Projectile = CastChecked<ARLProjectile>(GetOwner());
	ExplosiveMaterialInstance = Projectile->GetVisualMesh()->CreateDynamicMaterialInstance(0);
	ApplyExplosiveBlinkColor(bExplosiveBlinkWarning);
}

void URLProjectileExplosionComponent::ApplyExplosiveBlinkColor(bool bUseWarningColor)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!ExplosiveMaterialInstance)
	{
		return;
	}

	ExplosiveMaterialInstance->SetVectorParameterValue(
		SpecialProjectileColorParameterName,
		Projectile->IsReflected()
			? (bUseWarningColor ? FLinearColor::White : FLinearColor(0.1f, 0.85f, 1.0f))
			: (bUseWarningColor ? Settings.ExplosiveWarningColor : Settings.ExplosiveBaseColor));
	ExplosiveMaterialInstance->SetScalarParameterValue(
		SpecialEmissiveIntensityParameterName,
		bUseWarningColor
			? FMath::Max(0.0f, Settings.ExplosiveWarningEmissiveIntensity)
			: FMath::Max(0.0f, Settings.ExplosiveBaseEmissiveIntensity));
}

void URLProjectileExplosionComponent::UpdateDelayedExplosive(float DeltaTime)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!bIsDelayedExplosive || bDelayedExplosiveResumed)
	{
		return;
	}

	AActor* TargetActor = DelayedExplosiveTarget.Get();
	if (!IsValid(TargetActor))
	{
		bIsDelayedExplosive = false;
		return;
	}

	if (!bDelayedExplosivePaused)
	{
		if (FVector::DistSquared2D(Projectile->GetActorLocation(), TargetActor->GetActorLocation()) >
			FMath::Square(FMath::Max(1.0f, Settings.DelayedExplosiveTriggerDistance)))
		{
			return;
		}

		bDelayedExplosivePaused = true;
		DelayedExplosivePauseElapsedTime = 0.0f;
		Projectile->PauseMotion();
		return;
	}

	DelayedExplosivePauseElapsedTime += FMath::Max(0.0f, DeltaTime);
	if (DelayedExplosivePauseElapsedTime < FMath::Max(0.0f, Settings.DelayedExplosivePauseDuration))
	{
		return;
	}

	bDelayedExplosivePaused = false;
	bDelayedExplosiveResumed = true;
	const FVector ResumeDirection =
		(TargetActor->GetActorLocation() - Projectile->GetActorLocation()).GetSafeNormal();
	Projectile->SetProjectileSpeed(
		Projectile->GetBaseSpeed() * FMath::Max(0.1f, Settings.DelayedExplosiveResumeSpeedMultiplier),
		ResumeDirection);
}

void URLProjectileExplosionComponent::Explode()
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	TriggerExplosion(!Projectile->IsReflected(), Projectile->IsReflected());
}

void URLProjectileExplosionComponent::TriggerExplosion(bool bDamagePlayer, bool bDamageEnemies, ARLExplosiveBossPart* HitBossPart)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!Projectile->IsPoolActive() || Projectile->IsFadingOut())
	{
		return;
	}

	const FVector ExplosionLocation = Projectile->GetActorLocation();
	const float BlastRadius = FMath::Max(1.0f, Settings.ExplosionRadius);
	if (ExplosionVFX)
	{
		if (URLVFXPoolSubsystem* VFXPool = Projectile->GetWorld()->GetSubsystem<URLVFXPoolSubsystem>())
		{
			VFXPool->PlaySystemAtLocation(
				ExplosionVFX,
				ExplosionLocation,
				FRotator::ZeroRotator,
				FVector(ExplosionVFXScale));
		}
	}
	SpawnExplosionVisual(ExplosionLocation, BlastRadius);
	Projectile->NotifyExplosion(ExplosionLocation, BlastRadius);
	// Check the active objective before the blast. Boss parts also derive from ARLBreakableWall.
	ARLBreakableWall* Objective = nullptr;
	if (const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
		Mode && Projectile->IsExplosive() && Mode->CampaignDialogue && Mode->IsLinearCampaign() && Mode->GetCurrentRoundNumber() == 1 && !Mode->GetChamberBoss())
	{
		const auto* Room = Mode->FindComponentByClass<URLLinearChamberComponent>();
		auto* Wall = Room ? Room->VeraWall.Get() : nullptr;
		if (Wall && Wall->GetRemainingHealth() > 0) { Objective = Wall; }
	}
	bool bBossShieldRuptured = false;
	if (Projectile->IsReflected() && Projectile->IsExplosive())
	{
		TArray<FOverlapResult> Overlaps;
		Projectile->GetWorld()->OverlapMultiByObjectType(Overlaps, ExplosionLocation, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(BlastRadius));
		ARLExplosiveBossPart* ClosestPart = nullptr;
		double ClosestDistanceSquared = TNumericLimits<double>::Max();
		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (auto* Cell = Cast<ARLEnergyCanister>(Overlap.GetActor()))
			{
				Cell->Prime();
				continue;
			}
			auto* Wall = Cast<ARLBreakableWall>(Overlap.GetActor());
			if (!IsValid(Wall) || Wall->GetRemainingHealth() <= 0) { continue; }
			auto* Part = Cast<ARLExplosiveBossPart>(Wall);
			if (!Part)
			{
				Wall->HitByExplosion(ExplosionLocation);
				continue;
			}
			if (HitBossPart) { continue; }

			const auto* Collider = Part->GetCollisionComponent();
			FVector ClosestPoint;
			const float CollisionDistance = Collider->GetClosestPointOnCollision(ExplosionLocation, ClosestPoint);
			const double DistanceSquared = CollisionDistance >= 0.0f
				? FMath::Square(static_cast<double>(CollisionDistance))
				: FVector::DistSquared(ExplosionLocation, Collider->Bounds.GetBox().GetClosestPointTo(ExplosionLocation));
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestPart = Part;
				ClosestDistanceSquared = DistanceSquared;
			}
		}
		ARLExplosiveBossPart* DamagedPart = HitBossPart ? HitBossPart : ClosestPart;
		if (IsValid(DamagedPart))
		{
			const auto* Boss = Cast<ARLEnemyCharacter>(DamagedPart->GetOwner());
			const bool bHadShield = Boss && Boss->IsShieldEmitterActive();
			const int32 PreviousPartHealth = DamagedPart->GetRemainingHealth();
			DamagedPart->HitByExplosion(ExplosionLocation);
			if (IsValid(DamagedPart) && DamagedPart->GetRemainingHealth() < PreviousPartHealth)
			{
				FRLPlaytest::Event(this, TEXT("explosive_part_hit"));
			}
			bBossShieldRuptured = bHadShield && IsValid(Boss) && !Boss->IsShieldEmitterActive();
		}
	}
	if (IsValid(Objective)) { Objective->RecordBombResult(); }
	if (Settings.ExplosionSound)
	{
		// Leave room for the shield rupture cue on the blast that exposes the core.
		const float VolumeScale = bBossShieldRuptured ? 0.20f : 1.0f;
		UGameplayStatics::PlaySoundAtLocation(
			Projectile,
			Settings.ExplosionSound,
			ExplosionLocation,
			FRotator::ZeroRotator,
			FMath::Max(0.0f, Settings.ExplosionSoundVolume) * VolumeScale,
			1.0f,
			0.0f,
			nullptr,
			ExplosionSoundConcurrency,
			Projectile);
	}
	ApplyExplosionDamage(ExplosionLocation, BlastRadius, bDamagePlayer, bDamageEnemies);

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Projectile explosion at %s with radius %.1f. PlayerDamage=%s EnemyDamage=%s"),
		*ExplosionLocation.ToCompactString(),
		BlastRadius,
		bDamagePlayer ? TEXT("true") : TEXT("false"),
		bDamageEnemies ? TEXT("true") : TEXT("false"));
	Projectile->ReturnToPool();
}

void URLProjectileExplosionComponent::ApplyExplosionDamage(
	const FVector& ExplosionLocation,
	float BlastRadius,
	bool bDamagePlayer,
	bool bDamageEnemies)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (bDamagePlayer)
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(Projectile, 0))
		{
			if (FVector::DistSquared(PlayerPawn->GetActorLocation(), ExplosionLocation) <=
				FMath::Square(BlastRadius))
			{
				Projectile->GetContactComponent()->ApplyDamageToActor(PlayerPawn, Settings.ExplosionDamage * Projectile->GetMirrorGrowthMultiplier());
			}
		}
	}

	if (bDamageEnemies)
	{
		for (TActorIterator<ARLEnemyCharacter> Iterator(Projectile->GetWorld()); Iterator; ++Iterator)
		{
			ARLEnemyCharacter* Enemy = *Iterator;
			if (!IsValid(Enemy) || !Enemy->IsPoolActive() ||
				FVector::DistSquared(Enemy->GetActorLocation(), ExplosionLocation) >
				FMath::Square(BlastRadius))
			{
				continue;
			}

			Projectile->GetContactComponent()->ApplyDamageToActor(
				Enemy, Settings.ExplosionDamage * Projectile->GetReflectionDamageMultiplier() * Projectile->GetMirrorGrowthMultiplier());
		}
	}
}

void URLProjectileExplosionComponent::SpawnExplosionVisual(
	const FVector& ExplosionLocation,
	float BlastRadius)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	UWorld* World = Projectile->GetWorld();
	if (!World || !Projectile->GetVisualMesh() || !Projectile->GetVisualMesh()->GetStaticMesh())
	{
		return;
	}

	FVector GroundLocation = ExplosionLocation;
	FHitResult GroundHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ExplosionVisualGroundTrace), false, Projectile);
	const FVector TraceStart = ExplosionLocation + FVector(0.0f, 0.0f, 200.0f);
	const FVector TraceEnd = ExplosionLocation - FVector(0.0f, 0.0f, 600.0f);
	if (World->LineTraceSingleByChannel(
		GroundHit,
		TraceStart,
		TraceEnd,
		ECC_Visibility,
		QueryParams))
	{
		GroundLocation = GroundHit.ImpactPoint;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARLExplosionVisual* ExplosionVisual = World->SpawnActor<ARLExplosionVisual>(
		ARLExplosionVisual::StaticClass(),
		GroundLocation,
		FRotator::ZeroRotator,
		SpawnParameters);
	if (!ExplosionVisual)
	{
		return;
	}

	UMaterialInterface* ShardMaterial = Projectile->GetVisualComponent()->GetReflectedMaterial()
		? Projectile->GetVisualComponent()->GetReflectedMaterial()
		: Projectile->GetVisualMesh()->GetMaterial(0);
	ExplosionVisual->Initialize(
		Projectile->FindComponentByClass<URLProjectileFeedbackComponent>()->GetShardMesh(),
		ShardMaterial,
		Projectile->GetDefaultVisualScale(),
		BlastRadius,
		Projectile->IsReflected() ? FLinearColor(0.1f, 0.85f, 1.0f) : Settings.ExplosiveDecalColor);
}

float URLProjectileExplosionComponent::GetFuseRemainingSeconds() const
{
	return bIsExplosive ? FMath::Max(0.0f, Settings.ExplosiveFuseDuration - ExplosiveElapsedTime) : 0.0f;
}

float URLProjectileExplosionComponent::CalculateReturnSpeed(float RequestedMultiplier, float DefaultMultiplier) const
{
	const ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	const float Multiplier = RequestedMultiplier > 0.0f
		? RequestedMultiplier : (bIsExplosive ? 1.0f : DefaultMultiplier);
	const float BaseSpeed = bIsExplosive ? Projectile->GetTravelSpeed() : Projectile->GetBaseSpeed();
	return BaseSpeed * FMath::Max(1.0f, Multiplier);
}

void URLProjectileExplosionComponent::CalculateReturnScales(
	float RequestedScale, float& VisualScale, float& CollisionScale) const
{
	// A returned bomb retains its large silhouette and smaller collision volume.
	VisualScale = bIsExplosive ? FMath::Max(RequestedScale, Settings.ExplosiveVisualScale) : RequestedScale;
	CollisionScale = bIsExplosive
		? FMath::Max(RequestedScale, FMath::Sqrt(FMath::Max(1.0f, Settings.ExplosiveVisualScale)))
		: RequestedScale;
}

void URLProjectileExplosionComponent::RestartReflectedFuse()
{
	if (!bIsExplosive)
	{
		return;
	}
	// Delayed variants must not resume toward the old player target after a parry.
	bIsDelayedExplosive = false;
	bDelayedExplosivePaused = false;
	bDelayedExplosiveResumed = false;
	DelayedExplosiveTarget.Reset();
	DelayedExplosivePauseElapsedTime = 0.0f;
	ExplosiveElapsedTime = 0.0f;
	ExplosiveNextBlinkTime = FMath::Max(0.01f, Settings.ExplosiveBlinkStartInterval);
	bExplosiveBlinkWarning = false;
	ApplyExplosiveBlinkColor(false);
}
void URLProjectileExplosionComponent::ResetRuntimeState()
{
	bIsExplosive = false;
	bExplosiveBlinkWarning = false;
	bIsDelayedExplosive = false;
	bDelayedExplosivePaused = false;
	bDelayedExplosiveResumed = false;
	bExplodesOnEnemyImpact = false;
	ExplosiveElapsedTime = 0.0f;
	ExplosiveNextBlinkTime = 0.0f;
	DelayedExplosivePauseElapsedTime = 0.0f;
	DelayedExplosiveTarget.Reset();
	ExplosiveMaterialInstance = nullptr;
	ExplosionVFX = nullptr;
	ExplosionVFXScale = 1.0f;
}
void URLProjectileExplosionComponent::DisableBehavior()
{
	bIsExplosive = false;
	bIsDelayedExplosive = false;
}
void URLProjectileExplosionComponent::PrepareForReflection()
{
	if (bIsExplosive) { Settings.ExplosionRadius = ReflectedExplosionRadius; }
}
