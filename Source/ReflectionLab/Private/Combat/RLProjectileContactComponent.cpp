#include "Combat/RLProjectileContactComponent.h"
#include "Framework/RLCampaignVera.h"

#include "Combat/RLBreakableWall.h"
#include "Combat/RLEnergyCanister.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Combat/RLProjectileRallyComponent.h"
#include "Components/SphereComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "Enemies/RLFixedTurret.h"
#include "Enemies/Components/RLBossOverloadComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"

URLProjectileContactComponent::URLProjectileContactComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URLProjectileContactComponent::ResolveProjectileContact(AActor* OtherActor)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!Projectile->IsPoolActive() || Projectile->IsFadingOut() || !IsValid(OtherActor))
	{
		return;
	}
	if (auto* Cell = Cast<ARLEnergyCanister>(OtherActor))
	{
		if (Cell->IsSupply())
		{
			if (Projectile->IsReflected() && Cell->CanReflectIntoSupply() && Cell->Prime())
			{
				UE_LOG(LogTemp, Display, TEXT("R05 chain return"));
				Projectile->ReturnToPool();
			}
			return;
		}
		if (Projectile->IsReflected() && Projectile->IsExplosive() && Cell->Prime())
		{
			Projectile->GetSpecialComponent()->Explode();
		}
		return;
	}

	if (TryDetonateOnPlayerContact(OtherActor))
	{
		return;
	}
	if (auto* Overload = OtherActor->FindComponentByClass<URLBossOverloadComponent>())
	{
		if (Overload->TryAbsorb(Projectile)) { return; }
	}

	if (Projectile->GetRallyComponent()->IsRallyProjectile() && !Projectile->IsReflected() &&
		Projectile->GetRallyComponent()->IsRelayTarget(OtherActor) && OtherActor->IsA<ARLEnemyCharacter>())
	{
		Projectile->GetRallyComponent()->AdvanceRally();
		return;
	}

	if (ShouldIgnoreActor(OtherActor))
	{
		return;
	}

	if (Projectile->IsReflected())
	{
		if (Projectile->HasCoreBlast())
		{
			if (auto* Player = Cast<ARLPlayerCharacter>(Projectile->GetOwner()))
			{
				const auto Serial = Projectile->GetLaunchSerial();
				Player->GetRunRewardComponent()->DetonateReturn(*Projectile, OtherActor);
				if (!Projectile->IsPoolActive() || Projectile->IsFadingOut() || Projectile->GetLaunchSerial() != Serial) { return; }
			}
		}
		auto* Enemy = Cast<ARLEnemyCharacter>(OtherActor);
		if (Enemy && Enemy->TryHandleReflectedProjectile(*Projectile)) { return; }
	}

	if (TryExplodeOnTargetContact(OtherActor))
	{
		return;
	}

	if (Projectile->GetSpecialComponent()->IsExplosive())
	{
		Projectile->GetSpecialComponent()->Explode();
		return;
	}

	ApplyDamageAndReturn(OtherActor);
}

bool URLProjectileContactComponent::TryDetonateOnPlayerContact(AActor* OtherActor)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!Projectile->GetSpecialComponent()->IsExplosive() || Projectile->IsReflected() || !IsValid(OtherActor))
	{
		return false;
	}

	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(Projectile, 0);
	if (OtherActor != PlayerPawn)
	{
		return false;
	}

	return Projectile->GetSpecialComponent()->Detonate();
}

bool URLProjectileContactComponent::TryExplodeOnTargetContact(AActor* OtherActor)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!Projectile->IsReflected() || !IsValid(OtherActor)) { return false; }

	auto* Special = Projectile->GetSpecialComponent();
	auto* Part = Cast<ARLExplosiveBossPart>(OtherActor);
	if (Special->IsExplosive() && Part && Part->GetRemainingHealth() > 0)
	{
		Special->TriggerExplosion(false, true, Part);
		return true;
	}
	const auto* Wall = Cast<ARLBreakableWall>(OtherActor);
	if (Special->IsExplosive() && Wall && Wall->RequiresExplosion() && Wall->GetRemainingHealth() > 0)
	{
		Special->TriggerExplosion(false, true);
		return true;
	}
	if ((Special->IsExplosive() || Special->ExplodesOnEnemyImpact()) && OtherActor->IsA<ARLEnemyCharacter>())
	{
		Special->TriggerExplosion(false, true);
		return true;
	}
	return false;
}

bool URLProjectileContactComponent::ShouldIgnoreActor(const AActor* OtherActor) const
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!OtherActor || OtherActor == Projectile || OtherActor == Projectile->GetOwner())
	{
		return true;
	}

	const APawn* ProjectileInstigator = Projectile->GetInstigator();
	// An escort can also initiate an overlap while the focus pulse pushes it across the return.
	if (Projectile->IsBossRallyShot() && Projectile->IsReflected() &&
		Projectile->GetCollisionSphere()->GetMoveIgnoreActors().Contains(OtherActor)) { return true; }
	const bool bFiredByTurret = !Projectile->IsReflected() && Cast<ARLFixedTurret>(Projectile->GetOwner()) != nullptr;
	return (bFiredByTurret || (ProjectileInstigator &&
		ProjectileInstigator->IsA<ARLEnemyCharacter>())) &&
		OtherActor->IsA<ARLEnemyCharacter>();
}

