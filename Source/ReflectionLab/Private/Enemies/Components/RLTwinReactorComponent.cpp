#include "Enemies/Components/RLTwinReactorComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Combat/RLExplosionVisual.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemySpawnVisualComponent.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// +X goes from proximal joint to distal joint in BuildR04Twins.py.
	enum ETwinPiece { Body, Head, Badge, Left, Right = Left + 7, Cell = Right + 7, Coupler = Cell + 3, Count };
	const TCHAR* const PartNames[] = {
		TEXT("Body"), TEXT("Head"), TEXT("Badge"),
		TEXT("LeftArm"), TEXT("LeftFore"), TEXT("LeftHand"), TEXT("LeftThigh"), TEXT("LeftShin"), TEXT("LeftFoot"), TEXT("LeftRail"),
		TEXT("RightArm"), TEXT("RightFore"), TEXT("RightHand"), TEXT("RightThigh"), TEXT("RightShin"), TEXT("RightFoot"), TEXT("RightRail"),
		TEXT("Cell0"), TEXT("Cell1"), TEXT("Cell2"), TEXT("Coupler")
	};
	static_assert(UE_ARRAY_COUNT(PartNames) == Count);
	const FName GunParts[] = { "GunBody","Helmet","Plus","GunArm","GunFore","Fist","GunThigh","GunShin","Boot","Shoulder",
		"GunArm","Cannon","Fist","GunThigh","GunShin","Boot","Shoulder","Lens","Lens","Lens","Dock" };
	const FName DashParts[] = { "DashBody","Helmet","Cross","DashArm","DashFore","Palm","DashThigh","Spring","Toe","Fin",
		"DashArm","DashFore","Palm","DashThigh","Spring","Toe","Fin","Strip","Strip","Strip","Dock" };
	static_assert(UE_ARRAY_COUNT(GunParts) == Count && UE_ARRAY_COUNT(DashParts) == Count);

	void Cosmetic(UStaticMeshComponent& Part)
	{
		Part.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part.SetGenerateOverlapEvents(false);
		Part.SetCanEverAffectNavigation(false);
		Part.SetReceivesDecals(false);
		Part.bDisallowNanite = true;
	}
}

void ARLCrossReturnBoss::CreateReactorRig()
{
	for (int32 I = 0; I < Count; ++I)
	{
		const FName Name(*FString::Printf(TEXT("Twin%s"), PartNames[I]));
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Reactor);
		Cosmetic(*Part);
		Part->SetCastShadow(I < Cell);
		Reactor->Parts.Add(Part);
	}
}

void ARLCrossReturnBoss::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Reactor->Preview(*this);
}

URLTwinReactorComponent::URLTwinReactorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

bool URLTwinReactorComponent::BindMeshes(ARLCrossReturnBoss& Unit, bool bRunner)
{
	const FName* Keys = bRunner ? DashParts : GunParts;
	bool bComplete = Parts.Num() == Count;
	for (int32 I = 0; bComplete && I < Count; ++I)
	{
		bComplete = Parts[I] && IsValid(Meshes.FindRef(Keys[I]).Get());
	}
	SetVisibility(bComplete, true);
	Unit.GetMesh()->SetVisibility(!bComplete);
	if (!bComplete) { return false; }
	for (int32 I = 0; I < Count; ++I)
	{
		Parts[I]->SetStaticMesh(Meshes.FindRef(Keys[I]));
	}
	Parts[Right+2]->SetVisibility(bRunner);
	return true;
}

void URLTwinReactorComponent::Preview(ARLCrossReturnBoss& Unit)
{
	if (!IsDeployed() && BindMeshes(Unit, bPreviewRunner)) { Pose(bPreviewRunner, 1.f, 0.f, 0.f, 0.f, 0.f); }
}

void URLTwinReactorComponent::BindPair(ARLCrossReturnBoss& Unit, ARLCrossReturnBoss& Partner)
{
	if (!BindMeshes(Unit, Unit.IsRunner())) { return; }
	if (Lights.IsEmpty())
	{
		Lights.SetNum(Count);
		for (const int32 I : {int32(Body), int32(Badge), Left+4, Right+4, Left+5, Right+5, Left+6, Right+6,
			int32(Cell), Cell+1, Cell+2, int32(Coupler)})
		{
			Lights[I] = Parts[I]->CreateDynamicMaterialInstance(0);
		}
		if (Lights[Body])
		{
			Lights[Body]->SetScalarParameterValue(TEXT("Roughness"), .63f);
			Lights[Body]->SetScalarParameterValue(TEXT("Metal"), .22f);
		}
	}
	FLinearColor Color;
	Unit.GetProjectileOriginTint(Color);
	if (Lights[Coupler]) { Lights[Coupler]->SetVectorParameterValue(TEXT("Tint"), Color); }
	if (Lights[Badge]) { Lights[Badge]->SetVectorParameterValue(TEXT("Tint"), Color); }
	DockCenter = (Unit.GetActorLocation() + Partner.GetActorLocation()) * .5;
	DockAxis = (Partner.GetActorLocation() - Unit.GetActorLocation()).GetSafeNormal2D();
	Age = Step = Stride = Fold = Flash = Open = Recoil = 0.f;
	SetComponentTickEnabled(true);
	UpdateRig(0.f);
}

