#include "Enemies/RLOverloadRallyBoss.h"
#include "Camera/CameraComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/RLPlayerCharacter.h"

void ARLOverloadRallyBoss::AddCharge(APawn& Player, const FVector& At, float Damage)
{
	if (Damage <= 0.f) { return; }
	const float Goal = GetRallyDamageThreshold();
	RallyDamage = FMath::Min(RallyDamage + Damage, Goal + (bRetry ? 0.f : 4.f));
	PlayOverloadShieldHit(&Player, At, .8f + .4f * RallyDamage / Goal);
}

void ARLOverloadRallyBoss::OnOrdinaryParry(APawn& Player)
{
	if (Phase != EPhase::Combat || Attack != EAttack::Gravity || PatternStep == 0) { return; }
	RecoilSeconds = .14f;
	PlayerRecoil = (Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 160.;
}

void ARLOverloadRallyBoss::ClearSpecial()
{
	OrbitMask = 0;
	if (OrbitVisual) { OrbitVisual->SetVisibility(false); }
	GravityHits = 0;
	if (Arcs) { Arcs->SetVisibility(false); }
}

FVector ARLOverloadRallyBoss::OrbPosition(int32 Index, float Now) const
{
	const float Angle = Index * 45.f + (Now - SpecialStart) * 90.f;
	return GetActorLocation() + FVector(215, 0, 0).RotateAngleAxis(Angle, FVector::UpVector);
}

void ARLOverloadRallyBoss::UpdateSpecial(APawn& Player, float Now, float Dt)
{
	const FVector Gap = Player.GetActorLocation() - GetActorLocation();
	const FVector Aim = Gap.GetSafeNormal2D();
	if (Attack == EAttack::Dash && PatternStep == 1 && HealthPhase() >= 2 && NextActionTime - Now > .35f)
	{
		PendingDirection = Aim;
		ShowLane(DashStart, DashStart + Aim * 1150., 10.f);
	}
	if (Attack == EAttack::Gravity)
	{
		const auto* Character = Cast<ARLPlayerCharacter>(&Player);
		if (RecoilSeconds <= 0.f && (!Character || !Character->IsRolling()))
		{
			Player.AddActorWorldOffset(-Aim * FMath::Clamp(float(Gap.Size2D()) - 125.f, 0.f, 265.f * Dt), true);
		}
		return;
	}
	if (Attack != EAttack::Orbit || !OrbitMask) { return; }
	if (Gap.Size2D() > 520.) { AddActorWorldOffset(Aim * (90.f * Dt), true); }

	// Query only the orbit neighborhood. Include split returns as well as the original ball.
	TArray<FOverlapResult> Nearby;
	GetWorld()->OverlapMultiByObjectType(Nearby, GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldDynamic), FCollisionShape::MakeSphere(340.f));
	for (const auto& Hit : Nearby)
	{
		auto* Ball = Cast<ARLProjectile>(Hit.GetActor());
		if (!Ball || !Ball->IsPoolActive() || Ball->IsFadingOut() || !Ball->IsReflected() ||
			Ball->GetInstigator() != &Player) { continue; }
		const FVector End = Ball->GetActorLocation();
		const FVector Start = End - Ball->GetVelocity() * Dt;
		for (int32 I = 0; I < 8; ++I)
		{
			if (!(OrbitMask & (1 << I))) { continue; }
			const FVector Location = OrbPosition(I, Now);
			if (FMath::PointDistToSegmentSquared(Location, Start, End) >
				FMath::Square(33.f + Ball->GetCollisionSphere()->GetScaledSphereRadius())) { continue; }
			OrbitMask &= ~(1 << I);
			AddCharge(Player, Location, Ball->GetDamageAmount() + 1.f);
			Ball->ReturnToPool();
			break;
		}
	}
	for (int32 I = 0; I < 8; ++I)
	{
		const double Size = (OrbitMask & (1 << I)) ? .66 : 0.;
		OrbitVisual->UpdateInstanceTransform(I, FTransform(FQuat::Identity, OrbPosition(I, Now), FVector(Size)), true, I == 7, true);
	}
}

