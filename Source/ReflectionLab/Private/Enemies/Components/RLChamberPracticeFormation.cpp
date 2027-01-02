#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Framework/RLPlaytest.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float LeadSpeed = 855.f;
	constexpr float GunLeadSpeed = 945.f;
	constexpr double CoverTell = .9;

	void StepToWing(ARLEnemyCharacter& Unit, const FVector& Goal, double Speed, float Dt)
	{
		const FVector Start = Unit.GetActorLocation();
		const FVector Path = Goal - Start;
		FHitResult Hit;
		const FVector Step = Path.GetSafeNormal2D() * FMath::Min(Speed * Dt, Path.Size2D());
		Unit.AddActorWorldOffset(Step, true, &Hit);
		if (Hit.bBlockingHit && !Hit.bStartPenetrating)
		{
			const FVector Slide = FVector::VectorPlaneProject(Step * (1. - Hit.Time), Hit.Normal);
			Unit.AddActorWorldOffset(FVector(Slide.X, Slide.Y, 0.), true);
		}
		Unit.GetCharacterMovement()->Velocity = (Unit.GetActorLocation() - Start) / Dt;
	}
}

ARLEnemyCharacter* URLChamberPracticeComponent::ResolveEscort(int32 Index) const
{
	if (!Escorts.IsValidIndex(Index)) { return nullptr; }
	const FEscort& Entry = Escorts[Index];
	auto* Unit = Entry.Enemy.Get();
	return Unit && Unit->IsPoolActive() && Unit->GetPoolActivationSerial() == Entry.Serial ? Unit : nullptr;
}

void URLChamberPracticeComponent::MoveWings(const APawn& Player, float Dt)
{
	if (Dt <= UE_SMALL_NUMBER) { return; }
	const FVector Center = GetOwner()->GetActorLocation();
	const FVector Forward = (Player.GetActorLocation() - Center).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	for (int32 I = 0; I < 2; ++I)
	{
		auto& Wing = Wings[I];
		auto* Guard = ResolveEscort(Wing.EscortIndex);
		const FVector Slot = Center - Forward * 90. + Side * (I ? 325. : -325.);
		// Keep assignments through movement and stuns. Never hand a pending shot to a replacement.
		if (!Guard && JointPhase != EJointPhase::WingAim && CoverShotAt <= 0.)
		{
			double Best = TNumericLimits<double>::Max();
			for (int32 J = 0; J < Escorts.Num(); ++J)
			{
				auto* Candidate = ResolveEscort(J);
				if (!Candidate || Candidate->IsSpawning() || J == Wings[1-I].EscortIndex) { continue; }
				const double Cost = FVector::DistSquared2D(Slot, Candidate->GetActorLocation());
				if (Cost < Best)
				{
					Guard = Candidate;
					Wing.EscortIndex = J;
					Best = Cost;
				}
			}
		}
		if (!Guard || Guard->IsSpawning() || Guard->GetCharacterMovement()->MovementMode == MOVE_None)
		{
			if (Wing.bAiming)
			{
				Wing.bAiming = false;
				if (auto* Guide = Wing.Guide.Get()) { Guide->SetVisibility(false); }
			}
			continue;
		}
		if (Guard->TrialKit->GetRole() == ERLEnemyKit::None) { Guard->TrialKit->Equip(ERLEnemyKit::Escort); }
		if (Wing.bAiming || Guard->EnemyMovementComponent->IsRepositioning()) { continue; }
		StepToWing(*Guard, Slot, 425., Dt);
	}
}