void URLTwinReactorComponent::Stow()
{
	SetComponentTickEnabled(false);
	SetVisibility(false, true);
	// Keep the size authored on the Blueprint when this pool slot changes roles.
	SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
}

void URLTwinReactorComponent::TickComponent(float Dt, ELevelTick Tick, FActorComponentTickFunction* Function)
{
	Super::TickComponent(Dt, Tick, Function);
	UpdateRig(Dt);
}

void URLTwinReactorComponent::UpdateRig(float Dt)
{
	const auto& Unit = *CastChecked<ARLCrossReturnBoss>(GetOwner());
	const auto* Other = Unit.GetLinkedTwin();
	if (!Other) { Stow(); return; }

	const float Spawn = Unit.SpawnVisualComponent->GetSpawnProgress();
	const float Split = FMath::SmoothStep(.16f, .96f, Spawn);
	const float Facing = FMath::FindDeltaAngleDegrees(Unit.GetActorRotation().Yaw, (-DockAxis).Rotation().Yaw);
	const FVector Dock = DockCenter - DockAxis * (49. * GetComponentScale().X);
	const FVector Offset = Unit.GetActorTransform().InverseTransformPosition(Dock);
	SetRelativeLocationAndRotation(Offset * (1.f-Split), FRotator(0, (1.f-Split)*Facing, 0));

	Age += Dt;
	const bool bBoost = Unit.IsRunner() && Unit.Dash && Unit.Dash->IsCharging();
	const bool bPrimed = Unit.IsRescuePrimed();
	const bool bPrepare = Unit.IsWindingUp();
	const bool bLocked = bPrepare && Unit.Dash->IsDirectionLocked();
	const float Speed = Unit.GetVelocity().Size2D();
	Stride = FMath::FInterpTo(Stride, FMath::Min(float(Speed / 270.f), 1.f), Dt, 14.f);
	Step += Dt * FMath::Min(24.f, Speed * .043f);
	Fold = FMath::FInterpConstantTo(Fold, (bBoost || bLocked) ? 1.f : bPrepare ? .68f : bPrimed && Unit.IsRunner() ? .46f : 0.f, Dt, 4.8f);
	Open = FMath::FInterpConstantTo(Open, Unit.StaggerLeft > 0.f ? 1.f : Unit.RepairLeft > 0.f ? .4f : 0.f, Dt, 4.f);
	float Charge = 0.f;
	if (Unit.InterruptedLeft <= 0.f && Open <= .5f && Unit.RecoveryLeft <= 0.f && Spawn >= 1.f)
	{
		const float Window = Unit.VolleyLeft ? .21f : .54f;
		Charge = bBoost ? 1.35f : bPrepare ? Fold : FMath::Clamp(1.f - Unit.ShotDelay / Window, 0.f, 1.f);
	}
	if (bPrimed) { Charge = FMath::Max(Charge, .77f + .17f * FMath::Sin(Age * 12.f)); }
	const auto* Runner = Unit.IsRunner() ? &Unit : Other;
	if (Runner->CrossfireWarning > 0.f)
	{
		const float Alpha = 1.f - Runner->CrossfireWarning / (Runner->bSecondVolley ? .65f : 1.f);
		const bool bFirst = Unit.IsRunner() == Runner->bSecondVolley;
		Charge = FMath::Clamp(Alpha * 1.35f + (bFirst ? .32f : -.26f), 0.f, 1.f);
	}
	// Both ends sample the receiver's clock, including a bat-induced reverse pulse.
	const bool bReceiver = Unit.BackflowLeft > 0.f || Unit.RepairLeft > 0.f;
	const auto& Target = bReceiver ? Unit : *Other;
	const bool bReverse = Target.BackflowLeft > 0.f;
	const float Direction = Target.RepairLeft <= 0.f && !bReverse ? 0.f : (bReceiver == bReverse ? 1.f : -1.f);
	const float Transfer = bReverse ? 1.f - Target.BackflowLeft / .24f :
		(ARLCrossReturnBoss::RepairDuration - Target.RepairLeft) * .85f;
	const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const float Yaw = Camera ? Camera->GetCameraRotation().Yaw - GetComponentRotation().Yaw : 0.f;
	Pose(Unit.IsRunner(), Spawn, Charge, Transfer, Direction, Yaw);
	Flash = FMath::Max(0.f, Flash - Dt * 7.f);
	Recoil = FMath::Max(0.f, Recoil - Dt * 6.5f);
}

