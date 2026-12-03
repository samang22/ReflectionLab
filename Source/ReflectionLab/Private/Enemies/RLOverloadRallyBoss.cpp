#include "Enemies/RLOverloadRallyBoss.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/SceneComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ARLOverloadRallyBoss::ARLOverloadRallyBoss()
{
	StaggerPresentation = CreateDefaultSubobject<URLExplosiveBossPresentationComponent>(TEXT("RallyStaggerPresentation"));
}

void ARLOverloadRallyBoss::StartRallyEncounter(URLProjectileDefinitionDataAsset* Definition)
{
	StopRallyEncounter();
	RallyDefinition = Definition;
	bRallyActive = true;
	SetTutorialCombatControlled(true);
	SetTutorialMovementLocked(true);
	SetRequiresBatHit(true);
	ShieldComponent->SetFadeInSeconds(StaggerPresentation->GetShieldFadeInSeconds());
	SetShieldEmitter(true);
	RefreshShieldTint();
	NextActionTime = GetWorld()->GetTimeSeconds() + 0.6f;
}

void ARLOverloadRallyBoss::StopRallyEncounter()
{
	if (HasLiveRallyShot()) { RallyShot->ReturnToPool(); }
	RallyShot.Reset();
	RallyShotSerial = 0;
	RallyDefinition = nullptr;
	StaggerPresentation->StopStagger();
	bRallyActive = false;
	bExposed = false;
	OverloadCount = 0;
	PendingSpeed = 0.0f;
}

bool ARLOverloadRallyBoss::HasLiveRallyShot() const
{
	const auto* Shot = RallyShot.Get();
	return Shot && Shot->GetLaunchSerial() == RallyShotSerial && Shot->IsPoolActive() &&
		!Shot->IsFadingOut() && Shot->WasLaunchedBy(this);
}

void ARLOverloadRallyBoss::RefreshShieldTint()
{
	const float Alpha = static_cast<float>(OverloadCount) / GetRequiredReturns();
	ShieldComponent->SetPersonalColor(FLinearColor::LerpUsingHSV(ShieldColor, FLinearColor(1, 0.24f, 0.02f), Alpha));
}

void ARLOverloadRallyBoss::LaunchRallyShot(APawn& Player)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool || !RallyDefinition || !ProjectileClass) { return; }
	const FVector Direction = (Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return; }
	const FVector Spawn = GetActorLocation() + Direction * (GetSimpleCollisionRadius() + 28.0f);
	auto* Shot = Pool->AcquireProjectile(ProjectileClass, FTransform(Direction.Rotation(), Spawn), this, this);
	if (!Shot) { return; }
	Shot->InitializeFromDefinition(RallyDefinition, &Player, false);
	Shot->MarkBossRallyShot();
	Shot->SetProjectileSpeed(OpeningSpeed, Direction);
	Shot->RestartLifetime(5.0f);
	RallyShot = Shot;
	RallyShotSerial = Shot->GetLaunchSerial();
	if (RallyDefinition->LaunchSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, RallyDefinition->LaunchSound, Spawn,
			RallyDefinition->LaunchSoundVolume, RallyDefinition->LaunchSoundPitch);
	}
}

bool ARLOverloadRallyBoss::TryHandleReflectedProjectile(ARLProjectile& Projectile)
{
	if (!bRallyActive || !IsPoolActive() || IsSpawning()) { return false; }
	if (&Projectile != RallyShot.Get() || !HasLiveRallyShot() || bExposed)
	{
		Projectile.ReturnToPool();
		return true;
	}
	if (PendingSpeed > 0.0f) { return true; }
	++OverloadCount;
	if (OverloadCount >= GetRequiredReturns())
	{
		Projectile.ReturnToPool();
		RallyShot.Reset();
		RallyShotSerial = 0;
		bExposed = true;
		SetShieldEmitter(false);
		StaggerPresentation->StartStagger();
		NextActionTime = GetWorld()->GetTimeSeconds() + ExposedSeconds;
		return true;
	}
	RefreshShieldTint();
	PendingSpeed = FMath::Min(static_cast<float>(Projectile.GetTravelSpeed()) * FMath::Max(1.0f, ReturnSpeedMultiplier),
		FMath::Max(OpeningSpeed, MaximumReturnSpeed));
	Projectile.HoldForBossReturn();
	NextActionTime = GetWorld()->GetTimeSeconds() + 0.24f;
	return true;
}

void ARLOverloadRallyBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bRallyActive || !IsPoolActive() || IsSpawning()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextActionTime) { return; }
	if (bExposed)
	{
		bExposed = false;
		OverloadCount = 0;
		StaggerPresentation->StopStagger();
		RefreshShieldTint();
		SetShieldEmitter(true);
		NextActionTime = Now + 0.55f;
		return;
	}
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) { return; }
	if (HasLiveRallyShot())
	{
		if (PendingSpeed > 0.0f)
		{
			const FVector Direction = (Player->GetActorLocation() - RallyShot->GetActorLocation()).GetSafeNormal2D();
			if (!RallyShot->ReturnFromBossRally(*this, Direction, PendingSpeed)) { RallyShot->ReturnToPool(); }
			PendingSpeed = 0.0f;
		}
		return;
	}
	if (RallyShotSerial != 0)
	{
		RallyShot.Reset();
		RallyShotSerial = 0;
		PendingSpeed = 0.0f;
		OverloadCount = FMath::Max(0, OverloadCount - 1);
		RefreshShieldTint();
		NextActionTime = Now + 0.75f;
		return;
	}
	LaunchRallyShot(*Player);
	NextActionTime = Now + 0.12f;
}

void ARLOverloadRallyBoss::Die()
{
	StopRallyEncounter();
	Super::Die();
}
