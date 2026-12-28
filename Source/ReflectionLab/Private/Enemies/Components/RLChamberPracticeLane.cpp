#include "Enemies/Components/RLChamberPracticeComponent.h"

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
	const auto* Capsule = Hero->GetCapsuleComponent();
	const auto* Ball = Shot.GetCollisionSphere();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RallyReturnLane), false, Hero);
	Query.AddIgnoredActor(&Shot);
	for (const double Sign : {FirstSide, -FirstSide})
	{
		const FVector Goal = Start + Side * (Offset * Sign);
		const FVector Aim = (Goal - Origin).GetSafeNormal2D();
		// An oblique shot must clear the entire stationary parry disc on its way in.
		if (FMath::Abs(FVector::CrossProduct(Start - Origin, Aim).Z) <= Range + 25.) { continue; }
		if (GetWorld()->SweepTestByChannel(Start, Goal, FQuat::Identity, Capsule->GetCollisionObjectType(),
			Capsule->GetCollisionShape(-2.f), Query, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())))
		{
			continue;
		}
		const FVector End(Goal.X, Goal.Y, Origin.Z);
		if (GetWorld()->SweepTestByObjectType(Origin, End, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Ball->GetScaledSphereRadius()), Query))
		{
			continue;
		}

		ReturnTarget = End;
		Enemy.EnemyMovementComponent->SetFacingLocked(true);
		Enemy.SetActorRotation(Aim.Rotation());
		Shot.SetActorLocation(Origin + Aim * (Enemy.GetSimpleCollisionRadius() + 28.));
		ShowReturnLane(Shot, End);
		FRLPlaytest::Event(this, StepSide * Sign < 0. ? TEXT("rally_cross") : TEXT("rally_wide"));
		return;
	}
	// Both paths blocked: keep the ordinary aimed return.
}

void URLChamberPracticeComponent::ShowReturnLane(ARLProjectile& Shot, const FVector& Target)
{
	const auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	UStaticMesh* Mesh = Enemy->DeathEffectShardMesh.Get();
	if (!ReturnGuide)
	{
		ReturnGuide = NewObject<UInstancedStaticMeshComponent>(GetOwner());
		ReturnGuide->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReturnGuide->SetGenerateOverlapEvents(false);
		ReturnGuide->SetCanEverAffectNavigation(false);
		ReturnGuide->SetCastShadow(false);
		ReturnGuide->SetReceivesDecals(false);
		ReturnGuide->SetStaticMesh(Mesh);
		ReturnGuide->RegisterComponent();
		auto* Material = RallyDefinition->HostileMaterial ? RallyDefinition->HostileMaterial.Get() : Enemy->DeathEffectShardMaterial.Get();
		if (auto* Glow = ReturnGuide->CreateDynamicMaterialInstance(0, Material))
		{
			// The focus blend preserves saturated color but dims highlights clipped to white.
			Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(.38f, 0.f, 1.f));
			Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), .62f);
			Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 1.f);
		}
	}

	const FVector Size = (Mesh->GetBounds().BoxExtent * 2.).ComponentMax(FVector::OneVector);
	const FVector From = Shot.GetActorLocation();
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