void URLTwinReactorComponent::Pose(bool bRunner, float Spawn, float Charge, float Transfer, float Direction, float Yaw)
{
	const float Rise = FMath::SmoothStep(.07f, .82f, Spawn);
	const float Down = FMath::Max(1.f-Rise, Open);
	const float Sway = FMath::Sin(Step) * Stride;
	const float Idle = FMath::Sin(3.6f*Age) * (1.f-Down);
	const float Kick = Recoil * Recoil;
	const float Rush = FMath::Clamp((Charge-1.f)*3.f, 0.f, 1.f);
	const float Brace = Fold - .65f*Rush;
	// Local centimetres above the existing capsule floor, never move the gameplay root.
	// GetSimpleCollisionHalfHeight returns zero while the spawn lock disables collision.
	const auto* Capsule = CastChecked<ARLCrossReturnBoss>(GetOwner())->GetCapsuleComponent();
	const double Floor = -Capsule->GetUnscaledCapsuleHalfHeight() / FMath::Max(.001, GetRelativeScale3D().Z);
	const FVector Chest((bRunner ? 12. : -3.) + 12.*Rush - 6.*Kick - 7.*Flash,
		Sway*4., Floor + (bRunner ? 109. : 112.) + Idle*1.7 - Down*42. - Brace*21. + 4.*FMath::Abs(Sway));
	const FRotator Tilt(-5.-6.*Down-6.*Fold+4.*Kick, 0, 3.*Sway);
	const FTransform Frame(Tilt, Chest);
	const auto At = [&Frame](double X, double Y, double Z) { return Frame.TransformPosition(FVector(X,Y,Z)); };
	Parts[Body]->SetRelativeTransform(Frame);
	Parts[Head]->SetRelativeLocationAndRotation(At(bRunner ? 36. : 34.,0,9.-7.*Down), FRotator(-9.-32.*Down+6.*Flash,0,0));
	// The luminous sign turns within the panel so + and x never exchange identities during a turn.
	Parts[Badge]->SetRelativeLocationAndRotation(At(-5,0,34), Tilt.Quaternion()*FRotator(0,Yaw,0).Quaternion());
	const auto Link = [this](int32 Index, const FVector& A, const FVector& B, double Length)
	{
		const FVector Axis = B-A;
		Parts[Index]->SetRelativeTransform(FTransform(Axis.Rotation(), A, FVector(Axis.Size()/Length,1,1)));
	};
	for (int32 Side : {-1,1})
	{
		const int32 Base = Side < 0 ? Left : Right;
		const float Swing = Sway*Side;
		const float Lift = FMath::Max(0.f, FMath::Cos(Step)*Side) * Stride;
		const FVector Hip = Chest + FVector(bRunner ? -21 : 0, Side*(bRunner ? 16 : 22), -45 + Down*10.);
		const double Reach = bRunner ? (Side < 0 ? 57. + 30.*Brace : 48. + 14.*Brace) : 17.;
		const FVector Ankle(Side*Reach + Swing*26., Side*(bRunner ? 30. : 41.), Floor + 14. + Lift*21.);
		const FVector Axis = Ankle-Hip;
		const FVector Pole = FVector::VectorPlaneProject(FVector(1,Side*.65,0),Axis.GetSafeNormal()).GetSafeNormal();
		const double Leg = bRunner ? 50. : 40.;
		FVector Knee = (Hip+Ankle)*.5 + Pole*FMath::Sqrt(FMath::Max(0., Leg*Leg-Axis.SizeSquared()*.25));
		Knee.Z = FMath::Max(Knee.Z, Floor + (bRunner ? 12. : 19.));
		Link(Base+3,Hip,Knee,Leg);
		Link(Base+4,Knee,Ankle,Leg);
		Parts[Base+5]->SetRelativeLocationAndRotation(Ankle, FRotator(-10.*Lift, Side*15.,0));

		const FVector Shoulder = At(bRunner ? -10. : 0., Side*(bRunner ? 29. : 49.),0);
		FVector Elbow, Wrist;
		if (bRunner)
		{
			Elbow = Shoulder + FVector(-35.-Swing*10.+38.*Down, Side*(14.+10.*Fold), -9.-20.*Down+10.*Rush);
			Wrist = Elbow + FVector(-34.+Swing*13.+42.*Down,Side*(6.+12.*Down), -9.-16.*Down+9.*Fold);
			Parts[Base+6]->SetRelativeLocationAndRotation(At(-7,Side*(27.+16.*Down),24.),
				FRotator(-15.-16.*Down+13.*Fold, Side*(6.+22.*Down-15.*Fold),Side*7.));
		}
		else
		{
			const bool bGun = Side > 0;
			Elbow = Shoulder + FVector(bGun ? 12.+9.*Charge-13.*Kick : -13., Side*((bGun ? 14. : 23.)+10.*Down), bGun ? -24.+10.*Charge : -30.);
			Wrist = Elbow + (bGun ? FVector(52.-7.*Kick,-12.,-4.+6.*Charge-9.*Down+5.*Kick) :
				FVector(29.+10.*Down, -3.-7.*Down, -21.+5.*Idle+7.*Down));
			Parts[Base+6]->SetRelativeLocationAndRotation(Shoulder, FRotator(8.*Idle+32.*Charge,0,Side*24.*Down));
		}
		Link(Base,Shoulder,Elbow,37.);
		Link(Base+1,Elbow,Wrist,bRunner ? 36. : Side > 0 ? 54. : 38.);
		Parts[Base+2]->SetRelativeTransform(FTransform((Wrist-Elbow).Rotation(), Wrist,FVector(1,Side,1)));
		if (Side > 0 && !bRunner)
		{
			const FTransform Barrel = Parts[Base+1]->GetRelativeTransform();
			for (int32 I=0; I<3; ++I)
			{
				Parts[Cell+I]->SetRelativeLocationAndRotation(Barrel.TransformPosition(FVector(54,(I-1)*16,0)),Barrel.GetRotation());
			}
		}
	}
	if (bRunner)
	{
		for (int32 I=0; I<3; ++I)
		{
			const float Boost = Rush * (I == 1 ? 1.f : .65f);
			Parts[Cell+I]->SetRelativeTransform(FTransform(Tilt,At(-38.-32.*Boost,(I-1)*7.,21.+7.*Boost),
				FVector(1.f+7.f*Boost,1.,1.)));
		}
	}
	Parts[Coupler]->SetVisibility(Spawn < .83f);
	if (Spawn < .83f)
	{
		const float Size = 1.f-FMath::SmoothStep(.28f,.83f,Spawn);
		Parts[Coupler]->SetRelativeTransform(FTransform(FRotator(0,180,0),FVector(-49,0,53.-102.*Spawn),FVector(Size,Size,1)));
	}
	if (Lights.Num() != Count) { return; }
	const auto* Partner = CastChecked<ARLCrossReturnBoss>(GetOwner())->GetLinkedTwin();
	const bool bGuardSource = Partner && Partner->HasTwinGuard();
	const float Pulse = Direction == 0.f ? 0.f : .5f+.5f*FMath::Cos(UE_TWO_PI*(3.f*Transfer+(Direction>0.f ? .5f : 0.f)));
	for (int32 I=0; I<Count; ++I)
	{
		auto* Light = Lights[I].Get();
		if (!Light) { continue; }
		float Glow = (1.8f+2.f*Charge+6.f*Pulse+8.f*Kick)*(1.f-.79f*Down)+12.f*Flash;
		if (I == Badge) { Glow = bGuardSource ? 5.f + 1.5f*FMath::Sin(Age*7.f) : 1.6f + 1.4f*Pulse + 3.f*Flash; }
		if (I == Coupler) { Glow = 5.f; }
		if (I>=Cell && I<Coupler)
		{
			const int32 N = I-Cell;
			const float Ignition = FMath::Clamp(Charge*3.f-N,0.f,1.f);
			const float Power = FMath::Clamp(.13f + Ignition + Kick + Pulse, .13f, 1.f);
			Light->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Power,Power,Power));
			Glow = .1f + 6.f*Ignition + 10.f*Kick;
			if (Direction != 0.f) { Glow += 6.f*(1.f+FMath::Cos(UE_TWO_PI*(Transfer*3.f-Direction*N/3.f))); }
		}
		Light->SetScalarParameterValue(TEXT("Glow"), Glow);
	}
}

