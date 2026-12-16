#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"

#include "Combat/RLExplosiveBossStaggerVisual.h"
#include "CascadeFunctionLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Particles/ParticleSystemComponent.h"
#include "Player/Components/RLHealthComponent.h"

UStaticMeshComponent* URLExplosiveBossPresentationComponent::AddVisual(UStaticMesh* Mesh, USceneComponent* Parent)
{
	auto* Visual = NewObject<UStaticMeshComponent>(GetOwner());
	Visual->SetupAttachment(Parent);
	Visual->SetStaticMesh(Mesh);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetGenerateOverlapEvents(false);
	Visual->SetCanEverAffectNavigation(false);
	Visual->SetCastShadow(false);
	Visual->SetReceivesDecals(false);
	Visual->RegisterComponent();
	Visuals.Add(Visual);
	return Visual;
}

void URLExplosiveBossPresentationComponent::BeginMachinery(const TArray<TObjectPtr<ARLExplosiveBossPart>>& Parts)
{
	EndMachinery();
	if (!RotorMesh || !IrisMesh || !PupilMesh || !JawMesh || !ArcMesh) { return; }
	TInlineComponentArray<UStaticMeshComponent*> Components(GetOwner());
	for (auto* Mesh : Components)
	{
		if (Mesh->ComponentHasTag(TEXT("ReactorOptic"))) { Housing = Mesh; break; }
	}
	if (!Housing.IsValid()) { return; }
	RestPose = Housing->GetRelativeTransform();
	Rotor = AddVisual(RotorMesh, Housing.Get());
	Iris = AddVisual(IrisMesh, Housing.Get());
	Pupil = AddVisual(PupilMesh, Housing.Get());
	auto* Root = GetOwner()->GetRootComponent();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Dock(-144, Side ? 815 : -815, 113);
		Lamps[Side] = AddVisual(JawMesh, Root);
		Lamps[Side]->ComponentTags.Add(TEXT("ReactorAlarm"));
		if (StaggerEffectMaterial)
		{
			if (auto* Glow = Lamps[Side]->CreateDynamicMaterialInstance(0, StaggerEffectMaterial))
			{
				Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(1,0.08f,0.005f));
				Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 3.f);
				Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 1.f);
			}
		}
		Lamps[Side]->SetRelativeLocation(Dock);
		Lamps[Side]->SetRelativeScale3D(FVector(0.84, 1.6, 0.45));
		Lamps[Side]->SetVisibility(false);
		if (CoolingSteam)
		{
			Vents[Side] = UCascadeFunctionLibrary::SpawnEmitterAttached(CoolingSteam, Root, NAME_None,
				Dock + FVector(35, 0, 0), FRotator::ZeroRotator, FVector(0.65),
				EAttachLocation::KeepRelativeOffset, false, EPSCPoolMethod::None, false);
		}
	}
	for (ARLExplosiveBossPart* Part : Parts)
	{
		FMount& M = Mounts.AddDefaulted_GetRef();
		M.Part = Part;
		M.Rest = Part->GetWallMesh()->GetRelativeLocation();
		M.Health = Part->GetRemainingHealth();
		for (auto& Jaw : M.Jaws) { Jaw = AddVisual(JawMesh, Root); }
		M.Sparks = AddVisual(ArcMesh, Root);
		M.Sparks->SetVisibility(false);
	}
	for (auto& Visual : Visuals) { Visual->SetVisibility(false); }
}

void URLExplosiveBossPresentationComponent::EndMachinery()
{
	if (Housing.IsValid()) { Housing->SetRelativeTransform(RestPose); }
	Housing.Reset();
	for (auto& M : Mounts)
	{
		if (M.Part.IsValid()) { M.Part->GetWallMesh()->SetRelativeLocation(M.Rest); }
	}
	Mounts.Reset();
	for (auto& Vent : Vents)
	{
		if (Vent.IsValid()) { Vent->DestroyComponent(); }
		Vent.Reset();
	}
	for (auto& Visual : Visuals) { if (IsValid(Visual)) { Visual->DestroyComponent(); } }
	Visuals.Reset();
	CoreKick = Droop = Spin = LastTime = 0;
	Gaze = FVector::ZeroVector;
}