void ARLOverloadRallyBoss::StepSpecial(APawn& Player, float Now)
{
	const FVector Aim = (Player.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (!RallyDefinition) { FinishPattern(Now, 1.f); return; }
	if (PatternStep == 0)
	{
		SpecialStart = Now;
		SetActorRotation(Aim.Rotation());
		if (RallyChargeSound) { UGameplayStatics::PlaySoundAtLocation(this, RallyChargeSound, GetActorLocation()); }
		if (Attack == EAttack::Gravity)
		{
			StartGravityView(Player);
			const auto* Character = Cast<ARLPlayerCharacter>(&Player);
			PlayerHealthAtGravityStart = Character ? Character->GetCurrentHealth() : 0.f;
			PatternStep = 1;
			NextActionTime = Now + .45f;
			return;
		}
		if (!OrbitVisual)
		{
			OrbitVisual = NewObject<UInstancedStaticMeshComponent>(this, TEXT("RallyOrbit"));
			OrbitVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			OrbitVisual->SetCanEverAffectNavigation(false);
			OrbitVisual->SetCastShadow(false);
			OrbitVisual->SetStaticMesh(OrbMesh);
			OrbitVisual->RegisterComponent();
			if (auto* Glow = OrbitVisual->CreateDynamicMaterialInstance(0, RallyDefinition->HostileMaterial))
			{
				Glow->SetVectorParameterValue(TEXT("ProjectileColor"), URLProjectileSpecialComponent::OrbitColor);
				Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 5.f);
				Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 1.f);
			}
			for (int32 I = 0; I < 8; ++I) { OrbitVisual->AddInstance(FTransform::Identity); }
		}
		OrbitMask = 0xff;
		OrbitVisual->SetVisibility(true);
		PatternStep = 1;
		UpdateSpecial(Player, Now, 0.f);
		NextActionTime = Now + .85f;
		return;
	}

	if (Attack == EAttack::Gravity)
	{
		if (PatternStep <= 4)
		{
			FireVolley(Aim, 1, 0.f);
			NextActionTime = SpecialStart + (PatternStep == 4 ? 3.f : .45f + PatternStep * .6f);
			++PatternStep;
			return;
		}
		Punch(1.5f);
		AttackComponent->PlayLaunchSound(RallyDefinition, GetActorLocation());
		if (FVector::Dist2D(Player.GetActorLocation(), GetActorLocation()) <= 320.)
		{
			auto* Character = Cast<ARLPlayerCharacter>(&Player);
			if (Character && Character->IsRolling()) { Character->TryRewardPerfectDodge(1.f); }
			else { UGameplayStatics::ApplyDamage(&Player, 1.f, GetController(), this, nullptr); }
		}
		FinishPattern(Now, 1.f);
		return;
	}

	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	const int32 Remaining = FPlatformMath::CountBits64(OrbitMask);
	const int32 Count = Remaining == 2 ? 2 : 1;
	for (int32 N = 0; Pool && OrbitMask && N < Count; ++N)
	{
		const int32 Index = FPlatformMath::CountTrailingZeros(uint32(OrbitMask));
		OrbitMask &= ~(1 << Index);
		const FVector Origin = OrbPosition(Index, Now);
		const FVector Ray = (Player.GetActorLocation() - Origin).GetSafeNormal2D();
		if (auto* Shot = Pool->AcquireProjectile(ProjectileClass, FTransform(Ray.Rotation(), Origin), this, this))
		{
			Shot->InitializeFromDefinition(RallyDefinition, nullptr, false);
			if (IsOvercharged()) { Shot->SetProjectileSpeed(Shot->GetBaseSpeed() * 1.2f, Ray); }
			Shot->GetSpecialComponent()->ConfigureOrbitShot(Player);
		}
	}
	if (Remaining) { AttackComponent->PlayLaunchSound(RallyDefinition, GetActorLocation()); }
	if (!OrbitMask || !Pool) { FinishPattern(Now, 1.f); }
	else { NextActionTime = Now + AttackInterval(.37f); }
}

void ARLOverloadRallyBoss::StartGravityView(APawn& Player)
{
	StopGravityView();
	auto* Camera = Player.FindComponentByClass<UCameraComponent>();
	if (!Camera || !GravityMaterial) { return; }
	if (!GravityMID) { GravityMID = UMaterialInstanceDynamic::Create(GravityMaterial, this); }
	if (!GravityMID) { return; }
	GravityCamera = Camera;
	GravityMID->SetVectorParameterValue(TEXT("FieldTiming"), FLinearColor::Transparent);
	GravityMID->SetVectorParameterValue(TEXT("FieldShape"), FLinearColor(DistortionStrength, WaveSpeed, VortexStrength));
	Camera->AddOrUpdateBlendable(GravityMID.Get());
}

void ARLOverloadRallyBoss::StopGravityView()
{
	if (GravityCamera.IsValid() && GravityMID) { GravityCamera->RemoveBlendable(GravityMID.Get()); }
	GravityCamera.Reset();
	GravityAlpha = 0.f;
	for (auto& Ball : GravityBalls) { Ball = {}; }
}

void ARLOverloadRallyBoss::EndPlay(const EEndPlayReason::Type Reason)
{
	StopGravityView();
	Super::EndPlay(Reason);
}

void ARLOverloadRallyBoss::UpdateGravityView(APawn& Player, float Now, float Dt)
{
	const bool bPulling = Phase == EPhase::Combat && Attack == EAttack::Gravity && PatternStep > 0;
	const float Age = Now - SpecialStart;
	GravityAlpha = bPulling ? FMath::SmoothStep(0.f, .24f, Age) : FMath::Max(0.f, GravityAlpha - Dt / .17f);
	if (!bPulling && GravityAlpha <= 0.f) { StopGravityView(); return; }

	const FVector Center = GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight());
	const FVector Hero = Player.GetActorLocation();
	GravityMID->SetVectorParameterValue(TEXT("FieldCenter"), FLinearColor(Center.X, Center.Y, Center.Z));
	GravityMID->SetVectorParameterValue(TEXT("HeroPos"), FLinearColor(Hero.X, Hero.Y, Hero.Z));
	GravityMID->SetVectorParameterValue(TEXT("FieldTiming"), FLinearColor(Age, GravityAlpha, GravityRadius));
	static const FName BallNames[] = {TEXT("Ball0"), TEXT("Ball1"), TEXT("Ball2"), TEXT("Ball3")};
	for (int32 I = 0; I < UE_ARRAY_COUNT(GravityBalls); ++I)
	{
		const auto& Ball = GravityBalls[I];
		const auto* Shot = Ball.Shot.Get();
		const bool bActive = Shot && Shot->IsPoolActive() && Shot->GetLaunchSerial() == Ball.Serial;
		const FVector Pos = bActive ? Shot->GetActorLocation() : Center;
		GravityMID->SetVectorParameterValue(BallNames[I], FLinearColor(Pos.X, Pos.Y, Pos.Z));
	}
}
