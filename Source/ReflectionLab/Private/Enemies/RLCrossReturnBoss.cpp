#include "Enemies/RLCrossReturnBoss.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLEnemyFeedbackComponent.h"
#include "Player/Components/RLHealthComponent.h"

ARLCrossReturnBoss::ARLCrossReturnBoss()
{
	SourceMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SourceMarker"));
	SourceMarker->SetupAttachment(GetRootComponent());
	SourceMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SourceMarker->SetCanEverAffectNavigation(false);
	SourceMarker->SetCastShadow(false);
	SourceMarker->bDisallowNanite = true;
	SourceMarker->SetRelativeLocation(FVector(0, 0, 105));
	SourceMarker->SetRelativeScale3D(FVector(0.32f));
}

void ARLCrossReturnBoss::LinkTwin(ARLCrossReturnBoss& Partner, bool bPrimary)
{
	Twin = &Partner;
	TwinActivationSerial = Partner.GetPoolActivationSerial();
	LinkedActivationSerial = GetPoolActivationSerial();
	bPrimaryTwin = bPrimary;
	SetTutorialMovementLocked(true);
	SetTutorialCombatControlled(true);
	SourceMarker->SetMaterial(0, bPrimary ? LeftMarkerMaterial : RightMarkerMaterial);
}

ARLCrossReturnBoss* ARLCrossReturnBoss::GetLinkedTwin() const
{
	auto* Unit = Twin.Get();
	return IsPoolActive() && LinkedActivationSerial == GetPoolActivationSerial() &&
		Unit && Unit->IsPoolActive() && Unit->GetPoolActivationSerial() == TwinActivationSerial ? Unit : nullptr;
}

bool ARLCrossReturnBoss::GetProjectileOriginTint(FLinearColor& OutTint) const
{
	if (!GetLinkedTwin()) { return false; }
	OutTint = bPrimaryTwin ? FLinearColor(0.12f, 0.85f, 1) : FLinearColor(1, 0.32f, 0.04f);
	return true;
}

bool ARLCrossReturnBoss::TryHandleReflectedProjectile(ARLProjectile& Projectile)
{
	auto* Partner = GetLinkedTwin();
	const float Damage = Projectile.GetDamageAmount();
	if (Partner && !IsSpawning() && Projectile.WasLaunchedBy(Partner) &&
		!Projectile.IsGuardProjectile() && !Projectile.IsExplosive() &&
		!Projectile.GetSpecialComponent()->ExplodesOnEnemyImpact() && Damage > 0.0f)
	{
		FeedbackComponent->PlayHitSound();
		ApplyCombatDamage(Damage);
	}
	Projectile.ReturnToPool();
	return true;
}

void ARLCrossReturnBoss::ApplyCombatDamage(float DamageAmount)
{
	auto* Partner = GetLinkedTwin();
	auto* HealthOwner = !bPrimaryTwin && Partner ? Partner : this;
	HealthOwner->HealthComponent->ApplyDamage(DamageAmount);
}

void ARLCrossReturnBoss::Die()
{
	auto* Partner = GetLinkedTwin();
	Twin.Reset();
	if (Partner)
	{
		Partner->Twin.Reset();
		Partner->HealthComponent->ApplyDamage(Partner->HealthComponent->GetCurrentHealth());
	}
	Super::Die();
}