void URLExplosiveBossPresentationComponent::KickMount(const ARLExplosiveBossPart* Part)
{
	for (auto& M : Mounts) { if (M.Part.Get() == Part) { M.Kick = 1; } }
}

void URLExplosiveBossPresentationComponent::UpdateMachinery(float Time, const APawn& Player,
	const ARLExplosiveBossPart* Warning, float RingCharge)
{
	if (!Housing.IsValid()) { return; }
	const float Dt = FMath::Clamp(Time - LastTime, 0.f, 0.1f);
	LastTime = Time;
	const auto* Health = GetOwner()->FindComponentByClass<URLHealthComponent>();
	const float HP = Health ? Health->GetCurrentHealth() / FMath::Max(1.f, Health->GetMaxHealth()) : 1.f;
	const bool bCritical = HP <= 0.25f;
	const bool bDown = IsValid(StaggerVisual);
	const float Shake = bCritical ? 4.f * FMath::Sin(Time * 43) : 0.f;
	Droop = FMath::FInterpTo(Droop, bDown ? 1.f : 0.f, Dt, 8.f);
	const FVector Aim = GetOwner()->GetActorTransform().InverseTransformPosition(Player.GetActorLocation()).GetSafeNormal2D();
	Gaze = FMath::VInterpTo(Gaze, bDown ? FVector(0,-21,0) : FVector(Aim.Y*23,-Aim.X*19,0), Dt, 9);
	Housing->SetRelativeLocation(RestPose.GetLocation() + FVector(30*Droop - 38*CoreKick, Shake, -40*Droop + 5*FMath::Sin(Time*3)));
	CoreKick = FMath::Max(0.f, CoreKick - Dt*4);
	Spin = FMath::Fmod(Spin + Dt*(1-Droop)*(1.4f + 5*RingCharge), 4.f*PI);
	// Match the baked 0.31 rad inclination of the housing face.
	const FQuat Face(FVector::ForwardVector, 0.31 + 0.19*Droop);
	const FVector Pivot = Face.RotateVector(FVector(0,0,150));
	Rotor->SetVisibility(true);
	Iris->SetVisibility(true);
	Rotor->SetRelativeLocationAndRotation(Pivot, Face * FQuat(FVector::UpVector, Spin));
	Iris->SetRelativeLocationAndRotation(Pivot + Face.RotateVector(FVector(0,0,3)), Face * FQuat(FVector::UpVector, -1.5*Spin));
	Pupil->SetRelativeLocationAndRotation(Pivot + Face.RotateVector(Gaze + FVector(0,0,19)), Face);
	Pupil->SetRelativeScale3D(FVector(1.1 - 0.52*RingCharge - 0.28*Droop));
	Pupil->SetVisibility(!bDown || FMath::Sin(Time*17) + FMath::Sin(Time*31) > -0.8f);

	for (int32 Side = 0; Side < 2; ++Side)
	{
		Lamps[Side]->SetVisibility(HP <= 0.5f && FMath::Sin(Time*(bCritical ? 11 : 5) + Side*PI) > -0.25);
		if (auto* Vent = Vents[Side].Get())
		{
			const bool bVent = HP <= 0.5f && FMath::Fmod(Time + Side*1.7f, 3.4f) < 0.65f;
			if (bVent && !Vent->IsActive()) { Vent->ActivateSystem(true); }
			else if (!bVent && Vent->IsActive()) { Vent->DeactivateSystem(); }
		}
	}
	for (int32 I = 0; I < Mounts.Num(); ++I)
	{
		auto& M = Mounts[I];
		auto* Part = M.Part.Get();
		if (!Part) { continue; }
		const int32 Remaining = Part->GetRemainingHealth();
		if (Remaining < M.Health) { M.Kick = 1; }
		M.Health = Remaining;
		if (Remaining) { M.BrokenAt = -1.f; }
		else if (M.BrokenAt < 0) { M.BrokenAt = Time; }
		const float Age = Remaining ? 0.f : Time - M.BrokenAt;
		M.Open = FMath::FInterpConstantTo(M.Open, Part == Warning && !bDown ? 1.f : 0.f, Dt, 8.f);
		const float Open = M.Open;
		const float Slide = Remaining ? 7*FMath::Sin(Time*3 + I) + 20*Open - 30*M.Kick : 0.f;
		const FVector Offset = GetOwner()->GetActorForwardVector()*Slide + GetOwner()->GetActorRightVector()*(M.Kick*9*FMath::Sin(Time*60));
		Part->GetWallMesh()->SetRelativeLocation(M.Rest + Part->GetActorQuat().UnrotateVector(Offset));
		M.Kick = FMath::Max(0.f, M.Kick - Dt*4);
		const FVector Center = Part->GetWallMesh()->Bounds.Origin;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			auto* Jaw = M.Jaws[Side];
			Jaw->SetVisibility(Age < 0.52f);
			if (Age >= 0.52f) { continue; }
			const float Spread = 61 + 26*Open + 58*FMath::SmoothStep(0.f,0.22f,Age);
			const float Retract = FMath::SmoothStep(0.18f,0.52f,Age);
			Jaw->SetWorldLocation(Center + GetOwner()->GetActorRightVector()*((Side ? 1 : -1)*Spread)
				- GetOwner()->GetActorForwardVector()*(135*Retract));
			Jaw->SetRelativeRotation(FRotator(0,90,0));
			Jaw->SetRelativeScale3D(FVector(0.83*(1-Retract)));
		}
		const float Pulse = FMath::Fmod(Age + I*0.4f, 1.85f);
		const bool bArc = !Remaining && HP <= 0.75f && Pulse < 0.32f;
		M.Sparks->SetVisibility(bArc);
		if (bArc)
		{
			M.Sparks->SetWorldLocation(Center + FVector(0,0,55 + Pulse*180));
			M.Sparks->SetRelativeScale3D(FVector(0.45 + Pulse*3));
			M.Sparks->SetRelativeRotation(FRotator(0,Time*120,0));
		}
	}
}

