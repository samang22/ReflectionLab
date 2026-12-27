#include "Player/Components/RLSubjectDisposalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/RLPlayerCharacter.h"
#include "Sound/SoundBase.h"

URLSubjectDisposalComponent::URLSubjectDisposalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Block(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Cube = Block.Object;
}

UTextRenderComponent* URLSubjectDisposalComponent::MakeText(const FVector& Location, const FString& Label, float Size)
{
	auto* Text = NewObject<UTextRenderComponent>(GetOwner());
	Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Text->SetCanEverAffectNavigation(false);
	Text->SetCastShadow(false);
	Text->SetHorizontalAlignment(EHorizTextAligment::EHTA_Center);
	Text->SetVerticalAlignment(EVerticalTextAligment::EVRTA_TextCenter);
	Text->SetText(FText::AsCultureInvariant(Label));
	Text->SetWorldSize(Size);
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	const float Yaw = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Yaw : 90.f;
	Text->SetWorldLocationAndRotation(Location, FRotator(90., Yaw + 180., 0.));
	Text->RegisterComponent();
	return Text;
}

void URLSubjectDisposalComponent::AddMark(int32 Number)
{
	auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (!Mode || Mode->GetCurrentWaveIndex() < 0) { return; }
	const int32 Round = Mode->GetCurrentRoundNumber(), Wave = Mode->GetCurrentWaveIndex();
	FHitResult Floor;
	const FVector Bottom = Origin - FVector(0,0,GetOwner()->GetSimpleCollisionHalfHeight());
	FVector Point = Bottom;
	if (GetWorld()->LineTraceSingleByChannel(Floor, Bottom + FVector(0,0,35), Bottom - FVector(0,0,240),
		ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(SubjectStamp), false, GetOwner())))
	{
		Point.Z = Floor.ImpactPoint.Z;
	}
	FloorZ = Point.Z;
	Point.Z += 2.;
	Marks.RemoveAll([&](const FMark& Mark)
	{
		if (!Mark.Text.IsValid()) { return true; }
		if (Mark.Round == Round && Mark.Wave == Wave && FVector::DistSquared2D(Point, Mark.Text->GetComponentLocation()) < 125.*125.)
		{
			Mark.Text->DestroyComponent();
			return true;
		}
		return false;
	});
	if (Marks.Num() >= 4)
	{
		Marks[0].Text->DestroyComponent();
		Marks.RemoveAt(0);
	}
	auto* Text = MakeText(Point, FString::Printf(TEXT("X %04d"), Number), 42.f);
	Marks.Add({Text, Round, Wave});
	for (int32 I = 0; I < Marks.Num(); ++I)
	{
		const float Fade = 1.f - .21f * (Marks.Num() - 1 - I);
		Marks[I].Text->SetTextRenderColor(FColor(190 * Fade, 99 * Fade, 76 * Fade));
	}
}

void URLSubjectDisposalComponent::ClearEncounter(int32 Round, int32 Wave)
{
	Marks.RemoveAll([=](const FMark& Mark)
	{
		if (Mark.Round != Round || Mark.Wave != Wave) { return false; }
		if (Mark.Text.IsValid()) { Mark.Text->DestroyComponent(); }
		return true;
	});
}

void URLSubjectDisposalComponent::SetStatus(int32 Number, bool bTerminated)
{
	if (Status.IsValid()) { Status->DestroyComponent(); }
	// Keep the ID clear of the centered game-over title and countdown.
	const auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	const float Yaw = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Yaw : 90.f;
	const FVector Side = FRotator(0., Yaw + 90., 0.).Vector();
	Status = MakeText(GetOwner()->GetActorLocation() + Side * 185. + FVector(0,0,95),
		FString::Printf(TEXT("%s  %04d"), bTerminated ? TEXT("X") : TEXT("+"), Number), 58.f);
	Status->SetTextRenderColor(bTerminated ? FColor(255,65,36) : FColor(43,233,255));
	StatusUntil = GetWorld()->GetTimeSeconds() + (bTerminated ? .48 : .65);
	SetComponentTickEnabled(true);
}

