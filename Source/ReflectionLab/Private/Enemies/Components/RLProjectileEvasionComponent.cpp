#include "Enemies/Components/RLProjectileEvasionComponent.h"
#include "Combat/RLProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

void URLProjectileEvasionComponent::Reset(ACharacter& Character)
{
	StopDodge(Character);
	NextDodgeCheckTime = 0.f;
}

void URLProjectileEvasionComponent::UpdateDodge(ACharacter& Character, float DeltaSeconds, float Now, bool bCanStart, float DodgeDistance, float DodgeDuration)
{
	if (bCanStart && !IsDodging()) { TryStartDodge(Character, Now, DodgeDistance, DodgeDuration); }
	if (DodgeDirection.IsNearlyZero()) { return; }

	const float Before = DodgeElapsed / DodgeDuration;
	DodgeElapsed = FMath::Min(DodgeDuration, DodgeElapsed + DeltaSeconds);
	const float Progress = DodgeElapsed / DodgeDuration;
	const float Step = FMath::Square(1.0f - Before) - FMath::Square(1.0f - Progress);
	FHitResult Hit;
	Character.SetActorLocation(Character.GetActorLocation() + DodgeDirection * DodgeDistance * Step, true, &Hit);
	if (Progress >= 1.0f || Hit.bBlockingHit)
	{
		StopDodge(Character);
		return;
	}
	const FVector RollAxis = Character.GetActorQuat().UnrotateVector(FVector::CrossProduct(FVector::UpVector, DodgeDirection));
	const FQuat Rotation(RollAxis, 2.0f * PI * Progress);
	Character.GetMesh()->SetRelativeLocationAndRotation(
		Rotation.RotateVector(RestMeshTransform.GetLocation()) + FVector::UpVector * (20.0f * FMath::Sin(PI * Progress)),
		Rotation * RestMeshTransform.GetRotation());
}

void URLProjectileEvasionComponent::TryStartDodge(ACharacter& Character, float Now, float DodgeDistance, float DodgeDuration)
{
	if (Now < NextDodgeCheckTime) { return; }
	NextDodgeCheckTime = Now + 0.04f;

	const FVector Center = Character.GetActorLocation();
	const float Radius = Character.GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float HalfHeight = Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RallyBossDodge), false, &Character);
	TArray<FOverlapResult> Nearby;
	GetWorld()->OverlapMultiByObjectType(Nearby, Center, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldDynamic), FCollisionShape::MakeSphere(1100.0f), Query);

	const ARLProjectile* Threat = nullptr;
	float FirstContact = 0.36f;
	for (const FOverlapResult& Overlap : Nearby)
	{
		const auto* Shot = Cast<ARLProjectile>(Overlap.GetActor());
		const auto* Definition = Shot ? Shot->GetProjectileDefinition() : nullptr;
		if (!Definition || Definition->Behavior != ERLProjectileBehavior::Normal || Shot->IsBossRallyShot() ||
			!Shot->IsPoolActive() || !Shot->IsReflected() || Shot->IsFadingOut()) { continue; }
		const FVector Velocity = Shot->GetVelocity();
		const double SpeedSquared = Velocity.SizeSquared2D();
		if (SpeedSquared <= UE_SMALL_NUMBER) { continue; }
		const FVector Offset = Center - Shot->GetActorLocation();
		const double Arrival = FVector::DotProduct(Offset, FVector(Velocity.X, Velocity.Y, 0.0)) / SpeedSquared;
		if (Arrival <= 0.0 || Arrival >= FirstContact) { continue; }
		const FVector Nearest = Offset - Velocity * Arrival;
		const float ShotRadius = Shot->GetCollisionSphere()->GetScaledSphereRadius();
		if (FMath::Abs(Nearest.Z) <= HalfHeight + ShotRadius &&
			Nearest.SizeSquared2D() <= FMath::Square(Radius + ShotRadius))
		{
			FirstContact = static_cast<float>(Arrival);
			Threat = Shot;
		}
	}
	if (!Threat) { return; }

	const FVector Side = FVector::CrossProduct(FVector::UpVector, Threat->GetVelocity().GetSafeNormal2D());
	const float Away = FVector::DotProduct(Center - Threat->GetActorLocation(), Side) >= 0.0 ? 1.0f : -1.0f;
	for (const float Sign : {Away, -Away})
	{
		const FVector Direction = Side * Sign;
		FHitResult Hit;
		if (GetWorld()->SweepSingleByProfile(Hit, Center, Center + Direction * DodgeDistance, FQuat::Identity,
			Character.GetCapsuleComponent()->GetCollisionProfileName(), FCollisionShape::MakeCapsule(Radius, HalfHeight), Query))
		{
			continue;
		}
		RestMeshTransform = Character.GetMesh()->GetRelativeTransform();
		DodgeDirection = Direction;
		DodgeElapsed = 0.0f;
		NextDodgeCheckTime = Now + DodgeDuration + 0.35f;
		break;
	}
}

void URLProjectileEvasionComponent::StopDodge(ACharacter& Character)
{
	if (DodgeDirection.IsNearlyZero()) { return; }
	Character.GetMesh()->SetRelativeTransform(RestMeshTransform);
	DodgeDirection = FVector::ZeroVector;
}