void URLExplosiveBossPresentationComponent::StartStagger(USceneComponent* HoverAnchor)
{
	auto* Boss = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Boss || !GetWorld() || IsValid(StaggerVisual)) { return; }

	if (ShieldRuptureSound && ShieldRuptureVolume > 0.0f)
	{
		UGameplayStatics::PlaySound2D(this, ShieldRuptureSound, ShieldRuptureVolume, 1.0f, 0.0f, nullptr, nullptr, false);
	}

	const FVector Center = Boss->GetActorLocation();
	FVector OrbitCenter = Center;
	FRotator OrbitRotation = FRotator::ZeroRotator;
	if (HoverAnchor)
	{
		// The hover chassis descends independently of the hidden character mesh.
		const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		if (Camera) { OrbitRotation.Yaw = Camera->GetCameraRotation().Yaw - 90.f; }
		OrbitCenter = HoverAnchor->GetComponentLocation() + OrbitRotation.RotateVector(FVector(0, 62, 150));
	}
	else
	{
		OrbitCenter.Z = FMath::Max(Boss->GetMesh()->Bounds.GetBox().Max.Z, Center.Z + 65.0) + 32.0;
	}
	FActorSpawnParameters Spawn;
	Spawn.Owner = Boss;
	StaggerVisual = GetWorld()->SpawnActor<ARLExplosiveBossStaggerVisual>(OrbitCenter, OrbitRotation, Spawn);
	if (StaggerVisual)
	{
		if (HoverAnchor)
		{
			StaggerVisual->AttachToComponent(HoverAnchor, FAttachmentTransformRules::KeepWorldTransform);
			StaggerVisual->GetRootComponent()->SetAbsolute(false, true, true);
			StaggerVisual->SetActorRotation(OrbitRotation);
			StaggerVisual->SetActorScale3D(FVector::OneVector);
		}
		else { StaggerVisual->AttachToActor(Boss, FAttachmentTransformRules::KeepWorldTransform); }
		StaggerVisual->Initialize(StaggerStarMesh, StaggerEffectMaterial, HoverAnchor ? FVector2D(54, 26) : FVector2D(68, 88));
		StaggerVisual->PlayShieldShatter(Center, FMath::Max(95.0f, Boss->GetSimpleCollisionRadius() * 1.4f),
			ShieldShardMesh, StaggerEffectMaterial);
	}
}

void URLExplosiveBossPresentationComponent::StopStagger()
{
	if (IsValid(StaggerVisual)) { StaggerVisual->Destroy(); }
	StaggerVisual = nullptr;
}

void URLExplosiveBossPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	EndMachinery();
	StopStagger();
	Super::EndPlay(Reason);
}