float URLSubjectDisposalComponent::GetLossAge() const
{
	if (!bLost) { return -1.f; }
	const float Age = GetWorld()->GetTimeSeconds() - Started;
	return Age < LossDuration ? Age : -1.f;
}

void URLSubjectDisposalComponent::BeginDisposal(int32 Number, UStaticMeshComponent* Bat, UMaterialInterface* Material, USoundBase* Sound)
{
	auto* Mesh = CastChecked<ARLPlayerCharacter>(GetOwner())->GetMesh();
	if (bLost || GetNetMode() == NM_DedicatedServer) { return; }
	bLost = true;
	LostNumber = Number;
	bScattered = false;
	Started = GetWorld()->GetTimeSeconds();
	Origin = GetOwner()->GetActorLocation();
	Weapon = Bat;
	bPausedBefore = Mesh->bPauseAnims;
	Mesh->bPauseAnims = true;
	if (Fragments) { Fragments->ClearInstances(); }
	Seeds.Reset();
	FloorZ = Origin.Z - GetOwner()->GetSimpleCollisionHalfHeight();
	AddMark(Number);
	SetStatus(Number, true);
	if (Sound) { UGameplayStatics::PlaySound2D(this, Sound); }
	if (Material)
	{
		Shell = UMaterialInstanceDynamic::Create(Material, this);
		Shell->SetVectorParameterValue(TEXT("Center"), FLinearColor(Origin.X,Origin.Y,Origin.Z));
		Shell->SetScalarParameterValue(TEXT("Phase"), -1.f);
	}
	Snapshot(Mesh, Bat);
}

