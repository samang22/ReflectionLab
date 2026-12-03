#include "Enemies/RLDirectionalShieldBoss.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/StaticMeshComponent.h"

ARLDirectionalShieldBoss::ARLDirectionalShieldBoss()
{
	FrontalShield = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrontalShield"));
	FrontalShield->SetupAttachment(GetRootComponent());
	FrontalShield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FrontalShield->SetCanEverAffectNavigation(false);
	FrontalShield->SetCastShadow(false);
	FrontalShield->SetReceivesDecals(false);
	FrontalShield->bDisallowNanite = true;
	FrontalShield->SetRelativeLocation(FVector(66, 0, 20));
	FrontalShield->SetRelativeScale3D(FVector(0.14, 1.65, 1.15));
}

bool ARLDirectionalShieldBoss::CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const
{
	FVector TowardSource = FVector::ZeroVector;
	if (MeleeAttacker)
	{
		TowardSource = MeleeAttacker->GetActorLocation() - GetActorLocation();
	}
	else if (Projectile && Projectile->IsReflected() && !Projectile->IsExplosive() &&
		!Projectile->GetSpecialComponent()->ExplodesOnEnemyImpact())
	{
		TowardSource = -Projectile->GetVelocity();
	}
	const FVector Direction = TowardSource.GetSafeNormal2D();
	const float Boundary = FMath::Cos(FMath::DegreesToRadians(ShieldHalfAngle));
	return !Direction.IsNearlyZero() &&
		FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), Direction) < Boundary;
}