bool URLChamberPracticeComponent::AimWings(const APawn& Player, bool bCover)
{
	const FVector Center = GetOwner()->GetActorLocation();
	const FVector Forward = (Player.GetActorLocation() - Center).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector Exit = Player.GetActorLocation() + Forward * 245.;
	auto* Gun = CastChecked<ARLEnemyCharacter>(GetOwner());
	bool bAny = false;
	for (int32 I = 0; I < 2; ++I)
	{
		auto& Wing = Wings[I];
		auto* Guard = ResolveEscort(Wing.EscortIndex);
		if (!Guard || Guard->IsSpawning() || Guard->GetCharacterMovement()->MovementMode == MOVE_None ||
			FVector::DistSquared2D(Guard->GetActorLocation(), Center) > FMath::Square(OverloadRadius)) { continue; }
		// One fixed lane through the catch point, one across the likely escape side.
		if (bCover)
		{
			const double Sign = FVector::DotProduct(Player.GetVelocity(), Side) < 0. ? -1. : 1.;
			Wing.Target = Player.GetActorLocation() + Side * (bAny ? Sign * 255. : 0.);
		}
		else { Wing.Target = Exit + Side * (I ? 170. : -170.); }
		Guard->GetCharacterMovement()->StopMovementImmediately();
		Wing.bAiming = bAny = true;
		Guard->AttackComponent->PrepareShot(bCover ? CoverTell : .7f);
		if (!Link || !Gun->DeathEffectShardMaterial) { continue; }
		if (!Wing.Guide.IsValid())
		{
			auto* Material = UMaterialInstanceDynamic::Create(Gun->DeathEffectShardMaterial, this);
			Material->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(1.f,.36f,.06f));
			Material->SetScalarParameterValue(TEXT("EmissiveIntensity"), 1.6f);
			Wing.Guide = MakeSegment(Material);
		}
		const FVector Start = Guard->GetActorLocation() - FVector(0., 0., Guard->GetSimpleCollisionHalfHeight() - 9.);
		const FVector Delta(Wing.Target.X - Start.X, Wing.Target.Y - Start.Y, 0.);
		const FVector Size = Wing.Guide->GetStaticMesh()->GetBounds().BoxExtent * 2.;
		Wing.Guide->SetWorldTransform(FTransform(Delta.Rotation(), Start + Delta*.5,
			FVector(Delta.Size(), 8., 5.) / Size.ComponentMax(FVector::OneVector)));
		Wing.Guide->SetVisibility(true);
	}
	return bAny;
}

void URLChamberPracticeComponent::ClearWingAim(bool bFire)
{
	int32 Fired = 0;
	for (auto& Wing : Wings)
	{
		if (auto* Guide = Wing.Guide.Get()) { Guide->SetVisibility(false); }
		auto* Guard = ResolveEscort(Wing.EscortIndex);
		if (Guard && Wing.bAiming) { Guard->AttackComponent->CancelShotPose(); }
		if (bFire && Wing.bAiming && Guard && Guard->GetCharacterMovement()->MovementMode != MOVE_None &&
			Guard->AttackComponent->FireFormationShot(Wing.Target, 900.f)) { ++Fired; }
		Wing.bAiming = false;
	}
	if (Fired) { FRLPlaytest::Event(this, TEXT("twin_wing_fire"), Fired); }
}

