#include "Enemies/RLOverloadRallyBoss.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLProjectileEvasionComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
	// BuildR03Impact.py authors the links along +X, with their pivot at the proximal joint.
	enum EPart { Chest, Helmet, Left, Right = Left + 6, Meter = Right + 6, CellCount = 7, Total = Meter + CellCount };
	constexpr int32 BurstSegments = 22;
	const FName PartKeys[] = {
		"Torso", "Head", "Arm", "Ram", "Pad", "Thigh", "Shin", "Foot",
		"Arm", "Ram", "Pad", "Thigh", "Shin", "Foot", "Cell"
	};

	FVector BendJoint(const FVector& From, const FVector& To, const FVector& Pole, float Length)
	{
		const FVector Line = To - From;
		const FVector Bend = FVector::VectorPlaneProject(Pole, Line.GetSafeNormal()).GetSafeNormal();
		return (From + To) * 0.5 + Bend * FMath::Sqrt(FMath::Max(0., Length * Length - Line.SizeSquared() * 0.25));
	}
}

void ARLOverloadRallyBoss::CreateImpactRig()
{
	ImpactRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ImpactRig"));
	ImpactRoot->SetupAttachment(GetRootComponent());
	for (int32 I = 0; I < Total; ++I)
	{
		const FName Key = PartKeys[FMath::Min<int32>(I, Meter)];
		const FName Name(*FString::Printf(TEXT("Impact%s%02d"), *Key.ToString(), I));
		auto* PartMesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		PartMesh->SetupAttachment(ImpactRoot);
		PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PartMesh->SetGenerateOverlapEvents(false);
		PartMesh->SetCanEverAffectNavigation(false);
		PartMesh->SetReceivesDecals(false);
		PartMesh->SetCastShadow(I < Meter);
		PartMesh->bDisallowNanite = true;
		ImpactParts.Add(PartMesh);
	}
}

void ARLOverloadRallyBoss::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BindImpactRig();
}

void ARLOverloadRallyBoss::BeginPlay()
{
	Super::BeginPlay();
	BindImpactRig();
}

void ARLOverloadRallyBoss::BindImpactRig()
{
	if (!ImpactRoot || ImpactParts.Num() != Total) { return; }
	bImpactReady = true;
	for (int32 I = 0; I < Total; ++I)
	{
		auto* Asset = ImpactMeshes.FindRef(PartKeys[FMath::Min<int32>(I, Meter)]).Get();
		ImpactParts[I]->SetStaticMesh(Asset);
		bImpactReady &= IsValid(Asset);
	}
	ImpactRoot->SetVisibility(bImpactReady, true);
	GetMesh()->SetVisibility(!bImpactReady);
	RestBody = GetMesh()->GetRelativeTransform();
	PoseImpactRig(0.f, 0.f);
}

void ARLOverloadRallyBoss::Punch(float Strength)
{
	StrikeAge = 0.f;
	StrikeSide = -StrikeSide;
	StrikeForce = Strength;
}

void ARLOverloadRallyBoss::ShowWallImpact(const FHitResult& Wall)
{
	WallTime = GetWorld()->GetTimeSeconds();
	WallNormal = Wall.ImpactNormal.GetSafeNormal2D();
	WallPoint = Wall.bStartPenetrating ? GetActorLocation() - WallNormal * GetSimpleCollisionRadius() : FVector(Wall.ImpactPoint);
	WallPoint.Z = GetActorLocation().Z;
	if (Focus.IsValid()) { Focus->KickWallImpact(WallStrength); }
	if (WallImpactSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, WallImpactSound, WallPoint, .35f + .65f * WallStrength, 1.1f - .25f * WallStrength);
	}
	if (!WallBurst && LaneMesh && RallyDefinition && RallyDefinition->HostileMaterial)
	{
		WallBurst = NewObject<UInstancedStaticMeshComponent>(this, TEXT("RallyWallBurst"));
		WallBurst->SetStaticMesh(LaneMesh);
		WallBurst->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WallBurst->SetGenerateOverlapEvents(false);
		WallBurst->SetCanEverAffectNavigation(false);
		WallBurst->SetCastShadow(false);
		WallBurst->RegisterComponent();
		if (auto* Glow = WallBurst->CreateDynamicMaterialInstance(0, RallyDefinition->HostileMaterial))
		{
			Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(.65f,.06f,1.f));
			Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 8.f);
			Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 1.f);
		}
		for (int32 I = 0; I < BurstSegments; ++I) { WallBurst->AddInstance(FTransform::Identity); }
	}
	if (WallBurst) { WallBurst->SetVisibility(true); }
}