void URLTwinReactorComponent::CollapseWith(const URLTwinReactorComponent& Partner, UStaticMesh* Shard, UMaterialInterface* Material)
{
	if (!IsDeployed() || !Partner.IsDeployed()) { return; }
	const FVector Mid = (GetComponentLocation()+Partner.GetComponentLocation())*.5;
	auto* Effect = GetWorld()->SpawnActor<ARLTwinReactorCollapse>(Mid, FRotator::ZeroRotator);
	if (!Effect) { return; }
	Effect->SetDebris(Shard, Material);
	for (const URLTwinReactorComponent* Rig : {static_cast<const URLTwinReactorComponent*>(this), &Partner})
	{
		const FVector Facing = (Mid-Rig->GetComponentLocation()).GetSafeNormal2D();
		for (int32 I=0; I<Coupler; ++I)
		{
			if (Rig->Parts[I]->IsVisible()) { Effect->AddPiece(*Rig->Parts[I], I, Facing); }
		}
	}
}

ARLTwinReactorCollapse::ARLTwinReactorCollapse()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Convergence")));
}

void ARLTwinReactorCollapse::SetDebris(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	DebrisMesh = Mesh;
	DebrisMaterial = Material;
}

void ARLTwinReactorCollapse::AddPiece(UStaticMeshComponent& Piece, int32 Index, const FVector& Facing)
{
	auto* Copy = NewObject<UStaticMeshComponent>(this);
	Cosmetic(*Copy);
	Copy->SetupAttachment(GetRootComponent());
	Copy->SetStaticMesh(Piece.GetStaticMesh());
	Copy->RegisterComponent();
	Copy->SetWorldTransform(Piece.GetComponentTransform());
	auto* Glow = Copy->CreateDynamicMaterialInstance(0);
	if (Glow) { Glow->SetScalarParameterValue(TEXT("Glow"), 5.f); }
	Pieces.Add(Copy);
	Start.Add(Copy->GetRelativeTransform());
	const FVector RigScale = Piece.GetAttachParent()->GetComponentScale();
	const FTransform Goal(Facing.Rotation(), -Facing*(35.*RigScale.X), RigScale*.73);
	FTransform Target = Piece.GetRelativeTransform() * Goal;
	if (Index == Badge) { Target.SetScale3D(RigScale*1.2); }
	Dock.Add(Target);
}