// Only the gunner owns the sequence. The pursuer skips its independent attack until release.
void URLChamberPracticeComponent::UpdateJointAttack(URLChamberPracticeComponent& Runner, const APawn& Player, float Dt, double Now)
{
	auto* Gun = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Lead = CastChecked<ARLEnemyCharacter>(Runner.GetOwner());
	if (Lead->IsSpawning() || Dt <= UE_SMALL_NUMBER) { return; }
	const FVector Target = Player.GetActorLocation();
	const bool bSync = CrossGroup == ECrossGroup::Synchronized;
	const bool bFeed = CrossGroup == ECrossGroup::Asymmetric;
	if (JointPhase == EJointPhase::Deploying)
	{
		Gun->AttackComponent->CancelShotPose();
		Lead->AttackComponent->CancelShotPose();
		Runner.VolleyLeft = 0;
		Gun->GetCharacterMovement()->StopMovementImmediately();
		Lead->GetCharacterMovement()->StopMovementImmediately();
		if (bSync || bFeed)
		{
			RelayShotAt = Now + .9;
			UpdateMarker(FText::FromString(TEXT("+ !")), FLinearColor(1.f,.48f,.02f));
			Gun->AttackComponent->PrepareShot(RelayShotAt - Now);
			if (bSync)
			{
				Runner.UpdateMarker(FText::FromString(TEXT("X !")), FLinearColor(.05f,.86f,1.f));
				Lead->AttackComponent->PrepareShot(RelayShotAt - Now);
			}
			JointPhase = EJointPhase::Lead;
		}
		else if (JointAttack == EJointAttack::Flank)
		{
			// Sidestep across the current sightline, choosing the side away from the gunner.
			const FVector Facing = (Target - Lead->GetActorLocation()).GetSafeNormal2D();
			const FVector Side = FVector::CrossProduct(FVector::UpVector, Facing);
			const double Sign = FVector::DotProduct(Side, Gun->GetActorLocation() - Target) > 0. ? -1. : 1.;
			FlankGoal = Lead->GetActorLocation() + Side * (Sign * 510.);
			Runner.UpdateMarker(FText::FromString(TEXT("X !")), FLinearColor(.05f,.86f,1.f));
			UpdateMarker(FText::FromString(TEXT("+ !")), FLinearColor(1.f,.48f,.02f));
			JointPhase = EJointPhase::Sidestep;
			RelayShotAt = Now + 1.05;
			Gun->AttackComponent->PrepareShot(RelayShotAt - Now);
			FRLPlaytest::Event(this, TEXT("twin_flank"));
		}
		else
		{
			Runner.UpdateMarker(FText::FromString(TEXT("X !")), FLinearColor(.05f,.86f,1.f));
			RelayShotAt = Now + .75;
			Lead->AttackComponent->PrepareShot(RelayShotAt - Now);
			JointPhase = EJointPhase::Lead;
		}
		return;
	}
	if (JointPhase == EJointPhase::Sidestep) { StepToWing(*Lead, FlankGoal, 535., Dt); }
	// Spend the existing escort volley during a long return flight, never twice per combo.
	if (JointPhase == EJointPhase::FollowUp && JointAttack != EJointAttack::Reserve)
	{
		if (CoverShotAt == 0. && RelayShotAt - Now >= CoverTell + .45 && AimWings(Player, true))
		{
			CoverShotAt = Now + CoverTell;
		}
		else if (CoverShotAt > 0. && Now >= CoverShotAt)
		{
			ClearWingAim(Now < RelayShotAt);
			CoverShotAt = -1.;
		}
	}
	if (Now < RelayShotAt) { return; }
	switch (JointPhase)
	{
	case EJointPhase::Lead:
	{
		if (bSync || bFeed)
		{
			// Both routes get a full return window, even when the player hugs one edge.
			const float OrangeReturn = Gun->AttackComponent->GetDefaultReturnSpeed();
			const float CyanReturn = Lead->AttackComponent->GetDefaultReturnSpeed();
			if (OrangeReturn <= 0.f || (bSync && CyanReturn <= 0.f) ||
				!Gun->AttackComponent->FireControlledShot(GunLeadSpeed) ||
				(bSync && !Lead->AttackComponent->FireControlledShot(LeadSpeed)))
			{
				EndJointAttack(Runner, Now);
				return;
			}
			const double ToGun = FVector::Dist2D(Gun->GetActorLocation(), Target);
			const double ToRunner = FVector::Dist2D(Lead->GetActorLocation(), Target);
			const double OrangeTime = ToGun / GunLeadSpeed + ToRunner / OrangeReturn;
			const double CyanTime = bSync ? ToRunner / LeadSpeed + ToGun / CyanReturn : 0.;
			const double Window = FMath::Max(OrangeTime, CyanTime) + .35;
			RelayLeadAt = Now;
			RelayShotAt = Now + Window;
			JointPhase = EJointPhase::FollowUp;
			Gun->AttackComponent->PrepareShot(Window);
			UpdateMarker(FText::FromString(TEXT("+ !!!")), FLinearColor(1.f,.48f,.02f));
			if (bSync)
			{
				Lead->AttackComponent->PrepareShot(Window);
				Runner.UpdateMarker(FText::FromString(TEXT("X !!!")), FLinearColor(.05f,.86f,1.f));
			}
			FRLPlaytest::Event(this, bSync ? TEXT("twin_sync") : TEXT("twin_supply"), Window);
			return;
		}
		const float ReturnSpeed = Lead->AttackComponent->GetDefaultReturnSpeed();
		if (ReturnSpeed > 0.f && Lead->AttackComponent->FireControlledShot(LeadSpeed))
		{
			RelayLeadAt = Now;
			RelayShotAt = Now + FVector::Dist2D(Lead->GetActorLocation(), Target) / LeadSpeed
				+ FVector::Dist2D(Target, Gun->GetActorLocation()) / ReturnSpeed + .35;
			JointPhase = EJointPhase::FollowUp;
			Gun->AttackComponent->PrepareShot(RelayShotAt - Now);
			Runner.RestorePairMarker();
			UpdateMarker(FText::FromString(TEXT("+ !!!")), FLinearColor(1.f,.48f,.02f));
			if (JointAttack == EJointAttack::Barrage) { FRLPlaytest::Event(this, TEXT("twin_barrage"), RelayShotAt - Now); }
			return;
		}
		EndJointAttack(Runner, Now);
		return;
	}
	case EJointPhase::FollowUp:
		if (JointAttack == EJointAttack::Reserve)
		{
			Gun->AttackComponent->FireControlledShot(945.f, nullptr, 18.f);
			EndJointAttack(Runner, Now);
			return;
		}
		JointPhase = EJointPhase::Burst;
		VolleyLeft = bSync || bFeed ? 3 : 5;
		[[fallthrough]];
	case EJointPhase::Burst:
		Gun->AttackComponent->FireControlledShot(1035.f, nullptr, bFeed ? 16.f : 0.f);
		if (bSync) { Lead->AttackComponent->FireControlledShot(900.f); }
		if (--VolleyLeft > 0) { RelayShotAt = Now + (bSync || bFeed ? .3 : .18); return; }
		break;
	case EJointPhase::Sidestep:
		Lead->GetCharacterMovement()->StopMovementImmediately();
		Gun->AttackComponent->FireControlledShot(945.f);
		Runner.UpdateMarker(FText::FromString(TEXT("X !")), FLinearColor(.05f,.86f,1.f));
		JointPhase = EJointPhase::Crossfire;
		RelayShotAt = Now + .62;
		Lead->AttackComponent->PrepareShot(RelayShotAt - Now);
		return;
	case EJointPhase::Crossfire:
		Lead->AttackComponent->FireControlledShot(792.f);
		break;
	case EJointPhase::WingAim:
		ClearWingAim(true);
		EndJointAttack(Runner, Now);
		return;
	default: return;
	}
	if (CoverShotAt == 0. && !bSync && !bFeed && AimWings(Player))
	{
		// Only the two lane guides are armed now.
		RestorePairMarker();
		Runner.RestorePairMarker();
		JointPhase = EJointPhase::WingAim;
		RelayShotAt = Now + .7;
	}
	else { EndJointAttack(Runner, Now); }
}

void URLChamberPracticeComponent::EndJointAttack(URLChamberPracticeComponent& Runner, double Now)
{
	ClearWingAim(false);
	CoverShotAt = 0.;
	VolleyLeft = 0;
	JointPhase = EJointPhase::None;
	PauseEscorts(false);
	for (auto* Unit : {this, &Runner})
	{
		auto* Enemy = CastChecked<ARLEnemyCharacter>(Unit->GetOwner());
		Enemy->AttackComponent->CancelShotPose();
		Enemy->GetCharacterMovement()->StopMovementImmediately();
		Unit->RestorePairMarker();
	}
	NextActionTime = Now + 1.3;
	Runner.NextActionTime = Now + .85;
	NextCombo = Now + (JointAttack == EJointAttack::Reserve ? 2.6 : 1.9);
	if (CrossGroup == ECrossGroup::Asymmetric || CrossGroup == ECrossGroup::Synchronized) { return; }
	JointAttack = JointAttack == EJointAttack::Flank ? EJointAttack::Charge : EJointAttack::Flank;
}
