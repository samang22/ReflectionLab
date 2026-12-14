#include "Combat/RLProjectileMirrorWall.h"
#include "Combat/RLProjectile.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ARLProjectileMirrorWall::ARLProjectileMirrorWall()
{
	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MirrorVisual"));
	SetRootComponent(Visual);
	Visual->SetMobility(EComponentMobility::Movable);
	Visual->SetCollisionProfileName(TEXT("BlockAll"));
	Visual->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Visual->SetStaticMesh(Cube.Object);
}

void ARLProjectileMirrorWall::Configure(float HalfWidth, UMaterialInterface* Material, int32 BounceLimit)
{
	MaxBounces = FMath::Clamp(BounceLimit,1,8);
	SetActorScale3D(FVector(HalfWidth / 50, HalfThickness / 50, 2));
	if (Material) { Visual->SetMaterial(0, Material); }
	WallMaterial = Visual->CreateDynamicMaterialInstance(0);
	SetPossession(nullptr);
}

void ARLProjectileMirrorWall::SetPossession(APawn* Boss, bool bWarning)
{
	if (CounterFlash.IsValid() && GetWorld()) { GetWorldTimerManager().ClearTimer(CounterFlash); }
	if (CaptureRing)
	{
		GetWorldTimerManager().ClearTimer(CaptureTimer);
		CaptureRing->SetVisibility(false);
	}
	Possessor = Boss;
	if (Boss) { SetChargeColor(FLinearColor(1.f, 0.012f, 0.006f)); }
	else if (bWarning) { SetChargeColor(FLinearColor(1.f, 0.52f, 0.015f)); }
	else if (ActorHasTag(TEXT("RL.CrossTarget"))) { SetChargeColor(FLinearColor(0.02f, 0.68f, 0.8f)); }
	else { SetChargeColor(FLinearColor(0.1f, 0.35f, 0.85f)); }
}

void ARLProjectileMirrorWall::PlayCapturePulse(UStaticMesh* Segment, UMaterialInterface* Material, float Radius)
{
	const FVector Center = GetActorLocation();
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	for (TActorIterator<ARLProjectile> It(GetWorld()); Player && It; ++It)
	{
		if (It->IsPoolActive() && !It->IsFadingOut() && !It->IsReflected() && It->CanBeReflected() &&
			FVector::DistSquared2D(It->GetActorLocation(), Center) <= FMath::Square(Radius))
		{
			It->Reflect(Player, Player, -It->GetVelocity(), {});
		}
	}
	FlashCounter();
	PlayDeploymentSound(true);
	if (!Segment || !Material || GetNetMode() == NM_DedicatedServer) { return; }
	if (!CaptureRing)
	{
		CaptureRing = NewObject<UInstancedStaticMeshComponent>(this);
		CaptureRing->SetupAttachment(Visual);
		CaptureRing->SetAbsolute(true, true, true);
		CaptureRing->SetStaticMesh(Segment);
		CaptureRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CaptureRing->SetCanEverAffectNavigation(false);
		CaptureRing->SetCastShadow(false);
		auto* Glow = UMaterialInstanceDynamic::Create(Material, this);
		Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(0.01f, 1.f, 0.85f));
		Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.2f);
		CaptureRing->SetMaterial(0, Glow);
		constexpr int32 Count = 48;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FRotator Angle(0, 360.f * Index / Count, 0);
			CaptureRing->AddInstance(FTransform(Angle, Angle.Vector() * 100., FVector(0.025, 0.125, 0.05)));
		}
		CaptureRing->RegisterComponent();
	}
	CaptureStart = GetWorld()->GetTimeSeconds();
	CaptureRadius = Radius;
	CaptureRing->SetWorldLocation(GetActorLocation());
	CaptureRing->SetVisibility(true);
	UpdateCapturePulse();
	GetWorldTimerManager().SetTimer(CaptureTimer, this, &ThisClass::UpdateCapturePulse, 1.f / 60.f, true);
}

void ARLProjectileMirrorWall::UpdateCapturePulse()
{
	const float Alpha = FMath::Clamp(float((GetWorld()->GetTimeSeconds() - CaptureStart) / 0.35), 0.f, 1.f);
	const float Scale = FMath::Lerp(0.2f, 1.f, Alpha) * CaptureRadius / 100.f;
	CaptureRing->SetWorldScale3D(FVector(Scale, Scale, 1.f));
	if (Alpha >= 1.f)
	{
		CaptureRing->SetVisibility(false);
		GetWorldTimerManager().ClearTimer(CaptureTimer);
	}
}

void ARLProjectileMirrorWall::FlashCounter()
{
	if (GetPossessor() && ActorHasTag(TEXT("RL.CrossTarget"))) { return; }
	SetChargeColor(FLinearColor(0.01f, 1.f, 0.85f));
	GetWorldTimerManager().SetTimer(CounterFlash, this, &ThisClass::RestorePanelColor, 0.45f);
}

