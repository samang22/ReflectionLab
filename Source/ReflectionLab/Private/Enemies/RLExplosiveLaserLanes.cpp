#include "Enemies/RLExplosiveLaserLanes.h"
#include "Framework/RLPlaytest.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/RLPlayerCharacter.h"
#include "Sound/SoundBase.h"

ARLExplosiveLaserLanes::ARLExplosiveLaserLanes()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	LaneA = CreateDefaultSubobject<UBoxComponent>(TEXT("LaneA"));
	LaneB = CreateDefaultSubobject<UBoxComponent>(TEXT("LaneB"));
	LaneC = CreateDefaultSubobject<UBoxComponent>(TEXT("LaneC"));
	LaneD = CreateDefaultSubobject<UBoxComponent>(TEXT("LaneD"));
	int32 Index = 0;
	for (UBoxComponent* Box : {LaneA.Get(), LaneB.Get(), LaneC.Get(), LaneD.Get()})
	{
		Box->SetupAttachment(RootComponent);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(false);
		Box->ShapeColor = FColor(255, 75, 40);
		Box->SetLineThickness(3);
		Box->InitBoxExtent(FVector(406.25, 1550, 100));
		Box->SetRelativeLocation(FVector((Index++ - 1.5) * 812.5, 0, 100));
	}
}

UStaticMeshComponent* ARLExplosiveLaserLanes::CreateVisual(UStaticMesh* Mesh, const FVector& Position, const FRotator& Rotation)
{
	auto* Visual = NewObject<UStaticMeshComponent>(this);
	Visual->SetupAttachment(RootComponent);
	Visual->SetStaticMesh(Mesh);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetCanEverAffectNavigation(false);
	Visual->SetCastShadow(false);
	Visual->SetReceivesDecals(false);
	Visual->RegisterComponent();
	Visual->SetWorldLocationAndRotation(Position, Rotation);
	Visuals.Add(Visual);
	return Visual;
}

void ARLExplosiveLaserLanes::Convert(int32 Index, ARLExplosiveBossPart& Part, float Time)
{
	if (Index < 0 || Index >= 4 || Emitters[Index].Bounds || !PlaneMesh || !ModuleMesh || !EmitterMesh || !BeamMaterial) { return; }
	UBoxComponent* Boxes[] = {LaneA, LaneB, LaneC, LaneD};
	auto& E = Emitters[Index];
	E.Bounds = Boxes[Index];
	E.DeployStart = Time;
	const FVector Size = E.Bounds->GetScaledBoxExtent() * 2;
	const FVector Center = E.Bounds->GetComponentLocation() - FVector(0, 0, Size.Z * 0.5 - 5);
	E.Surface = CreateVisual(PlaneMesh, Center, E.Bounds->GetComponentRotation());
	E.Surface->SetWorldScale3D(FVector(Size.X / 100, Size.Y / 100, 1));
	E.Surface->SetVisibility(false);
	E.Beam = E.Surface->CreateDynamicMaterialInstance(0, BeamMaterial);
	E.Beam->SetVectorParameterValue(TEXT("Center"), FLinearColor(Center));
	E.Beam->SetVectorParameterValue(TEXT("AxisU"), FLinearColor(E.Bounds->GetForwardVector() / FMath::Max(1., Size.X)));
	E.Beam->SetVectorParameterValue(TEXT("AxisV"), FLinearColor(-E.Bounds->GetRightVector() / FMath::Max(1., Size.Y)));

	const FVector Pivot = Part.GetWallMesh()->Bounds.Origin;
	E.Pivot = Pivot;
	E.Core = CreateVisual(EmitterMesh, Pivot, GetActorRotation());
	E.Core->SetWorldScale3D(FVector(0.01));
	E.Light = E.Core->CreateDynamicMaterialInstance(0, BeamMaterial);
	E.Light->SetScalarParameterValue(TEXT("Fill"), 1);
	for (auto& Wing : E.Wings)
	{
		Wing = CreateVisual(ModuleMesh, Pivot, GetActorRotation());
		Wing->SetWorldScale3D(FVector(0.01));
	}
	PoseEmitter(E, 0, 0, 0);
	UGameplayStatics::PlaySound2D(this, DeploySound, 0.65f, 0.75f);
	++Count;
	NextVolley = Time + FMath::Max(RecoveryDelay, DeployDuration);
}

