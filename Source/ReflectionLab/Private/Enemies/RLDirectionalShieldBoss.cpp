#include "Enemies/RLDirectionalShieldBoss.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"

ARLDirectionalShieldBoss::ARLDirectionalShieldBoss()
{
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
	// Apply the channel at runtime so existing Blueprint defaults migrate too.
	FrontalShield->SetCollisionObjectType(URLEnemyShieldComponent::CollisionChannel);
	FrontalShield->SetCollisionResponseToAllChannels(ECR_Ignore);
	FrontalShield->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	FrontalShield->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ShieldCharge->InitializeShieldCharge(ShieldChargeWarning);
	AttackComponent->OnAlternateAttack.BindUObject(this, &ThisClass::TryAlternateAttack);
}

void ARLDirectionalShieldBoss::ConfigureChamberStrafe(const FVector& RoomCenter)
{
	EnemyMovementComponent->ConfigureSweepingStrafe(RoomCenter, SweepPreview);
	PatternIndex = 0;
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

bool ARLDirectionalShieldBoss::TryAlternateAttack()
{
	const int32 AttackIndex = PatternIndex;
	PatternIndex = (PatternIndex + 1) % 4;
	if (AttackIndex == 1) { return AttackComponent->FireStandaloneRing(); }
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
		return !TowardSource.GetSafeNormal2D().IsNearlyZero() && !IsFacingIncoming(TowardSource);
	}
	return Projectile && Projectile->IsReflected() && !Projectile->IsExplosive() &&
		!Projectile->GetSpecialComponent()->ExplodesOnEnemyImpact();
}
