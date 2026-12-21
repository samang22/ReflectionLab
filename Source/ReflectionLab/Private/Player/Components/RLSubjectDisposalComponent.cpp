#include "Player/Components/RLSubjectDisposalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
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

void URLSubjectDisposalComponent::BeginDisposal(int32 Number, UStaticMeshComponent* Bat, UMaterialInterface* Material, USoundBase* Sound)
{
	auto* Mesh = CastChecked<ARLPlayerCharacter>(GetOwner())->GetMesh();
	if (bLost || GetNetMode() == NM_DedicatedServer) { return; }
	bLost = true;
	bScattered = false;
	Started = GetWorld()->GetTimeSeconds();
	Origin = GetOwner()->GetActorLocation();
	Weapon = Bat;
	bPausedBefore = Mesh->bPauseAnims;
	Mesh->bPauseAnims = true;
	if (Fragments) { Fragments->ClearInstances(); }
	Seeds.Reset();
	AddMark(Number);
	SetStatus(Number, true);
	if (Sound) { UGameplayStatics::PlaySound2D(this, Sound); }
	if (!Material) { return; }
	Shell = UMaterialInstanceDynamic::Create(Material, this);
	Shell->SetVectorParameterValue(TEXT("Center"), FLinearColor(Origin.X,Origin.Y,Origin.Z));
	Shell->SetScalarParameterValue(TEXT("Phase"), 0.f);
	auto Override = [this](UMeshComponent* Part, auto& Saved)
	{
		for (int32 I = 0; I < Part->GetNumMaterials(); ++I)
		{
			Saved.Add(Part->GetMaterial(I));
			Part->SetMaterial(I, Shell);
		}
	};
	Override(Mesh, BodyMaterials);
	if (Bat) { Override(Bat, BatMaterials); }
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
	for (int32 I = 0; I < 80; ++I)
	{
		const FVector Base = I < 8 && Weapon.IsValid() ? Weapon->GetComponentLocation() :
			Mesh->GetNumBones() ? Mesh->GetBoneLocation(Mesh->GetBoneName(Rand.RandRange(0,Mesh->GetNumBones()-1))) : Origin;
		Seeds.Emplace(Rand.VRand().Rotation(), Base + Rand.VRand()*10., FVector(Rand.FRandRange(.045f,.115f)));
	}
	Poses.SetNum(Seeds.Num());
	Fragments->AddInstances(Seeds, false, true, false);
}

void URLSubjectDisposalComponent::UpdateDebris(float Age)
{
	if (Seeds.IsEmpty()) { return; }
	if (Age >= .85f)
	{
		Fragments->ClearInstances();
		Seeds.Reset();
		return;
	}
	for (int32 I = 0; I < Seeds.Num(); ++I)
	{
		const float T = FMath::Clamp((Age - .15f - .016f*(I%9)) / .57f, 0.f, 1.f);
		const FTransform& Seed = Seeds[I];
		const FVector Travel = Seed.GetUnitAxis(EAxis::X)*97. + FVector(0,0,180.);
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
	auto Restore = [](UMeshComponent* Part, auto& Saved)
	{
		for (int32 I = 0; I < Saved.Num(); ++I) { Part->SetMaterial(I, Saved[I]); }
		Saved.Reset();
		Part->SetHiddenInGame(false);
	};
	Restore(Mesh, BodyMaterials);
	if (Weapon.IsValid()) { Restore(Weapon.Get(), BatMaterials); }
	Shell = nullptr;
	SetStatus(Number, false);
}

void URLSubjectDisposalComponent::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Dt, Type, Fn);
	const double Now = GetWorld()->GetTimeSeconds();
	const float Age = Now - Started;
	if (Status.IsValid() && Now >= StatusUntil) { Status->DestroyComponent(); Status.Reset(); }
	if (bLost && !bScattered && Age >= .15f) { Scatter(); }
	if (bLost && Shell) { Shell->SetScalarParameterValue(TEXT("Phase"), FMath::SmoothStep(.14f,.43f,Age)); }
	if (bLost && Age >= .43f)
	{
		CastChecked<ARLPlayerCharacter>(GetOwner())->GetMesh()->SetHiddenInGame(true);
		if (Weapon.IsValid()) { Weapon->SetHiddenInGame(true); }
		Shell = nullptr;
	}
	UpdateDebris(Age);
	if (!Status.IsValid() && Seeds.IsEmpty() && (!bLost || Age >= .43f)) { SetComponentTickEnabled(false); }
}