void ARLExplosiveLaserLanes::RemoveEmitter(int32 Index)
{
	if (Index < 0 || Index >= 4 || !Emitters[Index].Bounds) { return; }
	auto& E = Emitters[Index];
	for (auto* Visual : { E.Core, E.Wings[0], E.Wings[1], E.Surface })
	{
		Visuals.RemoveSingleSwap(Visual);
		if (IsValid(Visual)) { Visual->DestroyComponent(); }
	}
	E = FEmitter();
	--Count;
	if (!Count && bCharging)
	{
		if (auto* Sound = ChargeAudio.Get()) { Sound->Stop(); }
		ChargeAudio.Reset();
		bCharging = false;
	}
}

void ARLExplosiveLaserLanes::PoseEmitter(FEmitter& E, float Open, float Charge, float Kick)
{
	const FVector Center = E.Pivot + FVector(0,0,75*(1-Open))
		+ GetActorRightVector() * (115*(1-Open) - 42*Charge + 38*Kick);
	const float Span = (69 + 43*Charge) * Open;
	E.Core->SetWorldLocation(Center);
	E.Core->SetWorldScale3D(FVector(FMath::Max(0.01f, Span*0.02f), 0.55, 0.48 + 0.18*Charge));
	for (int32 Side = 0; Side < 2; ++Side)
	{
		auto* Wing = E.Wings[Side];
		Wing->SetWorldLocation(Center + GetActorForwardVector() * ((Side ? 1 : -1) * (Span + 18)));
		Wing->SetWorldScale3D(FVector(0.95));
	}
}

FVector ARLExplosiveLaserLanes::GetArenaHalfSize() const
{
	return (LaneD->GetComponentLocation() - LaneA->GetComponentLocation()).GetAbs().IsNearlyZero()
		? LaneA->GetScaledBoxExtent()
		: FVector(FVector::Dist2D(LaneD->GetComponentLocation(), LaneA->GetComponentLocation()) * 0.5
			+ LaneA->GetScaledBoxExtent().X, LaneA->GetScaledBoxExtent().Y, 0);
}

bool ARLExplosiveLaserLanes::ShowHazard(int32 Slot, FVector Center, FVector Direction, float Length,
	float Width, float Progress, float Flash, float Opacity)
{
	if (!TelegraphMaterial || !PlaneMesh || Slot < 0 || Slot >= int32(UE_ARRAY_COUNT(Hazards))) { return false; }
	auto& Field = Hazards[Slot];
	if (!Field.Surface)
	{
		Field.Surface = CreateVisual(PlaneMesh, Center, FRotator::ZeroRotator);
		Field.Surface->ComponentTags.Add(TEXT("SpecialTelegraph"));
		Field.Material = Field.Surface->CreateDynamicMaterialInstance(0, TelegraphMaterial);
	}
	if (!Field.Material) { Field.Surface->SetVisibility(false); return false; }
	const bool bRound = Direction.IsNearlyZero();
	Center.Z = LaneA->GetComponentLocation().Z - LaneA->GetScaledBoxExtent().Z + 7 + Slot * 0.2;
	Field.Surface->SetWorldLocationAndRotation(Center, bRound ? FRotator::ZeroRotator : Direction.Rotation());
	Field.Surface->SetWorldScale3D(FVector(Length/100, Width/100, 1));
	Field.Surface->SetVisibility(true);
	Field.Material->SetScalarParameterValue(TEXT("Circular"), bRound ? 1.f : 0.f);
	Field.Material->SetScalarParameterValue(TEXT("Progress"), Progress);
	Field.Material->SetScalarParameterValue(TEXT("Flash"), Flash);
	Field.Material->SetScalarParameterValue(TEXT("OpacityScale"), Opacity);
	return true;
}

void ARLExplosiveLaserLanes::HideHazards()
{
	for (auto& Field : Hazards) { if (Field.Surface) { Field.Surface->SetVisibility(false); } }
}

void ARLExplosiveLaserLanes::PlayHazardSound(bool bFire)
{
	if (auto* Sound = ChargeAudio.Get()) { Sound->Stop(); }
	ChargeAudio.Reset();
	if (bFire) { UGameplayStatics::PlaySound2D(this, FireSound, 0.6f); }
	else { ChargeAudio = UGameplayStatics::SpawnSound2D(this, ChargeSound, 0.55f); }
}

void ARLExplosiveLaserLanes::Interrupt()
{
	HideHazards();
	if (auto* Sound = ChargeAudio.Get()) { Sound->Stop(); }
	ChargeAudio.Reset();
	bCharging = false;
	for (auto& E : Emitters)
	{
		if (!E.Bounds) { continue; }
		E.ChargeStart = -1;
		E.Surface->SetVisibility(false);
		E.Light->SetScalarParameterValue(TEXT("Flash"), 0);
		PoseEmitter(E, 1, 0, 0);
	}
}

