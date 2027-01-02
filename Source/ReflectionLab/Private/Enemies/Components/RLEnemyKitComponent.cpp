#include "Enemies/Components/RLEnemyKitComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	using EKit = ERLEnemyKit;

	// Order is shared by the pose and the detachable part transforms.
	TArray<FName> Equipment(EKit Role)
	{
		switch (Role)
		{
		case EKit::Bomber: return {"Helmet", "Pressure", "Nozzle"};
		case EKit::Ram: return {"Nose", "Spring", "Spring"};
		case EKit::Guard: return {"Helmet", "Frame", "Pane", "Frame", "Pane", "Frame", "Pane", "Mantle"};
		case EKit::Sniper: return {"Helmet", "Scope"};
		case EKit::Link: return {"Helmet", "Dish", "Spring"};
		case EKit::Rebound: return {"Helmet", "Wheel", "Wheel", "Mantle"};
		case EKit::Duelist: return {"Helmet", "Fist", "Fist", "Mantle"};
		case EKit::Battery: return {"Helmet", "Cell", "Cell", "Cell"};
		case EKit::Gunner: return {"Helmet", "Plus", "Triple", "Mantle"};
		case EKit::Runner: return {"Helmet", "Cross", "Piston", "Piston"};
		case EKit::Escort: return {"Helmet", "Guide", "Guide"};
		case EKit::Laser: return {"Chassis", "Optic", "Tripod", "Strut", "Shoe", "Tripod", "Strut", "Shoe", "Tripod", "Strut", "Shoe", "Yoke"};
		default: return {};
		}
	}
}

URLEnemyKitComponent::URLEnemyKitComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void URLEnemyKitComponent::SetCharge(URLBossChargeComponent* Motor)
{
	Charge = Motor;
}

void URLEnemyKitComponent::ResetKit()
{
	if (Role == EKit::None) { return; }
	auto* Body = CastChecked<ARLEnemyCharacter>(GetOwner())->GetMesh();
	if (Role == EKit::Laser)
	{
		auto* Unit = CastChecked<ARLEnemyCharacter>(GetOwner());
		Unit->ShieldVisual->SetRelativeLocation(OldBarrier);
		Unit->ShieldCollision->SetRelativeLocation(OldCollider);
		Body->SetHiddenInGame(bWasHidden);
		Body->VisibilityBasedAnimTickOption = OldTickPolicy;
	}
	for (auto& Part : ActiveParts())
	{
		Part->SetVisibility(false);
		Part->SetOverlayMaterial(nullptr);
		Part->SetMaterial(0, nullptr);
	}
	Role = EKit::None;
	Count = 0;
	Time = Load = Kick = Stride = 0.f;
	bSpawnSkin = false;
	Charge.Reset();
	Laser.Reset();
	LinkedWall.Reset();
	SetComponentTickEnabled(false);
}