void ARLOverloadRallyBoss::UpdateWallBurst(float Age)
{
	if (!WallBurst || !WallBurst->IsVisible()) { return; }
	if (Age >= .27f) { WallBurst->SetVisibility(false); return; }
	const FVector Tangent = FVector::CrossProduct(FVector::UpVector, WallNormal);
	const float Size = .45f + .55f * WallStrength;
	const float T = FMath::Clamp(Age / .27f, 0.f, 1.f);
	FRandomStream Random(327);
	for (int32 I = 0; I < BurstSegments; ++I)
	{
		const FVector Along = Tangent * (I % 2 ? 1. : -1.);
		const bool bWave = I < 2;
		const FVector Ray = bWave ? Along : (Along * Random.FRandRange(.65f, 1.f) +
			WallNormal * Random.FRandRange(.05f, .8f) + FVector::UpVector * Random.FRandRange(-.12f, .5f)).GetSafeNormal();
		const float Reach = bWave ? 295.f : Random.FRandRange(155.f, 285.f);
		const float Length = bWave ? 130.f : Random.FRandRange(32.f, 72.f);
		const FVector Center = WallPoint + WallNormal * 22. + Ray * Size * (Length * .5f + Reach * T * (2.f - T));
		const FVector Scale = FVector(Length, bWave ? 16. : 8., 8.) * (Size * (1.f - T*T) / 100.f);
		WallBurst->UpdateInstanceTransform(I, FTransform(Ray.Rotation(), Center, Scale), true, I == BurstSegments - 1, true);
	}
}

void ARLOverloadRallyBoss::BeginSweep(float Now)
{
	SweepImpact = NextActionTime;
	SweepSide = PatternStep == 0 ? 1.f : -1.f;
	if (!SweepMID && SweepMaterial && SweepPlane)
	{
		SweepSurface = NewObject<UStaticMeshComponent>(this, TEXT("RallySweep"));
		SweepSurface->SetStaticMesh(SweepPlane);
		SweepSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SweepSurface->SetGenerateOverlapEvents(false);
		SweepSurface->SetCanEverAffectNavigation(false);
		SweepSurface->SetCastShadow(false);
		SweepSurface->RegisterComponent();
		SweepMID = SweepSurface->CreateDynamicMaterialInstance(0, SweepMaterial);
	}
	if (!SweepMID) { return; }
	SweepSurface->SetWorldScale3D(FVector(SweepRadius * .024f));
	SweepSurface->SetVisibility(true);
	SweepMID->SetVectorParameterValue(TEXT("SweepAxis"), FLinearColor(PendingDirection.X, PendingDirection.Y, SweepSide));
	SweepMID->SetScalarParameterValue(TEXT("HalfAngle"), FMath::DegreesToRadians(SweepHalfAngle));
	SweepMID->SetScalarParameterValue(TEXT("Lead"), SweepImpact - Now);
}

void ARLOverloadRallyBoss::EndSweep()
{
	SweepImpact = -1.f;
	if (SweepSurface) { SweepSurface->SetVisibility(false); }
}

void ARLOverloadRallyBoss::UpdateSweep(float Now)
{
	if (SweepImpact < 0.f) { return; }
	const float Age = Now - SweepImpact;
	if (Age >= .22f) { EndSweep(); return; }
	if (!SweepMID) { return; }
	const FVector Center = GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight() - 4.);
	SweepSurface->SetWorldLocation(Center);
	SweepMID->SetVectorParameterValue(TEXT("SweepCenter"), FLinearColor(Center.X, Center.Y, SweepRadius));
	SweepMID->SetScalarParameterValue(TEXT("Age"), Age);
}

