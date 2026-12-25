#include "Combat/RLImpactMarks.h"
#include "Framework/RLCampaignVera.h"
#include "Combat/RLBreakableWall.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const FName MarkTag(TEXT("RL.SurfaceMark"));
	constexpr int32 HitLimit = 128;
	constexpr int32 BurnLimit = 24;
}

void URLImpactMarks::FPool::Clear(bool bDestroy)
{
	for (auto& Item : Items)
	{
		if (auto* Decal = Item.Get())
		{
			Decal->SetVisibility(false);
			Decal->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			if (bDestroy) { Decal->DestroyComponent(); }
		}
	}
	Next = 0;
}

void URLImpactMarks::BeginRoom(ULevel* Level)
{
	Hits.Clear(!Level);
	Burns.Clear(!Level);
	if (!Level) { Components.Reset(); }
	Room = Level;
	auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	Material = Level && Mode ? Mode->ImpactMarkMaterial.Get() : nullptr;
}

void URLImpactMarks::Deinitialize()
{
	Hits.Clear(true);
	Burns.Clear(true);
	Super::Deinitialize();
}

bool URLImpactMarks::Accepts(const UPrimitiveComponent* Surface) const
{
	const auto* Target = Surface ? Surface->GetOwner() : nullptr;
	return Target && Target->GetLevel() == Room.Get() && !Target->IsHidden() &&
		(Target->IsA<AStaticMeshActor>() || Target->IsA<ARLBreakableWall>()) &&
		Surface->bReceivesDecals && Surface->IsQueryCollisionEnabled();
}

void URLImpactMarks::AddHit(const FHitResult& Hit, bool bReturned)
{
	if (!Material.IsValid() || !Hit.IsValidBlockingHit() || !Accepts(Hit.GetComponent())) { return; }
	Place(*Hit.GetComponent(), Hit.ImpactPoint, Hit.ImpactNormal, false, bReturned);
}

void URLImpactMarks::AddBlast(const FVector& Center, float Radius)
{
	if (!Material.IsValid() || Radius <= 0.f) { return; }
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	// The projectile itself is WorldDynamic. Walls, closed doors and floors block as WorldStatic.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RLBlastSurface), false);
	TArray<UPrimitiveComponent*, TInlineAllocator<9>> Seen;
	// Project onto the floor and each distinct nearby face, never through a wall.
	for (int32 Index = -1; Index < 8; ++Index)
	{
		const FVector Axis = Index < 0 ? FVector::DownVector : FVector::ForwardVector.RotateAngleAxis(Index * 45.f, FVector::UpVector);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, Center, Center + Axis * Radius, Objects, Query)) { continue; }
		auto* Surface = Hit.GetComponent();
		if (!Accepts(Surface) || Seen.Contains(Surface) || Hit.bStartPenetrating) { continue; }
		Seen.Add(Surface);
		const FVector N = Hit.ImpactNormal;
		const FVector Foot = Center - N * FVector::DotProduct(Center - FVector(Hit.ImpactPoint), N);
		Place(*Surface, Surface->Bounds.GetBox().IsInsideOrOn(Foot) ? Foot : FVector(Hit.ImpactPoint), N, true, false);
		if (Index < 0 && N.Z > .7) { URLCampaignVera::Cue(this, TEXT("R01Floor")); }
	}
}

void URLImpactMarks::Place(UPrimitiveComponent& Surface, const FVector& Point, const FVector& Normal, bool bBlast, bool bReturned)
{
	FPool& Pool = bBlast ? Burns : Hits;
	const int32 Limit = bBlast ? BurnLimit : HitLimit;
	if (!Pool.Items.IsValidIndex(Pool.Next)) { Pool.Items.AddDefaulted(); }
	auto& Slot = Pool.Items[Pool.Next];
	auto* Decal = Slot.Get();
	if (!Decal)
	{
		Decal = NewObject<UDecalComponent>(GetWorld(), NAME_None, RF_Transient);
		Slot = Decal;
		Components.Add(Decal);
		Decal->ComponentTags.Add(MarkTag);
		Decal->SetMobility(EComponentMobility::Movable);
		Decal->SetAbsolute(false, false, true);
		Decal->SetDecalMaterial(Material.Get());
		Decal->SetFadeScreenSize(0.f);
		Decal->SetVisibility(false);
		Decal->RegisterComponentWithWorld(GetWorld());
	}
	Decal->AttachToComponent(&Surface, FAttachmentTransformRules::KeepWorldTransform);
	FRotator Facing = (-Normal).Rotation();
	Facing.Roll = Variation.FRandRange(0.f, 360.f);
	const float Size = (bBlast ? 82.f : (bReturned ? 10.f : 7.f)) * Variation.FRandRange(.8f, 1.2f);
	Decal->DecalSize = FVector(bBlast ? 5.f : 3.f, Size, Size);
	Decal->SetWorldLocationAndRotation(Point, Facing);
	// Shader inputs: game time, noise seed, mark type, opacity.
	Decal->SetDecalColor(FLinearColor(GetWorld()->GetTimeSeconds(), Variation.FRand(), bBlast ? 2.f : (bReturned ? 1.f : 0.f), 1.f));
	Decal->SetVisibility(true);
	Pool.Next = (Pool.Next + 1) % Limit;
	// Fade the oldest few marks as the ring buffer fills, without a timer per hit.
	for (int32 Step = 0; Step < 4; ++Step)
	{
		const int32 Index = (Pool.Next + Step) % Limit;
		if (!Pool.Items.IsValidIndex(Index)) { continue; }
		if (auto* Old = Pool.Items[Index].Get(); Old && Old->IsVisible())
		{
			auto Color = Old->DecalColor;
			Color.A = (Step + 1) * .2f;
			Old->SetDecalColor(Color);
		}
	}
}

void URLImpactMarks::TransferSurfaceMarks(USceneComponent& From, USceneComponent* To)
{
	for (int32 I = From.GetAttachChildren().Num() - 1; I >= 0; --I)
	{
		USceneComponent* Child = From.GetAttachChildren()[I];
		if (!Child || !Child->ComponentHasTag(MarkTag)) { continue; }
		if (To) { Child->AttachToComponent(To, FAttachmentTransformRules::KeepRelativeTransform); }
		else
		{
			Child->SetVisibility(false);
			Child->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
	}
}