void URLProjectileContactComponent::ApplyDamageAndReturn(AActor* OtherActor)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (auto* Wall = Cast<ARLBreakableWall>(OtherActor))
	{
		const auto* Definition = Projectile->GetProjectileDefinition();
		const auto* Special = Projectile->GetSpecialComponent();
		if (Projectile->IsReflected() && (!Definition || Definition->Behavior == ERLProjectileBehavior::Normal) &&
			!Special->IsFakeProjectile() && !Special->SplitsOnParry() && !Projectile->IsGuardProjectile() &&
			!Projectile->IsRallyProjectile())
		{
			Wall->HitByNormalProjectile(Projectile->GetActorLocation());
		}
		Projectile->ReturnToPool();
		return;
	}
	ARLEnemyCharacter* HitEnemy = Cast<ARLEnemyCharacter>(OtherActor);
	// Collision callbacks and the arrival fallback may resolve the same target.
	if (Projectile->IsReflected() && Projectile->GetRallyComponent()->IsRallyProjectile() && HitEnemy && Projectile->GetRallyComponent()->HasDamagedEnemy(HitEnemy)) { return; }
	if (Projectile->GetSpecialComponent()->IsGuardProjectile() && Projectile->IsReflected() && HitEnemy)
	{
		// Guard rounds break shields without dealing health damage. All damaging
		// rounds resolve protection once, inside the enemy's TakeDamage path.
		HitEnemy->TryAbsorbReflectedProjectile(Projectile->GetVelocity());
		Projectile->ReturnToPool();
		return;
	}

	const float AppliedDamage = ApplyDamageToActor(OtherActor, Projectile->GetDamageAmount());
	if (Projectile->IsReflected() && Projectile->GetRallyComponent()->IsRallyProjectile() && HitEnemy && AppliedDamage > 0.0f)
	{
		Projectile->GetRallyComponent()->RecordEnemyHit(HitEnemy);
	}

	if (!TryContinueAfterEnemyHit(HitEnemy, AppliedDamage))
	{
		Projectile->ReturnToPool();
	}
}

float URLProjectileContactComponent::ApplyDamageToActor(AActor* TargetActor, float RequestedDamage)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!IsValid(TargetActor)) { return 0.0f; }
	if (!Projectile->IsReflected())
	{
		if (auto* Player = Cast<ARLPlayerCharacter>(TargetActor)) { Player->TryRewardPerfectDodge(RequestedDamage); }
	}
	// Damage can synchronously return the shot to its pool.
	const auto* ReclaimedTarget = Projectile->WasTakenByBossMirror() ? Cast<ARLPlayerCharacter>(TargetActor) : nullptr;
	const float AppliedDamage = UGameplayStatics::ApplyDamage(
		TargetActor,
		FMath::Max(0.0f, RequestedDamage),
		Projectile->GetInstigatorController(),
		Projectile,
		UDamageType::StaticClass());
	if (ReclaimedTarget && AppliedDamage > 0.f && ReclaimedTarget->IsDead())
	{
		URLCampaignVera::Cue(this, TEXT("R02Retry"));
	}
	if (Projectile->IsReflected() && Projectile->GetRallyComponent()->IsRallyProjectile())
	{
		// Keep the actual contact actor: a wall/floor hit can look like an enemy
		// hit on screen, but never enters the enemy damage handler.
		UE_LOG(LogTemp, Display,
			TEXT("[RallyImpact] projectile=%s contact=%s class=%s target=%s definition=%s requested=%.3f applied=%.3f position=%s contactPosition=%s"),
			*Projectile->GetName(), *GetNameSafe(TargetActor), *GetNameSafe(TargetActor->GetClass()),
			*GetNameSafe(Projectile->GetRallyComponent()->GetTargetActor()), *GetNameSafe(Projectile->GetProjectileDefinition()),
			RequestedDamage, AppliedDamage, *Projectile->GetActorLocation().ToString(), *TargetActor->GetActorLocation().ToString());
	}
	return AppliedDamage;
}

bool URLProjectileContactComponent::TryContinueAfterEnemyHit(ARLEnemyCharacter* HitEnemy, float AppliedDamage)
{
	ARLProjectile* Projectile = CastChecked<ARLProjectile>(GetOwner());
	if (!HitEnemy || !Projectile->TryConsumePierce(AppliedDamage))
	{
		return false;
	}
	if (Projectile->GetRallyComponent()->IsRallyProjectile())
	{
		Projectile->GetRallyComponent()->AdvanceAfterEnemyHit();
	}
	return true;
}