void URLSubjectDisposalComponent::Snapshot(USkeletalMeshComponent* Mesh, UStaticMeshComponent* Bat)
{
	if (Impact.IsNearlyZero()) { Impact = -GetOwner()->GetActorForwardVector().GetSafeNormal2D(); }
	const auto Clip = [this](FVector Start, FVector Travel)
	{
		FHitResult Wall;
		if (GetWorld()->SweepSingleByChannel(Wall, Start, Start+Travel, FQuat::Identity, ECC_WorldStatic,
			FCollisionShape::MakeSphere(12.f), FCollisionQueryParams(SCENE_QUERY_STAT(SubjectRecoil), false, GetOwner())))
		{
			Travel *= Wall.Time;
		}
		return Travel;
	};
	Recoil = Clip(Origin, Impact*78.);
	Blackout = NewObject<UPostProcessComponent>(GetOwner());
	Blackout->bUnbound = true;
	Blackout->Priority = 100.f;
	Blackout->Settings.bOverride_ColorSaturation = true;
	Blackout->Settings.ColorSaturation = FVector4(.32,.32,.32,1.);
	Blackout->Settings.bOverride_SceneColorTint = true;
	Blackout->Settings.SceneColorTint = FLinearColor(.32f,.35f,.41f);
	Blackout->BlendWeight = 0.f;
	Blackout->RegisterComponent();

	auto InitCopy = [this](UMeshComponent* Copy, UMeshComponent* Source)
	{
		Copy->SetWorldTransform(Source->GetComponentTransform());
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetCanEverAffectNavigation(false);
		Copy->SetReceivesDecals(false);
		for (int32 I = 0; I < Source->GetNumMaterials(); ++I)
		{
			Copy->SetMaterial(I, Shell ? Shell.Get() : Source->GetMaterial(I));
		}
		Copy->RegisterComponent();
		Source->SetHiddenInGame(true);
	};
	if (Bat && Bat->GetStaticMesh())
	{
		BatStart = Bat->GetComponentTransform();
		LooseBat = NewObject<UStaticMeshComponent>(GetOwner());
		LooseBat->SetStaticMesh(Bat->GetStaticMesh());
		InitCopy(LooseBat, Bat);
		BatTravel = Clip(BatStart.GetLocation(), Impact*105. + FVector::CrossProduct(Impact,FVector::UpVector)*145.);
	}
	if (!Mesh->GetSkinnedAsset()) { return; }
	Body = NewObject<UPoseableMeshComponent>(GetOwner());
	Body->SetSkinnedAssetAndUpdate(Mesh->GetSkinnedAsset());
	Body->SetBoundsScale(5.f);
	InitCopy(Body, Mesh);
	Body->CopyPoseFromSkeletalComponent(Mesh);

	// Store world-space travel only at seams. Descendants inherit the previous piece's translation.
	static const TSet<FName> Seams = { TEXT("pelvis"), TEXT("spine_01"), TEXT("neck_01"),
		TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"),
		TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r") };
	FRandomStream Rand(421);
	TArray<FVector> Travel;
	Travel.SetNumZeroed(Mesh->GetNumBones());
	for (int32 I = 0; I < Travel.Num(); ++I)
	{
		const FName Name = Mesh->GetBoneName(I);
		const int32 Parent = Mesh->GetBoneIndex(Mesh->GetParentBone(Name));
		if (Parent == INDEX_NONE) { continue; }
		Travel[I] = Travel[Parent];
		if (!Seams.Contains(Name) || !Body->BoneSpaceTransforms.IsValidIndex(I)) { continue; }
		const FVector Start = Mesh->GetBoneTransform(I).GetLocation();
		const FVector Out = (Start-Origin + Rand.VRand()*45.).GetSafeNormal2D();
		Travel[I] = Clip(Start+Recoil, Out*Rand.FRandRange(48.f,135.f));
		Travel[I].Z = FloorZ + 18. - Start.Z;
		Joints.Add({I, Body->BoneSpaceTransforms[I], Mesh->GetBoneTransform(Parent), Travel[I], Travel[Parent]});
	}
}

void URLSubjectDisposalComponent::AnimateBreakup(float Age)
{
	const float Fade = FMath::SmoothStep(.72f,.91f,Age);
	const float Kick = FMath::SmoothStep(.08f,.32f,Age);
	if (Blackout) { Blackout->BlendWeight = FMath::SmoothStep(.04f,.22f,Age)*(1.f-Fade); }
	if (Shell) { Shell->SetScalarParameterValue(TEXT("Phase"), Age < .075f ? -1.f : Fade); }
	if (Body)
	{
		Body->SetWorldLocation(CastChecked<ARLPlayerCharacter>(GetOwner())->GetMesh()->GetComponentLocation()+Recoil*Kick);
		const float T = FMath::Clamp((Age-.48f)/.32f,0.f,1.f);
		for (const FJoint& Joint : Joints)
		{
			FVector Offset = Joint.Travel - Joint.ParentTravel;
			Offset *= T*(2.-T);
			Offset.Z = (Joint.Travel.Z-Joint.ParentTravel.Z)*T*T;
			if (Joint.ParentTravel.IsZero()) { Offset.Z += 140.*T*(1.-T); }
			Body->BoneSpaceTransforms[Joint.Index].SetLocation(Joint.Start.GetLocation()+Joint.Parent.InverseTransformVector(Offset));
		}
		Body->MarkRefreshTransformDirty();
	}
	if (LooseBat)
	{
		const float T = FMath::Clamp((Age-.28f)/.46f,0.f,1.f);
		FVector Location = BatStart.GetLocation()+BatTravel*T;
		Location.Z = FMath::Lerp(BatStart.GetLocation().Z,FloorZ+14.,double(T*T))+200.*T*(1.-T);
		const FQuat Spin(FVector::UpVector,T*7.4);
		LooseBat->SetWorldLocationAndRotation(Location, Spin*BatStart.GetRotation());
	}
}

void URLSubjectDisposalComponent::FinishBreakup()
{
	if (Body) { Body->DestroyComponent(); Body = nullptr; }
	if (LooseBat) { LooseBat->DestroyComponent(); LooseBat = nullptr; }
	if (Blackout) { Blackout->DestroyComponent(); Blackout = nullptr; }
	Joints.Reset();
	Shell = nullptr;
	Impact = FVector::ZeroVector;
}

void URLSubjectDisposalComponent::Scatter()
{
	bScattered = true;
	if (!Cube || !Shell) { return; }
	if (!Fragments)
	{
		Fragments = NewObject<UInstancedStaticMeshComponent>(GetOwner());
		Fragments->SetStaticMesh(Cube);
		Fragments->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Fragments->SetCanEverAffectNavigation(false);
		Fragments->SetCastShadow(false);
		Fragments->SetReceivesDecals(false);
		Fragments->RegisterComponent();
		auto* Glow = Fragments->CreateDynamicMaterialInstance(0, Shell->Parent);
		if (Glow) { Glow->SetScalarParameterValue(TEXT("Phase"), -1.f); }
	}
	const auto* Mesh = CastChecked<ARLPlayerCharacter>(GetOwner())->GetMesh();
	FRandomStream Rand(437);
	for (int32 I = 0; I < 36; ++I)
	{
		const FVector Base = I < 8 && Weapon.IsValid() ? Weapon->GetComponentLocation() :
			Mesh->GetNumBones() ? Mesh->GetBoneLocation(Mesh->GetBoneName(Rand.RandRange(0,Mesh->GetNumBones()-1))) : Origin;
		Seeds.Emplace(Rand.VRand().Rotation(), Base + Recoil + Rand.VRand()*10., FVector(Rand.FRandRange(.045f,.115f)));
	}
	Poses.SetNum(Seeds.Num());
	Fragments->AddInstances(Seeds, false, true, false);
}

void URLSubjectDisposalComponent::UpdateDebris(float Age)
{
	if (Seeds.IsEmpty()) { return; }
	if (Age >= .91f)
	{
		Fragments->ClearInstances();
		Seeds.Reset();
		return;
	}
	for (int32 I = 0; I < Seeds.Num(); ++I)
	{
		const float T = FMath::Clamp((Age - .48f - .008f*(I%9)) / .36f, 0.f, 1.f);
		const FTransform& Seed = Seeds[I];
		const FVector Travel = Seed.GetUnitAxis(EAxis::X)*138. + FVector(0,0,125.-180.*T);
		Poses[I] = FTransform(Seed.GetRotation(), Seed.GetLocation()+Travel*T,
			Seed.GetScale3D() * (FMath::SmoothStep(0.f,.1f,T)*(1.f-T*T)));
	}
	Fragments->BatchUpdateInstancesTransforms(0, Poses, true, true, true);
}

void URLSubjectDisposalComponent::Redeploy(int32 Number)
{
	if (!bLost) { return; }
	bLost = false;
	auto* Mesh = CastChecked<ARLPlayerCharacter>(GetOwner())->GetMesh();
	Mesh->bPauseAnims = bPausedBefore;
	FinishBreakup();
	if (Fragments) { Fragments->ClearInstances(); }
	Seeds.Reset();
	Mesh->SetHiddenInGame(false);
	if (Weapon.IsValid()) { Weapon->SetHiddenInGame(false); }
	SetStatus(Number, false);
}

void URLSubjectDisposalComponent::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Dt, Type, Fn);
	const double Now = GetWorld()->GetTimeSeconds();
	const float Age = Now - Started;
	if (Status.IsValid() && Now >= StatusUntil) { Status->DestroyComponent(); Status.Reset(); }
	if (bLost)
	{
		if (Weapon.IsValid()) { Weapon->SetHiddenInGame(true); }
		if (!bScattered && Age >= .48f) { Scatter(); }
		if (Age < .91f) { AnimateBreakup(Age); }
		else { FinishBreakup(); }
		UpdateDebris(Age);
	}
	if (!Status.IsValid() && (!bLost || Age >= .91f)) { SetComponentTickEnabled(false); }
}
