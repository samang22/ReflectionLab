#include "Enemies/RLCrossReturnBoss.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

UStaticMeshComponent* ARLCrossReturnBoss::MakeGuide()
{
	auto* Segment = NewObject<UStaticMeshComponent>(this);
	Segment->SetStaticMesh(ShieldVisual->GetStaticMesh());
	Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Segment->SetGenerateOverlapEvents(false);
	Segment->SetCanEverAffectNavigation(false);
	Segment->SetCastShadow(false);
	Segment->SetReceivesDecals(false);
	Segment->SetVisibility(false);
	Segment->RegisterComponent();
	return Segment;
}

void ARLCrossReturnBoss::HideTwinGuides()
{
	for (const auto& Segment : TwinGuides) { Segment->SetVisibility(false); }
}

void ARLCrossReturnBoss::PlaceGuide(int32 Index, const FVector& From, const FVector& To, float Width, const FLinearColor& Tint)
{
	if (!TwinGuides.IsValidIndex(Index))
	{
		auto* Segment = MakeGuide();
		Segment->CreateDynamicMaterialInstance(0, DeathEffectShardMaterial);
		TwinGuides.Add(Segment);
	}
	auto* Segment = TwinGuides[Index].Get();
	auto* Material = Cast<UMaterialInstanceDynamic>(Segment->GetMaterial(0));
	if (!Material) { return; }
	Material->SetVectorParameterValue(TEXT("ProjectileColor"), Tint);
	Material->SetScalarParameterValue(TEXT("EmissiveIntensity"), 1.8f);
	const FVector Delta = To - From;
	const FVector Size = Segment->GetStaticMesh()->GetBounds().BoxExtent * 2.;
	Segment->SetWorldTransform(FTransform(Delta.Rotation(), (From+To)*.5,
		FVector(Delta.Size(), Width, Width) / Size.ComponentMax(FVector::OneVector)));
	Segment->SetVisibility(true);
}

void ARLCrossReturnBoss::UpdateTwinGuides(const ARLCrossReturnBoss& Gun)
{
	if (GetNetMode() == NM_DedicatedServer || !DeathEffectShardMaterial || !ShieldVisual->GetStaticMesh()) { return; }
	const auto* Guarded = HasTwinGuard() ? this : Gun.HasTwinGuard() ? &Gun : nullptr;
	int32 Index = 0;
	const FVector Low(0,0,-40);
	if (Guarded || UnlockFlash > 0.f)
	{
		const auto* Target = Guarded ? Guarded : (bFirstBrokenLastStagger ? this : &Gun);
		const auto* Donor = Target == this ? &Gun : this;
		const FVector End = Target->GetActorLocation() + Low;
		const FVector Start = Donor->GetActorLocation() + Low;
		FLinearColor Tint;
		Donor->GetProjectileOriginTint(Tint);
		if (Guarded)
		{
			UpdateTransfer(*Guarded, true);
			const FVector Gap = FVector::CrossProduct(FVector::UpVector, (End-Start).GetSafeNormal2D()) *
				(IsCrossfireWarning() ? 28. : 14.);
			PlaceGuide(Index++, Start-Gap, End-Gap, GuardFlash > 0.f ? 18.f : IsCrossfireWarning() ? 4.f : 9.f, Tint);
		}
		// The outer hexagon fragments without toggling the underlying personal barrier.
		const float Split = Guarded ? 0.f : 1.f - UnlockFlash / .32f;
		const double Radius = Target->ShieldVisual->Bounds.BoxExtent.GetMax() * 1.18 + 76. * Split;
		const FVector Center = Target->GetActorLocation() + FVector(0,0,18);
		if (GuardFlash > 0.f) { Tint = FLinearColor::White; }
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector A = Center + FRotator(0, I * 60., 0).Vector() * Radius;
			const FVector B = Center + FRotator(0, (I + 1) * 60., 0).Vector() * Radius;
			const double Trim = .06 + .42 * Split;
			PlaceGuide(Index++, FMath::Lerp(A,B,Trim), FMath::Lerp(B,A,Trim),
				(1.f - Split) * (GuardFlash > 0.f ? 21.f : 11.f), Tint);
		}
	}
	if (Gun.IsRescuePrimed() && !IsCrossfireWarning())
	{
		// Aim the outer prongs while charging. The complete five lanes lock at the break.
		const FVector Start = Gun.MuzzlePoint->GetComponentLocation() + Low;
		const FVector Aim = (GetActorLocation() + Low - Start).GetSafeNormal2D();
		for (float Angle : {-16.f,16.f})
		{
			PlaceGuide(Index++, Start, Start + Aim.RotateAngleAxis(Angle, FVector::UpVector) * 320.,
				8.f, FLinearColor(1.f, .24f, .025f));
		}
	}
	if (CoverVolleys)
	{
		const FVector Start = Gun.MuzzlePoint->GetComponentLocation() + Low;
		const FVector Direction = (CoverTarget - Start).GetSafeNormal2D();
		for (int32 I = -2; I <= 2; ++I)
		{
			const FVector Aim = Direction.RotateAngleAxis(I * 8., FVector::UpVector);
			PlaceGuide(Index++, Start, Start + Aim * (FVector::Dist2D(Start, CoverTarget) + 260.),
				I == -2 || I == 2 ? 9.f : 4.f, FLinearColor(1.f, .24f, .025f));
		}
	}
	if (CrossfireWarning > 0.f || GunFireIn >= 0.f || RunnerFireIn >= 0.f)
	{
		const auto ShowAim = [&](const ARLCrossReturnBoss& Unit, float Delay)
		{
			if (CrossfireWarning <= 0.f && Delay < 0.f) { return; }
			FLinearColor Tint;
			Unit.GetProjectileOriginTint(Tint);
			const FVector Start = Unit.MuzzlePoint->GetComponentLocation() + Low;
			const FVector End = CrossfireTarget + Low;
			const FVector Travel = End - Start;
			const float Alpha = 1.f - CrossfireWarning / (bSecondVolley ? .65f : 1.f);
			const bool bFirst = Unit.IsRunner() == bSecondVolley;
			const float Progress = FMath::Clamp((Alpha - (bFirst ? 0.f : .25f)) / .75f, 0.f, 1.f);
			PlaceGuide(Index++, Start, End, bFirst ? 11.f : 6.f, Tint);
			if (Progress > 0.f)
			{
				PlaceGuide(Index++, Start + Travel * FMath::Max(0.f, Progress - .2f), Start + Travel * Progress, 19.f, Tint);
			}
		};
		ShowAim(Gun, GunFireIn);
		ShowAim(*this, RunnerFireIn);
	}
	for (; Index < TwinGuides.Num(); ++Index) { TwinGuides[Index]->SetVisibility(false); }
}