bool URLEnemyKitComponent::Equip(EKit NewRole)
{
	if (NewRole == Role) { return Role != EKit::None; }
	ResetKit();
	if (NewRole == EKit::None || Meshes.IsEmpty() || GetNetMode() == NM_DedicatedServer) { return false; }
	auto* Unit = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Body = Unit->GetMesh();
	const auto Keys = Equipment(NewRole);
	for (FName Key : Keys)
	{
		if (!Meshes.FindRef(Key)) { return false; }
	}
	if (Keys.IsEmpty()) { return false; }
	Role = NewRole;
	AddTickPrerequisiteComponent(Body);
	Charge = Unit->FindComponentByClass<URLBossChargeComponent>();
	Laser = Unit->FindComponentByClass<URLBossLaserComponent>();
	if (Role == EKit::Laser)
	{
		// Keep the authored aim sockets alive even though only the tripod is rendered.
		bWasHidden = Body->bHiddenInGame;
		OldTickPolicy = Body->VisibilityBasedAnimTickOption;
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->SetHiddenInGame(true);
		OldBarrier = Unit->ShieldVisual->GetRelativeLocation();
		OldCollider = Unit->ShieldCollision->GetRelativeLocation();
		const float Height = Unit->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		Unit->ShieldVisual->SetRelativeLocation(FVector(0,0,122-Height));
	}
	for (FName Key : Keys)
	{
		if (Count == Parts.Num())
		{
			auto* NewPart = NewObject<UStaticMeshComponent>(Unit, NAME_None, RF_Transient);
			NewPart->SetupAttachment(Unit->GetRootComponent());
			NewPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			NewPart->SetGenerateOverlapEvents(false);
			NewPart->SetCanEverAffectNavigation(false);
			NewPart->SetReceivesDecals(false);
			NewPart->SetVisibility(false);
			NewPart->RegisterComponent();
			Parts.Add(NewPart);
		}
		auto* Part = Parts[Count++].Get();
		Part->SetStaticMesh(Meshes.FindChecked(Key));
		auto& Surface = Key == TEXT("Pane") ? Glass : Paint;
		if (!Surface) { Surface = UMaterialInstanceDynamic::Create(Part->GetStaticMesh()->GetMaterial(0), this); }
		Part->SetMaterial(0, Surface);
		Part->SetVisibility(true);
	}
	Animate(0.f);
	SetComponentTickEnabled(true);
	return true;
}

void URLEnemyKitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Role != EKit::None) { Animate(DeltaTime); }
}

void URLEnemyKitComponent::Pose(int32 Index, const FVector& Point, const FRotator& Angle, FVector Size)
{
	Parts[Index]->SetRelativeTransform(FTransform(Angle, Point, Size));
}

