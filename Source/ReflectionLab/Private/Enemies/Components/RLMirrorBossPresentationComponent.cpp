#include "Enemies/Components/RLMirrorBossPresentationComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

void URLMirrorBossPresentationComponent::InitializeMaterials(UStaticMeshComponent& Iris, UStaticMeshComponent& Lift)
{
	IrisMaterial = Iris.CreateDynamicMaterialInstance(0);
	LiftMaterial = Lift.CreateDynamicMaterialInstance(0);
}

void URLMirrorBossPresentationComponent::ResetMotion()
{
	HoverTime = RotorAngle = Landing = Windup = 0.f;
}

void URLMirrorBossPresentationComponent::Update(float DeltaTime, const FRLMirrorHoverPose& Pose,
	UStaticMeshComponent& Hull, UStaticMeshComponent& Rams, UStaticMeshComponent& Rotor, UStaticMeshComponent& Iris)
{
	if (!Hull.GetStaticMesh()) { return; }
	HoverTime += DeltaTime;
	const float Rebuild = FMath::SmoothStep(0.f, 1.f, Pose.ReformRemainingFraction);
	Landing = Pose.bStaggered ? FMath::Min(1.f, Landing + DeltaTime * 4.f) :
		(Pose.ReformRemainingFraction > 0.f ? FMath::Min(Landing, Rebuild) : 0.f);
	const float Drop = Landing * Landing;
	const float Power = 1.f - Drop;
	const bool bRush = Pose.bCharging;
	Windup = FMath::FInterpTo(Windup, Pose.bPreparingCharge ? 1.f : 0.f, DeltaTime, bRush ? 35.f : 9.f);
	const float Impact = FMath::Clamp(Pose.CounterDelay * 4.f, 0.f, 1.f);
	const float Bob = FMath::Sin(HoverTime * 3.4f);
	const float Pitch = Windup * 5.f - (bRush ? 8.f : 0.f) - Drop * 6.f;
	const float Roll = Impact * 7.f * FMath::Sin(65.f * Pose.CounterDelay) + Drop * 3.f;
	Hull.SetRelativeLocationAndRotation(
		FVector(-10.f * Windup, 0.f, Power * (3.f * Bob - 9.f * Windup) - 121.f * Drop),
		FRotator(Pitch, 0.f, Roll));
	Rams.SetRelativeScale3D(FVector(1.f + Windup * 0.05f, 1.f, 1.f));
	RotorAngle = FMath::Fmod(RotorAngle + DeltaTime * Power * (65.f + Windup * 310.f + Impact * 400.f), 360.f);
	Rotor.SetRelativeRotation(FRotator(0.f, RotorAngle, 0.f));
	Iris.SetRelativeRotation(FRotator(0.f, -RotorAngle * 0.5f, 0.f));
	if (IrisMaterial)
	{
		IrisMaterial->SetVectorParameterValue(TEXT("Tint"), Pose.bOccupied ? FLinearColor(1.f, 0.06f, 0.02f) : FLinearColor::White);
		IrisMaterial->SetScalarParameterValue(TEXT("Glow"), Power * (3.f + Bob + Impact * 10.f + Windup * 5.f));
	}
	if (LiftMaterial)
	{
		LiftMaterial->SetScalarParameterValue(TEXT("Glow"), Power * (bRush ? 18.f : 3.f + Windup * 7.f + Bob));
	}
}