void ARLTwinReactorCollapse::Tick(float Dt)
{
	Super::Tick(Dt);
	constexpr float BurstAt = .52f;
	constexpr float ScatterTime = .48f;
	if (Elapsed < BurstAt && Elapsed+Dt >= BurstAt && DebrisMesh && DebrisMaterial)
	{
		for (const FLinearColor Color : {FLinearColor(.04f,.85f,1), FLinearColor(1,.28f,.02f)})
		{
			auto* Effect = GetWorld()->SpawnActor<ARLExplosionVisual>(GetActorLocation(), FRotator::ZeroRotator);
			if (!Effect) { continue; }
			// Initialize's color is for its optional ground decal. The shards use the supplied material.
			auto* Shards = UMaterialInstanceDynamic::Create(DebrisMaterial, Effect);
			Shards->SetVectorParameterValue(TEXT("ProjectileColor"), Color);
			Shards->SetScalarParameterValue(TEXT("EmissiveIntensity"), 5.f);
			Effect->Initialize(DebrisMesh, Shards, FVector(.43,.11,.11), Color.R > .5f ? 305.f : 225.f, Color, false);
		}
	}
	Elapsed += Dt;
	if (Elapsed >= BurstAt+ScatterTime) { Destroy(); return; }
	const float T = FMath::SmoothStep(.01f,BurstAt-.07f,Elapsed);
	const float Fly = FMath::Max(0.f, (Elapsed-BurstAt)/ScatterTime);
	for (int32 I=0; I<Pieces.Num(); ++I)
	{
		FTransform Pose;
		Pose.Blend(Start[I],Dock[I],T);
		Pose.AddToTranslation(FVector(0,0,85.*T*(1.-T)*4.));
		if (Fly > 0.f)
		{
			const FVector Ray = FVector::ForwardVector.RotateAngleAxis(I*137.51, FVector::UpVector);
			Pose.AddToTranslation(Ray*(160.+(I%5)*24.)*Fly*(2.-Fly)+FVector(0,0,Fly*(280.-355.*Fly)));
			Pose.ConcatenateRotation(FQuat(Ray,6.*Fly));
			Pose.SetScale3D(Pose.GetScale3D()*FMath::Square(1.-Fly));
		}
		Pieces[I]->SetRelativeTransform(Pose);
	}
}
