#include "Enemies/RLReactorBreakup.h"

#include "Combat/RLExplosionAudio.h"
#include "Combat/RLExplosionVisual.h"
#include "Components/StaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Engine/World.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

namespace
{
	constexpr float CoreBurstAt = .34f;
	constexpr float EndAt = .94f;
}

AActor* URLExplosiveBossPresentationComponent::BreakReactor(URLProjectileDefinitionDataAsset* Blast)
{
	if (!Housing.IsValid() || !Blast || GetNetMode() == NM_DedicatedServer) { return nullptr; }
	StopStagger();
	auto* Effect = GetWorld()->SpawnActor<ARLReactorBreakup>(Housing->Bounds.Origin, GetOwner()->GetActorRotation());
	if (!Effect) { return nullptr; }
	Effect->Blast = Blast;
	Effect->CopyPart(Housing.Get(), CoreBurstAt, 0.f);
	Effect->CopyPart(Rotor, CoreBurstAt, -55.f);
	Effect->CopyPart(Iris, CoreBurstAt, 49.f);
	Effect->CopyPart(Pupil, CoreBurstAt, -16.f);
	// Mounts are sorted across the wall. Empty sockets still vent when the power bus fails.
	for (int32 I = 0; I < Mounts.Num(); ++I)
	{
		auto* Part = Mounts[I].Part.Get();
		if (!Part) { continue; }
		const int32 Pair = FMath::Min(I, Mounts.Num()-1-I);
		const float Side = I < Mounts.Num()/2 ? -1.f : 1.f;
		Effect->CopyPart(Part->GetWallMesh(), Pair == 0 ? .055f : .18f, Side * (Pair == 0 ? 28.f : 68.f));
	}
	Effect->SetLifeSpan(EndAt);
	return Effect;
}

ARLReactorBreakup::ARLReactorBreakup()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ReactorOrigin")));
}

void ARLReactorBreakup::CopyPart(UStaticMeshComponent* Source, float ReleaseAt, float Angle)
{
	if (!IsValid(Source) || !Source->GetStaticMesh()) { return; }
	auto* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(GetRootComponent());
	Part->SetStaticMesh(Source->GetStaticMesh());
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCastShadow(false);
	Part->RegisterComponent();
	Part->SetWorldTransform(Source->GetComponentTransform());
	Part->SetVisibility(Source->IsVisible());
	Parts.Add(Part);
	Motion.Add({Part->GetRelativeTransform(), ReleaseAt, Angle});
}

void ARLReactorBreakup::Burst(const FVector& Center, float Radius, float Gain)
{
	ARLExplosionVisual::PlayBurst(GetWorld(), Blast->ExplosionVFX, Center, Radius, 1.f, false);
	if (Gain > 0.f) { FRLExplosionAudio::Play(GetWorld(), Blast->ExplosionSound, Center, Gain); }
}

void ARLReactorBreakup::Tick(float Dt)
{
	Super::Tick(Dt);
	const float Previous = Age;
	Age += Dt;
	if (Previous < CoreBurstAt && Age >= CoreBurstAt) { Burst(GetActorLocation(), 325.f, 1.f); }
	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		auto* Part = Parts[I].Get();
		const auto& M = Motion[I];
		const float Time = Age - M.ReleaseAt;
		FTransform Pose = M.Pose;
		if (Time < 0.f)
		{
			// Vibrate under load, then pull the iris inwards before it blows out.
			const float T = Age / M.ReleaseAt;
			Pose.AddToTranslation(FVector(-16.*T, 6.*T*FMath::Sin(105.*Age), 0.));
			if (M.ReleaseAt == CoreBurstAt) { Pose.SetScale3D(Pose.GetScale3D()*(1.-.19*T*T)); }
		}
		else
		{
			if (Previous < M.ReleaseAt && M.ReleaseAt < CoreBurstAt)
			{
				Burst(Part->Bounds.Origin, 145.f, M.Angle < 0.f ? .68f : 0.f);
			}
			const float T = FMath::Clamp(Time / .54f, 0.f, 1.f);
			const FVector Direction = FRotator(0,M.Angle,0).Vector();
			Pose.AddToTranslation(Direction*(Time*(300.+I*41.)) + FVector(0,0,Time*(545.-1250.*Time)));
			Pose.SetRotation(FRotator(420.*Time, M.Angle*Time*5., 0).Quaternion()*Pose.GetRotation());
			Pose.SetScale3D(Pose.GetScale3D()*(1.-FMath::SmoothStep(0.f,1.f,T)));
			if (T >= 1.f) { Part->SetVisibility(false); continue; }
		}
		Part->SetRelativeTransform(Pose);
	}
}