void ARLOverloadRallyBoss::PoseImpactRig(float Dt, float Now)
{
	const float WallAge = Now - WallTime;
	UpdateWallBurst(WallAge);
	UpdateSweep(Now);
	if (!bImpactReady) { return; }
	const float Floor = -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const bool bRolling = Evasion->IsDodging();
	// Mirror the roll already computed for the original skeletal mesh around the capsule centre.
	const FQuat Roll = bRolling ? GetMesh()->GetRelativeRotation().Quaternion() * RestBody.GetRotation().Inverse() : FQuat::Identity;
	const FVector Lift = bRolling ? GetMesh()->GetRelativeLocation() - Roll.RotateVector(RestBody.GetLocation()) : FVector::ZeroVector;
	const float Bounce = WallStrength * FMath::SmoothStep(.025f, .10f, WallAge) * (1.f - FMath::SmoothStep(.10f, .24f, WallAge));
	ImpactRoot->SetRelativeLocationAndRotation(Lift + GetActorTransform().InverseTransformVector(WallNormal * 32. * Bounce), Roll);

	Fall = FMath::FInterpConstantTo(Fall, IsExposed() ? 1.f : 0.f, Dt, IsExposed() ? 3.7f : 1.5f);
	const float Down = FMath::SmoothStep(0.f, 1.f, Fall);
	const float Up = 1.f - Down;
	const auto Brace = [](float Age)
	{
		return FMath::SmoothStep(0.f, .055f, Age) * (1.f - FMath::SmoothStep(.055f, .25f, Age));
	};
	const float Recoil = Up * FMath::Max(.6f * Brace(Now - PerfectTime), WallStrength * Brace(WallAge));
	const float Strike = StrikeForce * FMath::Square(FMath::Max(0.f, 1.f - StrikeAge / 0.26f));
	StrikeAge = FMath::Min(1.f, StrikeAge + Dt);
	Flinch = FMath::Max(0.f, Flinch - Dt * 6.f);
	const bool bSpread = Phase == EPhase::Combat && Attack == EAttack::Orbit && PatternStep > 0;
	const bool bSlam = Phase == EPhase::Combat && Attack == EAttack::Slam && PatternStep > 0;
	const float AgeFromHit = Now - SweepImpact;
	const float Swing = FMath::SmoothStep(-.095f, .095f, AgeFromHit);
	const float Weight = SweepImpact < 0.f ? 0.f : FMath::SmoothStep(0.f, .19f, Now - CounterStart) *
		(1.f - FMath::SmoothStep(.1f, .22f, AgeFromHit));
	const float Drive = Weight * FMath::Sin(PI * Swing);
	const bool bWindup = (bSlam && PatternStep % 2 == 1) || Phase == EPhase::Charging || (Phase == EPhase::Rally && PendingSpeed > 0.f);
	const float Duration = NextActionTime - CounterStart;
	const float Windup = bWindup ? FMath::SmoothStep(0.f, 1.f, 1.f - (NextActionTime - Now) / FMath::Max(.01f, Duration)) : 0.f;
	const bool bMoving = TravelSeconds > 0.f;
	const bool bDash = bMoving && Phase == EPhase::Combat && Attack == EAttack::Dash;
	Gait += Dt * (bDash ? 22.f : 13.f);
	const float Step = bMoving ? FMath::Sin(Gait) : 0.f;
	const float Sway = Up * (2.f * FMath::Sin(Now * 3.f) + 4.f * Step);
	const bool bFinisher = Phase == EPhase::Rally && Counter == ECounter::Final && HealthPhase() == 4;
	const float Twist = Weight * SweepSide * (35.f - 89.f * Swing) +
		((bSlam || bFinisher) ? 0.f : StrikeSide * (Windup * 19.f + Strike * 15.f));
	const FVector Body(3 + 24 * Drive - 8 * Weight + 15 * Down - 9 * Windup + 7 * Strike - 9 * Flinch - 14 * Recoil, Sway,
		Floor + 122 - 51 * Down - 10 * Windup - (bDash ? 14 : 0) + 1.8 * FMath::Sin(Now * 4.f) + 5 * Flinch - 15 * Recoil);
	const FRotator Attitude(-9 - 20 * Down + 13 * Windup - 12 * Strike + 12 * Flinch + 20 * Recoil, Twist, -Sway);
	const FTransform ChestPose(Attitude, Body);
	ImpactParts[Chest]->SetRelativeTransform(ChestPose);
	ImpactParts[Helmet]->SetRelativeLocationAndRotation(ChestPose.TransformPosition(FVector(33,0,7)),
		FRotator(-6 - 39 * Down + 21 * Flinch, Twist * .4f, -Sway));

	const int32 Lit = IsExposed() ? 0 : FMath::Clamp(1 + FMath::RoundToInt(6.f * ShieldTintProgress), 1, 7);
	for (int32 I = 0; I < CellCount; ++I)
	{
		auto* Cell = ImpactParts[Meter + I].Get();
		Cell->SetRelativeLocationAndRotation(ChestPose.TransformPosition(FVector(-21, (I - 3) * 7, 34)), Attitude);
		Cell->SetVisibility(I < Lit);
	}

	auto Link = [this](int32 Index, const FVector& A, const FVector& B, double Span)
	{
		const FVector Axis = B - A;
		ImpactParts[Index]->SetRelativeTransform(FTransform(Axis.Rotation(), A, FVector(Axis.Size()/Span, 1, 1)));
	};
	for (int32 Side : {-1, 1})
	{
		const int32 Base = Side < 0 ? Left : Right;
		const float Reach = bFinisher ? Strike - Windup : bSlam ? Strike : (Side == StrikeSide ? Strike : -Windup);
		const float LiftArms = bFinisher ? 42.f * Windup : bSlam ? 80.f * Windup - 60.f * Strike : 0.f;
		const FVector Shoulder = ChestPose.TransformPosition(FVector(0, 44 * Side, 0));
		FVector Elbow(-14 - 17 * Windup + 16 * Reach + 15 * Down, Side * (65 + (bSpread ? 32 : 0) - 9 * Down + 22 * Recoil),
			Floor + 84 + .6f * LiftArms + 10 * Windup - 40 * Down + 6 * Reach);
		FVector Pad(43 + 19 * Reach + 6 * Down, Side * (43 + (bSpread ? 108 : 0) - 29 * Reach - 7 * Down + 48 * Recoil),
			Floor + 91 + LiftArms + 7 * Reach - 66 * Down + Sway * Side);
		if (Weight > 0.f && Side == SweepSide)
		{
			const float Angle = SweepSide * (84.f - 168.f * Swing);
			const FVector ArmRay = FVector::ForwardVector.RotateAngleAxis(Angle, FVector::UpVector);
			const FVector Fist = FVector(16, 0, Floor + 123 - 44 * Swing) + ArmRay * (102 + 68 * Drive);
			Pad = FMath::Lerp(Pad, Fist, Weight);
			Elbow = FMath::Lerp(Elbow, BendJoint(Shoulder, Fist, FVector(-.5, Side, .35), 75.f), Weight);
		}
		Link(Base, Shoulder, Elbow, 48.);
		Link(Base + 1, Elbow, Pad, 63.);
		ImpactParts[Base + 2]->SetRelativeLocationAndRotation(Pad, (Pad-Elbow).Rotation());

		const float LiftFoot = FMath::Max(0.f, Step * Side);
		const FVector Hip(Body.X - 10, Side * 14, Body.Z - 37 + 10 * Down);
		const FVector Ankle(-12 - Side * SweepSide * 17 * Weight + Side * (20 + 19 * Step) - 23 * Down, Side * (43 - 14 * Down),
			Floor + 14 + 14 * LiftFoot);
		const FVector Knee = BendJoint(Hip, Ankle, FVector(1, Side * .35, -1.3 * Down), 49.f);
		Link(Base + 3, Hip, Knee, 48.);
		Link(Base + 4, Knee, Ankle, 48.);
		ImpactParts[Base + 5]->SetRelativeLocationAndRotation(Ankle, FRotator(9 * LiftFoot, 17 * Side, 0));
	}
}
