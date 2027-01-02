#include "Enemies/Components/RLEnemyFeedbackComponent.h"

#include "Animation/RLEnemyAnimInstance.h"
#include "Combat/RLProjectile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyKitComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"

void URLEnemyFeedbackComponent::PlayBodyHit(const FVector& Direction, const ARLProjectile* Shot, bool bBat, bool bLethal)
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	const bool bPerfect = Shot && Shot->WasPerfectParried();
	const bool bBlast = Shot && Shot->IsExplosive();
	const float Angle = bBlast ? 29.f : bBat ? 23.f : bPerfect ? 19.f : 11.f;
	const float Hold = bBat ? 0.f : bLethal ? .1f : bPerfect ? .065f : .035f;
	StartImpact(Direction, Angle, Hold, bBat, true);
	bFinishingBlow = bLethal;

	if (bLethal && DefeatSound && DefeatVolume > 0.f)
	{
		// The clip has a short lead-in. Play at the contact point so pooling cannot cut off the joints.
		UGameplayStatics::PlaySoundAtLocation(this, DefeatSound, GetOwner()->GetActorLocation(),
			DefeatVolume, FMath::FRandRange(.96f, 1.04f));
	}
	const bool bUseBatSounds = bBat && !BatHitSounds.IsEmpty();
	const auto& Sounds = bUseBatSounds ? BatHitSounds : BodyHitSounds;
	if (Sounds.IsEmpty()) { PlayHitSound(); return; }
	int32& LastIndex = bUseBatSounds ? LastBatSound : LastBodySound;
	const int32 Count = Sounds.Num();
	LastIndex = Count > 1 && Sounds.IsValidIndex(LastIndex)
		? (LastIndex + FMath::RandRange(1, Count - 1)) % Count : FMath::RandHelper(Count);
	if (auto* Sound = Sounds[LastIndex].Get())
	{
		const float Gain = bBat ? 1.f : bPerfect || bBlast ? .85f : .65f;
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetOwner()->GetActorLocation(), BodyHitVolume * Gain,
			FMath::FRandRange(.96f, 1.04f) * (bBat ? .96f : 1.05f));
	}
	else { PlayHitSound(); }
}

void URLEnemyFeedbackComponent::PlayBarrierBreak(const FVector& Direction)
{
	// The existing shield shards and rupture audio own the break. No health flash.
	if (GetNetMode() != NM_DedicatedServer && !Direction.IsNearlyZero())
	{
		StartImpact(Direction, 15.f, .085f, false, false);
	}
}

void URLEnemyFeedbackComponent::StartImpact(const FVector& Direction, float Angle, float Hold, bool bBat, bool bShowFlash)
{
	ResetImpact();
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Mesh = Enemy->GetMesh();
	ImpactTime = GetWorld()->GetRealTimeSeconds();
	PoseHold = Hold;
	if (ImpactSurfaces.IsEmpty() && Mesh && Mesh->IsVisible())
	{
		if (auto* Anim = Cast<URLEnemyAnimInstance>(Mesh->GetAnimInstance()))
		{
			Anim->ReactToHit(Direction, Angle, bBat);
		}
		if (Hold > 0.f && !Mesh->bPauseAnims)
		{
			Mesh->bPauseAnims = true;
			bHeldPose = true;
		}
	}
	SetComponentTickEnabled(true);
	if (!ImpactOverlay || !bShowFlash) { return; }
	if (!FlashMID) { FlashMID = UMaterialInstanceDynamic::Create(ImpactOverlay, this); }
	if (!FlashMID) { return; }
	const auto Mark = [this](UMeshComponent* Surface)
	{
		if (!Surface || !Surface->IsVisible() || Surface->bHiddenInGame) { return; }
		SavedOverlays.Add(Surface, Surface->GetOverlayMaterial());
		Surface->SetOverlayMaterial(FlashMID);
	};
	if (ImpactSurfaces.IsEmpty())
	{
		Mark(Mesh);
		for (auto& Piece : Enemy->TrialKit->ActiveParts()) { Mark(Piece.Get()); }
	}
	else
	{
		for (auto* Part : TInlineComponentArray<UMeshComponent*>(Enemy))
		{
			if (ImpactSurfaces.Contains(Part->GetFName())) { Mark(Part); }
		}
	}
	const float Radius = FMath::Max(Enemy->GetSimpleCollisionRadius(), Enemy->GetBatTargetRadius());
	const FVector Point = Enemy->GetActorLocation() - Direction * Radius + FVector(0., 0., 35.);
	FlashMID->SetVectorParameterValue(TEXT("Contact"), FLinearColor(Point.X, Point.Y, Point.Z, FMath::Max(78.f, Radius)));
	FadeImpact(*FlashMID, 0.f);
}

void URLEnemyFeedbackComponent::FadeImpact(UMaterialInstanceDynamic& Flash, float Seconds)
{
	Flash.SetScalarParameterValue(TEXT("ImpactAge"), FMath::Clamp(Seconds, 0.f, .12f));
}

void URLEnemyFeedbackComponent::UpdateImpact()
{
	const float Age = GetWorld()->GetRealTimeSeconds() - ImpactTime;
	if (Age >= .12f) { ResetImpact(); return; }
	if (bHeldPose && Age >= PoseHold)
	{
		CastChecked<ARLEnemyCharacter>(GetOwner())->GetMesh()->bPauseAnims = false;
		bHeldPose = false;
	}
	if (FlashMID && !SavedOverlays.IsEmpty()) { FadeImpact(*FlashMID, Age); }
}

UMaterialInstanceDynamic* URLEnemyFeedbackComponent::DetachFinishingFlash()
{
	if (!bFinishingBlow || SavedOverlays.IsEmpty()) { return nullptr; }
	auto* Flash = FlashMID.Get();
	ResetImpact();
	FlashMID = nullptr;
	return Flash;
}

void URLEnemyFeedbackComponent::ResetImpact()
{
	if (bHeldPose)
	{
		if (auto* Character = Cast<ACharacter>(GetOwner()))
		{
			if (auto* Mesh = Character->GetMesh()) { Mesh->bPauseAnims = false; }
		}
	}
	bHeldPose = bFinishingBlow = false;
	for (const auto& Pair : SavedOverlays)
	{
		if (IsValid(Pair.Key) && Pair.Key->GetOverlayMaterial() == FlashMID)
		{
			Pair.Key->SetOverlayMaterial(Pair.Value);
		}
	}
	SavedOverlays.Reset();
	ImpactTime = -1.;
}
