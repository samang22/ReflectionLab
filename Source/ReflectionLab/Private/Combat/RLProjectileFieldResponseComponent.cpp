#include "Combat/RLProjectileFieldResponseComponent.h"
#include "Framework/RLPlaytest.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Combat/RLProjectileVisualComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"

void URLProjectileFieldResponseComponent::BeginLaunch(const FVector& Position)
{
	ClearPlayerBanks();
	MirrorRicochets = 0;
	ResetForActivation(Position);
}

void URLProjectileFieldResponseComponent::ClearPlayerBanks()
{
	PlayerRicochets = 0;
	bRecordedBankHit = false;
	SetAimedBanks(nullptr, nullptr);
	LastPlayerMirror.Reset();
}

void URLProjectileFieldResponseComponent::SetAimedBanks(ARLProjectileMirrorWall* First, ARLProjectileMirrorWall* Second)
{
	AimedBanks[0] = First;
	AimedBanks[1] = Second;
}

void URLProjectileFieldResponseComponent::RemoveMirrorGrowth(AActor& Projectile)
{
	if (MirrorRicochets > 0)
	{
		Projectile.SetActorScale3D(Projectile.GetActorScale3D() / GetMirrorGrowthMultiplier());
		MirrorRicochets = 0;
	}
}

APawn* URLProjectileFieldResponseComponent::ApplyMirrorBounce(ARLProjectileMirrorWall& Mirror, const FHitResult& Hit,
	const FVector& ImpactVelocity, UProjectileMovementComponent& Movement, bool bPlayerShot)
{
	if (!Hit.IsValidBlockingHit() || FVector::DotProduct(ImpactVelocity, Hit.ImpactNormal) >= 0.0) { return nullptr; }

	auto* Projectile = GetOwner();
	const FVector BaseScale = Projectile->GetActorScale3D() / GetMirrorGrowthMultiplier();
	++MirrorRicochets;
	Projectile->SetActorScale3D(BaseScale * GetMirrorGrowthMultiplier());
	APawn* Possessor = Mirror.GetPossessor();
	if (bPlayerShot)
	{
		// A split shot earns the shortcut only if it follows both previewed panels in order.
		if (PlayerRicochets >= 2 || AimedBanks[PlayerRicochets].Get() != &Mirror || Possessor)
		{
			SetAimedBanks(nullptr, nullptr);
		}
		++PlayerRicochets;
		if (PlayerRicochets == 1) { FRLPlaytest::Event(this, TEXT("ricochet_attempt")); }
		LastPlayerMirror = &Mirror;
		const FVector Adjusted = Mirror.AssistPlayerBank(Hit.Location, Movement.Velocity);
		if (!Adjusted.Equals(Movement.Velocity))
		{
			Movement.Velocity = Adjusted;
			Movement.UpdateComponentVelocity();
		}
	}
	return Possessor;
}

void URLProjectileFieldResponseComponent::NotifyPracticeHit(APawn& Target)
{
	// One return may bounce twice and pierce several enemies.
	if (PlayerRicochets > 0 && !bRecordedBankHit)
	{
		bRecordedBankHit = true;
		FRLPlaytest::Event(this, TEXT("ricochet_hit"));
	}
	if (auto* Mirror = LastPlayerMirror.Get())
	{
		Mirror->OnPracticeHit.ExecuteIfBound(*Mirror, Target);
	}
}

void URLProjectileFieldResponseComponent::SetSpeedMultiplier(float Value)
{
	auto* Projectile = Cast<ARLProjectile>(GetOwner());
	if (!Projectile || !Projectile->IsPoolActive() || Projectile->IsFadingOut() || !FMath::IsFinite(Value)) { return; }
	auto* Movement = Projectile->GetProjectileMovement();
	const float BaseSpeed = Movement->Velocity.Size() / SpeedMultiplier;
	SpeedMultiplier = FMath::Clamp(Value, 0.1f, 3.0f);
	if (BaseSpeed > UE_SMALL_NUMBER) { Projectile->SetProjectileSpeed(BaseSpeed, Movement->Velocity.GetSafeNormal()); }
	Projectile->GetVisualComponent()->UpdateProjectileMaterial();
}

void URLProjectileFieldResponseComponent::Refract(float Degrees)
{
	auto* Projectile = Cast<ARLProjectile>(GetOwner());
	if (!Projectile || !Projectile->IsPoolActive() || Projectile->IsFadingOut() || !FMath::IsFinite(Degrees)) { return; }
	auto* Movement = Projectile->GetProjectileMovement();
	const float BaseSpeed = Movement->Velocity.Size() / SpeedMultiplier;
	const FVector Direction = Movement->Velocity.GetSafeNormal2D().RotateAngleAxis(Degrees, FVector::UpVector);
	if (BaseSpeed > UE_SMALL_NUMBER) { Projectile->SetProjectileSpeed(BaseSpeed, Direction); }
}
