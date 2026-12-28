#include "Enemies/Components/RLBossAimComponent.h"

#include "Enemies/Components/RLBossAimMath.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLBossOverloadComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLRobotMinionCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

URLBossAimComponent::URLBossAimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Read the animated socket pose after skeletal mesh updates.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void URLBossAimComponent::OnRegister()
{
	Super::OnRegister();
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	AimOwner = Enemy;
	if (!Enemy) { return; }
	ChargeSource = Enemy->FindComponentByClass<URLBossChargeComponent>();
	LaserSource = Enemy->FindComponentByClass<URLBossLaserComponent>();
	OverloadSource = Enemy->FindComponentByClass<URLBossOverloadComponent>();
	FacingMovement = Enemy->FindComponentByClass<URLEnemyMovementComponent>();
}

void URLBossAimComponent::OnUnregister()
{
	CancelShot();
	Super::OnUnregister();
}

bool URLBossAimComponent::IsAimBlocked() const
{
	const auto* Overload = OverloadSource.Get();
	const auto* Laser = LaserSource.Get();
	return (Overload && Overload->WantsOverload()) || (Laser && (Laser->IsFiring() || Laser->IsFading()));
}

void URLBossAimComponent::AimAtPlayer(FName SocketName)
{
	auto* Enemy = AimOwner.Get();
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Enemy || !Enemy->IsPoolActive() || Enemy->IsSpawning() || !PlayerPawn) { return; }
	if (IsAimBlocked()) { return; }
	USkeletalMeshComponent* Mesh = Enemy->GetMesh();
	if (!Mesh || !Mesh->DoesSocketExist(SocketName)) { return; }
	if (auto* Movement = FacingMovement.Get()) { Movement->SetFacingLocked(true); }
	const FTransform Socket = Mesh->GetSocketTransform(SocketName, RTS_World);
	float Correction = 0.0f;
	if (RLBossAim::CalculateYawCorrection(Enemy->GetActorLocation(), Socket.GetLocation(),
		Socket.GetUnitAxis(EAxis::X), PlayerPawn->GetActorLocation(), Correction))
	{
		FRotator Rotation = Enemy->GetActorRotation();
		const float Speed = FMath::IsFinite(RotationInterpSpeed) ? FMath::Max(0.1f, RotationInterpSpeed) : 8.0f;
		const float Alpha = 1.0f - FMath::Exp(-Speed * GetWorld()->GetDeltaSeconds());
		Rotation.Yaw = FRotator::NormalizeAxis(Rotation.Yaw + Correction * Alpha);
		Enemy->SetActorRotation(Rotation);
	}
}

bool URLBossAimComponent::IsAligned(FName SocketName) const
{
	const auto* Enemy = AimOwner.Get();
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Enemy || !PlayerPawn || !Enemy->GetMesh()->DoesSocketExist(SocketName)) { return false; }
	const FTransform Socket = Enemy->GetMesh()->GetSocketTransform(SocketName, RTS_World);
	float Correction = 0.0f;
	return RLBossAim::CalculateYawCorrection(Enemy->GetActorLocation(), Socket.GetLocation(),
		Socket.GetUnitAxis(EAxis::X), PlayerPawn->GetActorLocation(), Correction) &&
		FMath::Abs(Correction) <= FMath::Clamp(AlignmentToleranceDegrees, 0.01f, 5.0f);
}

bool URLBossAimComponent::RequestShot(FSimpleDelegate OnAligned)
{
	if (PendingShot.IsBound() || !OnAligned.IsBound()) { return false; }
	const auto* Enemy = AimOwner.Get();
	if (!Enemy || !Enemy->IsPoolActive() || Enemy->IsSpawning() || !Enemy->GetMesh()->DoesSocketExist(TEXT("muzzle"))) { return false; }
	PendingShot = MoveTemp(OnAligned);
	return true;
}

void URLBossAimComponent::CancelShot()
{
	PendingShot.Unbind();
	ShotAimRemaining = 0.0f;
}

void URLBossAimComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const auto* Enemy = AimOwner.Get();
	if (!Enemy || !Enemy->IsPoolActive() || Enemy->IsSpawning()) { CancelShot(); return; }
	if (IsAimBlocked())
	{
		CancelShot();
		return;
	}
	const auto* Charge = ChargeSource.Get();
	if (Charge && Charge->IsActive())
	{
		CancelShot();
		// Charge preparation owns aim; the dash and counter-shot keep that rotation.
		return;
	}
	if (const auto* Laser = LaserSource.Get(); Laser && Laser->IsPreparing())
	{
		CancelShot();
		// Laser preview advances its own interpolated aim once per frame.
		return;
	}
	// Minions turn the weapon into position during the tell. Only a real request may fire.
	if (PendingShot.IsBound() || (Enemy->IsA<ARLRobotMinionCharacter>() && Enemy->IsPreparingShot()))
	{
		AimAtPlayer(TEXT("muzzle"));
		if (PendingShot.IsBound() && IsAligned(TEXT("muzzle")))
		{
			FSimpleDelegate Shot = MoveTemp(PendingShot);
			PendingShot.Unbind();
			ShotAimRemaining = FMath::Max(0.0f, ShotAimHoldDuration);
			Shot.ExecuteIfBound();
		}
		return;
	}
	ShotAimRemaining = FMath::Max(0.0f, ShotAimRemaining - FMath::Max(0.0f, DeltaTime));
	if (ShotAimRemaining > 0.0f) { return; }
	// Ordinary idle/repositioning faces the player with the body's front.
	if (auto* Movement = FacingMovement.Get())
	{
		// Returning to body-front facing is interpolated too.
		Movement->SetFacingLocked(true);
		const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
		if (PlayerPawn)
		{
			FRotator Rotation = GetOwner()->GetActorRotation();
			const float TargetYaw = (PlayerPawn->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw;
			const float Alpha = 1.0f - FMath::Exp(-FMath::Max(0.1f, RotationInterpSpeed) * FMath::Max(0.0f, DeltaTime));
			Rotation.Yaw = FRotator::NormalizeAxis(Rotation.Yaw + FMath::FindDeltaAngleDegrees(Rotation.Yaw, TargetYaw) * Alpha);
			GetOwner()->SetActorRotation(Rotation);
		}
	}
}