void URLEnemyKitComponent::Animate(float Dt)
{
	const auto* Unit = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Body = Unit->GetMesh();
	if (bSpawnSkin != Unit->IsSpawning())
	{
		bSpawnSkin = Unit->IsSpawning();
		for (int32 I = 0; I < Count; ++I)
		{
			const bool bPane = Role == EKit::Guard && I > 0 && I % 2 == 0;
			Parts[I]->SetMaterial(0, bSpawnSkin ? Body->GetMaterial(0) : (bPane ? Glass.Get() : Paint.Get()));
		}
	}
	Time += Dt;
	Kick = FMath::Max(0.f, Kick - Dt * 6.f);
	const auto* Motor = Charge.Get();
	const bool bRush = Motor && Motor->IsCharging();
	const bool bReady = Motor && Motor->IsPreparingCharge();
	const bool bBeam = Laser.IsValid() && (Laser->IsPreparing() || Laser->IsFiring());
	Load = FMath::FInterpConstantTo(Load, (Unit->IsPreparingShot() || bReady || bBeam) ? 1.f : 0.f, Dt, 5.f);
	const float Pulse = .5f + .5f * FMath::Sin(Time * 6.f);
	Paint->SetScalarParameterValue(TEXT("Glow"), 1.25f + Pulse * .45f + Load * 2.4f + Kick * 3.f);
	if (Role == EKit::Laser) { AnimateTripod(Dt, *Unit); return; }

	const auto Joint = [Body](FName Bone) { return Body->GetSocketTransform(Bone, RTS_Actor).GetLocation(); };
	const FVector Neck = Joint(TEXT("head"));
	const FVector Torso = Joint(TEXT("spine_05"));
	// Rally promotion scales the skeletal mesh independently of the capsule.
	const double BodyScale = Body->GetRelativeScale3D().Z;
	const FVector Helmet = Neck + FVector(0,0,11*BodyScale);
	if (Role != EKit::Ram) { Pose(0, Helmet, FRotator(-8 - Load * 9, 0, 0), FVector(1.16*BodyScale)); }
	if (Role == EKit::Duelist || Role == EKit::Guard || Role == EKit::Rebound || Role == EKit::Gunner)
	{
		Pose(Count-1, Torso+FVector(0,0,-5*BodyScale), FRotator(-Load*9 + Kick*6,0,0), FVector(BodyScale));
	}
	auto Limb = [&](int32 I, FName From, FName To, float Length)
	{
		const FVector A = Joint(From), B = Joint(To);
		Pose(I, (A+B)*.5, (B-A).Rotation(), FVector(FMath::Clamp((B-A).Size()/Length,.7,1.25),1,1));
	};
	switch (Role)
	{
	case EKit::Bomber:
		Pose(1, Torso + FVector(-36,0,22+3*Load), FRotator(0,Time*22+Kick*25,0));
		Pose(2, Joint(TEXT("hand_r")) + FVector(10-9*Kick,0,0), FRotator(-12+12*Load+14*Kick,0,0));
		break;
	case EKit::Ram:
		Pose(0, Helmet + FVector(-2+6*Load,0,3), FRotator(bRush ? 10 : -5-Load*9,0,0));
		Limb(1,"calf_l","foot_l",41);
		Limb(2,"calf_r","foot_r",41);
		break;
	case EKit::Guard:
	{
		// Recess the ends just inside the original flat 280 cm wide blocker.
		const float Bend = FMath::DegreesToRadians(10.f);
		for (int32 I = 0; I < 3; ++I)
		{
			const float A = (I-1)*Bend;
			const FVector Point(Unit->ShieldVisualRadius+32 + 540*(FMath::Cos(A)-1),540*FMath::Sin(A), 3-Load*5);
			const FRotator Rot(0, (I-1)*10, 0);
			Pose(1+2*I, Point, Rot);
			Pose(2+2*I, Point, Rot);
		}
		Glass->SetVectorParameterValue(TEXT("Tint"), bReady ? FLinearColor(1,.02f,.01f) : FLinearColor(1,.32f,.01f));
		Glass->SetScalarParameterValue(TEXT("Glow"), bReady ? 1.8f+Pulse : .32f);
		break;
	}
	case EKit::Sniper:
		Pose(1,Torso+FVector(15-16*Kick,30,15+Load*4),FRotator(-10+10*Load+5*Kick,0,0));
		break;
	case EKit::Link:
	{
		const auto* Wall = LinkedWall.Get();
		const float Bearing = Wall ? Unit->GetActorTransform().InverseTransformPosition(Wall->GetActorLocation()).Rotation().Yaw : Time*48;
		const FVector Mount = Torso + FVector(-8,0,-4);
		const FVector Dish = Torso + FVector(-30,0,46);
		const FRotator Look(-24-Pulse*6,Bearing,0);
		const FVector Hinge = Dish - Look.RotateVector(FVector(0,0,17));
		Pose(1,Dish,Look);
		Pose(2,(Mount+Hinge)*.5,(Hinge-Mount).Rotation(),FVector((Hinge-Mount).Size()/40,1,1));
		break;
	}
	case EKit::Rebound:
		Stride += Dt * (bRush ? 1100.f : 120.f + Load*420.f);
		for (int32 I = 0; I < 2; ++I)
		{
			const int32 Side = I ? 1 : -1;
			const FVector Arm = Joint(I ? "lowerarm_r" : "lowerarm_l");
			Pose(1+I,Arm+FVector(11+Load*10,Side*14,0),FRotator(-Stride,0,0));
		}
		break;
	case EKit::Duelist:
		for (int32 I = 0; I < 2; ++I)
		{
			const float S = I ? 1.f : -1.f;
			const FVector Rest = Joint(I ? "hand_r" : "hand_l")+FVector(12,14*S,8)*BodyScale;
			const FVector Brace = Torso+FVector(42+Kick*22,(32+9*Load)*S,2+Pulse*5)*BodyScale;
			Pose(1+I,FMath::Lerp(Rest,Brace,.54f+.46f*FMath::Max(Load,Kick)),FRotator(0,-S*Load*10,0),FVector(BodyScale));
		}
		break;
	case EKit::Battery:
		for (int32 I = 0; I < 3; ++I)
		{
			const float Lift = FMath::Clamp((Time-.07f*I)*6,0.f,1.f);
			Pose(I+1,Torso+FVector(-19,12*(I-1),12+Lift*12+Load*6),FRotator(-15,0,0),FVector(1,1,Lift+.05f));
		}
		break;
	case EKit::Gunner:
		Pose(1,Torso+FVector(-24,0,19),FRotator(-22+Kick*7,0,0));
		Pose(2,Torso+FVector(12-Kick*12,39,25+Load*6),FRotator(-10+Load*10+Kick*4,0,0));
		break;
	case EKit::Runner:
		Pose(1,Torso+FVector(-21,0,22-Load*7),FRotator(-18-Load*14,0,0));
		Limb(2,"calf_l","foot_l",41);
		Limb(3,"calf_r","foot_r",41);
		break;
	case EKit::Escort:
		Limb(1,"lowerarm_l","hand_l",27);
		Limb(2,"lowerarm_r","hand_r",27);
		break;
	default: break;
	}
}