void ARLExplosiveLaserLanes::ResetEncounter()
{
	Interrupt();
	for (UStaticMeshComponent* Visual : Visuals) { if (IsValid(Visual)) { Visual->DestroyComponent(); } }
	Visuals.Reset();
	for (auto& Field : Hazards) { Field = FHazard(); }
	for (auto& E : Emitters) { E = FEmitter(); }
	Count = 0;
	LastFire = -100;
	bAlternate = false;
}

void ARLExplosiveLaserLanes::BeginVolley(float Time)
{
	const bool bSweep = Count == 4 || (Count == 3 && bAlternate);
	if (Count == 3) { bAlternate = !bAlternate; }
	int32 Order = 0;
	for (auto& E : Emitters)
	{
		if (!E.Bounds) { continue; }
		E.ChargeStart = Time + (bSweep ? StepDelay * Order : 0.f);
		E.bFired = false;
		++Order;
	}
	bCharging = true;
	ChargeAudio = UGameplayStatics::SpawnSound2D(this, ChargeSound, 0.65f);
	NextVolley = Time + FMath::Max(float(Periods[Count - 1]), ChargeDuration + (bSweep ? StepDelay * (Count - 1) : 0.f) + FlashDuration);
}

bool ARLExplosiveLaserLanes::Update(float Time, APawn* Player, bool bSpecialDue, bool bSpecialActive)
{
	// Reserve the attack window for a due special, then give the player a full telegraph.
	const bool bCanStart = bSpecialDue && !bSpecialActive && !bCharging && Time - LastFire >= RingGrace;
	if (Count && !bCharging && !bSpecialActive && !bSpecialDue && Time >= NextVolley) { BeginVolley(Time); }
	bool bFire = false;
	bool bHit = false;
	bCharging = false;
	for (auto& E : Emitters)
	{
		if (!E.Bounds) { continue; }
		const float Age = Time - E.DeployStart;
		if (E.DeployStart >= 0)
		{
			if (Age >= DeployDuration) { E.DeployStart = -1; }
			const float Open = FMath::SmoothStep(0.f, DeployDuration, Age);
			PoseEmitter(E, Open, 0, 0);
		}
		if (E.ChargeStart < 0) { continue; }
		const float Offset = Time - E.ChargeStart;
		const float SinceFire = Offset - ChargeDuration;
		bCharging |= SinceFire < 0;
		if (Offset < 0) { continue; }
		if (SinceFire >= 0 && !E.bFired)
		{
			E.bFired = true;
			bFire = true;
			const FVector Local = E.Bounds->GetComponentTransform().InverseTransformPosition(Player->GetActorLocation()).GetAbs();
			const FVector Extent = E.Bounds->GetUnscaledBoxExtent();
			bHit |= Local.X <= Extent.X && Local.Y <= Extent.Y;
		}
		const float Fade = 1.f - FMath::Clamp((SinceFire - FlashDuration) / Afterglow, 0.f, 1.f);
		const float Fill = FMath::Min(1.f, Offset / ChargeDuration);
		const float Kick = SinceFire >= 0 ? 1.f - FMath::SmoothStep(0.f, 0.28f, SinceFire) : 0.f;
		PoseEmitter(E, 1, SinceFire < 0 ? Fill : Fade * (1-Kick), Kick);
		E.Surface->SetVisibility(Fade > 0);
		E.Beam->SetScalarParameterValue(TEXT("Fill"), Fill);
		E.Beam->SetScalarParameterValue(TEXT("Flash"), SinceFire >= 0 ? Fade : 0);
		E.Beam->SetScalarParameterValue(TEXT("Strength"), Fade * (SinceFire > FlashDuration ? 0.28f : 1.f));
		E.Light->SetScalarParameterValue(TEXT("Flash"), Fill * Fade);
		if (Fade <= 0) { E.ChargeStart = -1; }
	}
	if (bFire)
	{
		FRLPlaytest::Event(this, TEXT("hazard_cast"));
		LastFire = Time;
		UGameplayStatics::PlaySound2D(this, FireSound, 0.7f);
	}
	// Damage can synchronously clear this encounter, so dispatch it after traversing the emitters.
	if (bHit) { ResolveHazardHit(Player); }
	return bCanStart;
}

void ARLExplosiveLaserLanes::ResolveHazardHit(APawn* Player)
{
	auto* Character = Cast<ARLPlayerCharacter>(Player);
	if (Character && Character->IsRolling()) { Character->TryRewardPerfectDodge(Damage); }
	else { UGameplayStatics::ApplyDamage(Player, Damage, nullptr, this, nullptr); }
}