void ARLProjectileMirrorWall::RestorePanelColor()
{
	SetPossession(GetPossessor());
}

void ARLProjectileMirrorWall::SetChargeColor(const FLinearColor& Color)
{
	if (!WallMaterial) { WallMaterial = Visual->CreateDynamicMaterialInstance(0); }
	if (WallMaterial)
	{
		WallMaterial->SetVectorParameterValue(TEXT("SurfaceColor"), Color);
	}
}

FVector ARLProjectileMirrorWall::AssistPlayerBank(const FVector& Contact, const FVector& Outgoing) const
{
	const APawn* Target = BankTarget.Get();
	if (!Target || GetPossessor()) { return Outgoing; }

	const FVector Aim = (Target->GetActorLocation() - Contact).GetSafeNormal2D();
	const FVector Natural = Outgoing.GetSafeNormal2D();
	const FVector Normal = GetActorRightVector();
	if (FVector::DotProduct(Natural, Aim) < FMath::Cos(FMath::DegreesToRadians(10.0)) ||
		FVector::DotProduct(Natural, Normal) * FVector::DotProduct(Aim, Normal) <= 0.0)
	{
		return Outgoing;
	}

	// Correct only at contact. Keep some angular error and preserve speed.
	FVector Result = FMath::Lerp(Natural, Aim, 0.8).GetSafeNormal2D() * Outgoing.Size2D();
	Result.Z = Outgoing.Z;
	return Result;
}

FVector ARLProjectileMirrorWall::GetMirroredTarget(const FVector& Target, float ProjectileRadius) const
{
	const FVector Normal = -GetActorRightVector();
	const FVector Plane = GetActorLocation() + Normal * (HalfThickness + FMath::Max(0.0f, ProjectileRadius));
	FVector Result = Target - 2 * FVector::DotProduct(Target-Plane, Normal) * Normal;
	Result.Z = Target.Z;
	return Result;
}

void ARLProjectileMirrorWall::ConfigureBounce(UProjectileMovementComponent* Movement) const
{
	if (!Movement) { return; }
	Movement->bShouldBounce = true;
	Movement->Bounciness = 1;
	Movement->Friction = 0;
	Movement->BounceVelocityStopSimulatingThreshold = 0;
}

void ARLProjectileMirrorWall::PlayDeploymentSound(bool bLocking) const
{
	if (!DeploymentSound) { return; }
	UGameplayStatics::PlaySoundAtLocation(this, DeploymentSound, GetActorLocation(),
		bLocking ? 0.8f : 0.36f, bLocking ? 0.78f : 0.94f);
}

void ARLProjectileMirrorWall::PlayRicochetFeedback(const FHitResult& Hit, const FVector& IncomingVelocity)
{
	if (!RicochetMaterial && !RicochetSound) { return; }
	if (RicochetSound && !GetWorldTimerManager().IsTimerActive(RicochetTimer))
	{
		UGameplayStatics::PlaySoundAtLocation(this, RicochetSound, Hit.ImpactPoint, 0.58f, 1.22f);
	}
	if (RicochetMaterial && !ImpactFlash)
	{
		const auto AddVisual = [this]()
		{
			auto* Mesh = NewObject<UStaticMeshComponent>(this);
			Mesh->SetupAttachment(Visual);
			Mesh->SetAbsolute(true, true, true);
			Mesh->SetStaticMesh(Visual->GetStaticMesh());
			// The scaled flash must not retain the opaque frame of a multi-section mirror.
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
			{
				Mesh->SetMaterial(Slot, RicochetMaterial);
			}
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetCastShadow(false);
			Mesh->bDisallowNanite = true;
			Mesh->RegisterComponent();
			return Mesh;
		};
		ImpactFlash = AddVisual();
		OutgoingStreak = AddVisual();
	}
	if (ImpactFlash && OutgoingStreak)
	{
		const FVector Direction = IncomingVelocity.GetSafeNormal2D();
		const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
		const FVector Outgoing = AssistPlayerBank(Hit.Location, Direction.MirrorByVector(Normal));
		const FVector Contact = Hit.ImpactPoint + Normal * 9.0;
		ImpactFlash->SetWorldTransform(FTransform(GetActorRotation(), Contact, FVector(0.72, 0.12, 0.52)));
		OutgoingStreak->SetWorldTransform(FTransform(Outgoing.Rotation(), Contact + Outgoing * 94.0 + FVector(0, 0, 10),
			FVector(1.6, 0.11, 0.11)));
		ImpactFlash->SetVisibility(true);
		OutgoingStreak->SetVisibility(true);
	}
	GetWorldTimerManager().SetTimer(RicochetTimer, this, &ThisClass::HideRicochetFeedback, 0.16f, false);
}

void ARLProjectileMirrorWall::HideRicochetFeedback()
{
	if (ImpactFlash) { ImpactFlash->SetVisibility(false); }
	if (OutgoingStreak) { OutgoingStreak->SetVisibility(false); }
}