void URLEnemyKitComponent::AnimateTripod(float Dt, const ARLEnemyCharacter& Unit)
{
	auto* Body = Unit.GetMesh();
	const bool bLaser = Laser.IsValid() && (Laser->IsPreparing() || Laser->IsFiring() || Laser->IsFading());
	const auto Socket = Body->GetSocketTransform(bLaser ? TEXT("laser") : TEXT("muzzle"),RTS_Actor);
	const FRotator Aim(0,Socket.GetRotation().Rotator().Yaw,0);
	const FVector Tip = Socket.GetLocation();
	const float Floor = -Unit.GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const FVector Center(0,0,Floor+122-Load*5);
	// Practice armor follows the tripod shell. Preserve the summon hit test.
	const auto* Shell = Unit.ShieldVisual.Get();
	const FVector Collider = Laser.IsValid() && Laser->IsPractice() ? FVector::ZeroVector
		: OldCollider + (OldBarrier-Shell->GetRelativeLocation())/Shell->GetRelativeScale3D();
	if (!Unit.ShieldCollision->GetRelativeLocation().Equals(Collider))
	{
		Unit.ShieldCollision->SetRelativeLocation(Collider);
	}
	const FVector Tube = Tip - Aim.Vector()*(49+Kick*9);
	const FVector Pivot = Tube - Aim.Vector()*28;
	const FVector AxisToPivot = Pivot-Center;
	Pose(0,Center,AxisToPivot.Rotation());
	Pose(1,Tube,Aim);
	Pose(11,(Center+Pivot)*.5,AxisToPivot.Rotation(),FVector(AxisToPivot.Size()/100,1,1));
	const float Speed = FMath::Clamp(Unit.GetVelocity().Size2D()/250.f,0.f,1.f);
	Stride += Dt*Speed*8.f;
	for (int32 I = 0; I < 3; ++I)
	{
		const float A = 120.f*I+60.f;
		const FVector Axis = FRotator(0,A,0).Vector();
		const FVector Hip = Center + Axis*27 - FVector(0,0,19);
		const float Step = Stride+I*2*PI/3;
		const FVector Foot = Axis*(103+Load*11)+FVector(13*Speed*FMath::Sin(Step),0,Floor+9+Speed*16*FMath::Max(0.f,FMath::Cos(Step)));
		const FVector Knee = Hip + Axis*54 + FVector(0,0,-40+5*FMath::Sin(Step)*Speed);
		const int32 K = 2+I*3;
		Pose(K,Hip,(Knee-Hip).Rotation(),FVector((Knee-Hip).Size()/71,1,1));
		Pose(K+1,Knee,(Foot-Knee).Rotation(),FVector((Foot-Knee).Size()/77,1,1));
		Pose(K+2,Foot,FRotator(0,A,0));
	}
}
