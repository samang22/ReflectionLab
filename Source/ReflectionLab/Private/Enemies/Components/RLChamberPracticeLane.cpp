#include "Enemies/Components/RLChamberPracticeComponent.h"

#include "Enemies/Components/RLRallyLane.h"
#include "Combat/RLProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Framework/RLPlaytest.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/RLPlayerCharacter.h"

void URLChamberPracticeComponent::LockReturnLane(ARLEnemyCharacter& Enemy, APawn& Player, ARLProjectile& Shot)
{
	const auto* Hero = Cast<ARLPlayerCharacter>(&Player);
	if (!Hero || !Hero->GetParryComponent() || !Enemy.DeathEffectShardMesh ||
		!RallyDefinition || (!RallyDefinition->HostileMaterial && !Enemy.DeathEffectShardMaterial)) { return; }
	const FVector Origin = Enemy.GetActorLocation();
	const FVector Start = Hero->GetActorLocation();
	const FVector Forward = (Start - Origin).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	const double Range = Hero->GetParryComponent()->GetReflectionRange();
	const double Offset = FMath::Max(320., Range + 100.);
	const double WalkSpeed = Hero->GetCharacterMovement()->MaxWalkSpeed;
	const double Remaining = NextActionTime - GetWorld()->GetTimeSeconds();
	if (Forward.IsNearlyZero() || WalkSpeed * Remaining < Offset) { return; }

	// Choose once, after the sidestep. Never drag the landing mark along with the player.
	const double StepSide = FVector::DotProduct(StepVelocity, Side);
	const bool bCross = !FMath::IsNearlyZero(StepSide);
	const double FirstSide = bCross ? -FMath::Sign(StepSide) : (FMath::RandBool() ? 1. : -1.);
	ReturnTarget = RLRallyLane::FindTarget(*Hero, Shot, Origin, Offset, FirstSide);
	if (!ReturnTarget) { return; }
	const FVector Aim = (*ReturnTarget - Origin).GetSafeNormal2D();
	Enemy.EnemyMovementComponent->SetFacingLocked(true);
	Enemy.SetActorRotation(Aim.Rotation());
	Shot.SetActorLocation(Origin + Aim * (Enemy.GetSimpleCollisionRadius() + 28.));
	auto* Material = RallyDefinition->HostileMaterial ? RallyDefinition->HostileMaterial.Get() : Enemy.DeathEffectShardMaterial.Get();
	RLRallyLane::Show(Enemy, *Enemy.DeathEffectShardMesh, *Material, Shot.GetActorLocation(), *ReturnTarget, ReturnGuide);
	FRLPlaytest::Event(this, StepSide * Aim.Dot(Side) < 0. ? TEXT("rally_cross") : TEXT("rally_wide"));
}

TOptional<FVector> RLRallyLane::FindTarget(const ARLPlayerCharacter& Hero, const ARLProjectile& Shot,
	const FVector& Origin, double Offset, double FirstSide)
{
	const FVector Start = Hero.GetActorLocation();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, (Start - Origin).GetSafeNormal2D());
	const double Range = Hero.GetParryComponent()->GetReflectionRange();
	const auto* Capsule = Hero.GetCapsuleComponent();
	const auto* Ball = Shot.GetCollisionSphere();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RallyReturnLane), false, &Hero);
	Query.AddIgnoredActor(&Shot);
	for (const double Sign : {FirstSide, -FirstSide})
	{
		const FVector Goal = Start + Side * (Offset * Sign);
		const FVector Aim = (Goal - Origin).GetSafeNormal2D();
		// An oblique shot must clear the entire stationary parry disc on its way in.
		if (FMath::Abs(FVector::CrossProduct(Start - Origin, Aim).Z) <= Range + 25.) { continue; }
		if (Hero.GetWorld()->SweepTestByChannel(Start, Goal, FQuat::Identity, Capsule->GetCollisionObjectType(),
			Capsule->GetCollisionShape(-2.f), Query, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())))
		{
			continue;
		}
		const FVector End(Goal.X, Goal.Y, Origin.Z);
		if (Hero.GetWorld()->SweepTestByObjectType(Origin, End, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Ball->GetScaledSphereRadius()), Query))
		{
			continue;
		}

		return End;
	}
	return {};
}

void RLRallyLane::Show(AActor& Owner, UStaticMesh& Mesh, UMaterialInterface& Material,
	const FVector& From, const FVector& Target, TObjectPtr<UInstancedStaticMeshComponent>& ReturnGuide)
{
	if (!ReturnGuide)
	{
		ReturnGuide = NewObject<UInstancedStaticMeshComponent>(&Owner);
		ReturnGuide->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReturnGuide->SetGenerateOverlapEvents(false);
		ReturnGuide->SetCanEverAffectNavigation(false);
		ReturnGuide->SetCastShadow(false);
		ReturnGuide->SetReceivesDecals(false);
		ReturnGuide->SetStaticMesh(&Mesh);
		ReturnGuide->RegisterComponent();
		if (auto* Glow = ReturnGuide->CreateDynamicMaterialInstance(0, &Material))
		{
			// The focus blend preserves saturated color but dims highlights clipped to white.
			Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(.38f, 0.f, 1.f));
			Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), .62f);
			Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 1.f);
		}
	}

	const FVector Size = (Mesh.GetBounds().BoxExtent * 2.).ComponentMax(FVector::OneVector);
	const FVector Direction = (Target - From).GetSafeNormal2D();
	TArray<FTransform> Pieces;
	const auto Segment = [&](const FVector& A, const FVector& B, double Width)
	{
		Pieces.Emplace((B - A).Rotation(), (A + B) * .5, FVector((B - A).Size() + 1., Width, 3.) / Size);
	};
	// The open side of the arc faces the ball. Its center is the actual intercept.
	Segment(From, Target - Direction * 24., 7.);
	constexpr int32 Steps = 16;
	const FVector Tip = Direction * 80.;
	FVector Point = Target + Tip.RotateAngleAxis(-75., FVector::UpVector);
	for (int32 I = 1; I <= Steps; ++I)
	{
		const FVector Next = Target + Tip.RotateAngleAxis(-75. + 150. * I / Steps, FVector::UpVector);
		Segment(Point, Next, 14.);
		Point = Next;
	}
	ReturnGuide->ClearInstances();
	ReturnGuide->AddInstances(Pieces, false, true, false);
	ReturnGuide->SetVisibility(true);
}

void URLChamberPracticeComponent::HideReturnLane()
{
	if (ReturnGuide) { ReturnGuide->SetVisibility(false); }
	if (ReturnTarget)
	{
		if (auto* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>())
		{
			Movement->SetFacingLocked(false);
		}
	}
}
