#include "Framework/RLChamberExitComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

URLChamberExitComponent::URLChamberExitComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void URLChamberExitComponent::OpenExit(const FVector& Center, const FVector2D& Offset, float Width,
	const FVector& DirectionOverride, bool bBuildMarker)
{
	CloseExit();
	ExitLocation = Center + FVector(Offset.X, Offset.Y, 0);
	ExitDirection = DirectionOverride.IsNearlyZero()
		? FVector(Offset.X, Offset.Y, 0).GetSafeNormal2D() : DirectionOverride.GetSafeNormal2D();
	if (ExitDirection.IsNearlyZero()) { ExitDirection = FVector::ForwardVector; }
	HalfWidth = FMath::Max(100.0f, Width);
	TrackedPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (TrackedPawn.IsValid()) { PreviousPlayerLocation = TrackedPawn->GetActorLocation(); }
	if (bBuildMarker) { BuildVisual(); }
	bOpen = true;
	SetComponentTickEnabled(true);
}

void URLChamberExitComponent::CloseExit()
{
	bOpen = false;
	SetComponentTickEnabled(false);
	TrackedPawn.Reset();
	if (IsValid(Visual)) { Visual->Destroy(); }
	Visual = nullptr;
}

void URLChamberExitComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CloseExit();
	Super::EndPlay(Reason);
}

void URLChamberExitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function)
{
	Super::TickComponent(DeltaTime, TickType, Function);
	if (!bOpen) { return; }
	APawn* Subject = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Subject) { return; }
	const FVector Current = Subject->GetActorLocation();
	if (TrackedPawn.Get() != Subject)
	{
		TrackedPawn = Subject;
		PreviousPlayerLocation = Current;
		return;
	}
	const float Before = FVector::DotProduct(PreviousPlayerLocation - ExitLocation, ExitDirection);
	const float After = FVector::DotProduct(Current - ExitLocation, ExitDirection);
	// Swept plane crossing also catches a roll that traverses the gate in one frame.
	if (Before < 0 && After >= 0)
	{
		const FVector Crossing = FMath::Lerp(PreviousPlayerLocation, Current, -Before / (After - Before));
		const FVector Side(-ExitDirection.Y, ExitDirection.X, 0);
		if (FMath::Abs(FVector::DotProduct(Crossing - ExitLocation, Side)) <= HalfWidth)
		{
			CloseExit(); // Consume before broadcasting: never advance twice.
			OnExitReached.Broadcast();
			return;
		}
	}
	PreviousPlayerLocation = Current;
}

void URLChamberExitComponent::BuildVisual()
{
	if (!GetWorld()) { return; }
	Visual = GetWorld()->SpawnActor<AActor>();
	if (!Visual) { return; }
	Visual->SetOwner(GetOwner());
	USceneComponent* Root = NewObject<USceneComponent>(Visual);
	Visual->AddInstanceComponent(Root);
	Visual->SetRootComponent(Root);
	Root->RegisterComponent();
	Visual->SetActorLocationAndRotation(ExitLocation, ExitDirection.Rotation());
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Accent = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/ReflectionLab/Art/Materials/World/M_LabGuideCyan.M_LabGuideCyan"));
	auto AddBox = [&](const FVector& Location, const FVector& Size)
	{
		auto* Mesh = NewObject<UStaticMeshComponent>(Visual);
		Visual->AddInstanceComponent(Mesh);
		Mesh->SetupAttachment(Root);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetRelativeLocation(Location);
		Mesh->SetRelativeScale3D(Size / 100);
		if (Accent) { Mesh->SetMaterial(0, Accent); }
		Mesh->RegisterComponent();
	};
	AddBox(FVector(0, 0, 3), FVector(24, HalfWidth * 2, 6));
	for (float Sign : {-1.0f, 1.0f})
	{
		AddBox(FVector(0, Sign * (HalfWidth + 16), 95), FVector(24, 24, 190));
		AddBox(FVector(-180, Sign * HalfWidth, 3), FVector(360, 10, 6));
	}
	// A floor arrow points outwards through the gate.
	AddBox(FVector(-170, 0, 4), FVector(140, 12, 6));
	AddBox(FVector(-110, 0, 4), FVector(12, 80, 6));
	auto* Label = NewObject<UTextRenderComponent>(Visual);
	Visual->AddInstanceComponent(Label);
	Label->SetupAttachment(Root);
	Label->SetRelativeLocation(FVector(-310, 0, 6));
	Label->SetRelativeRotation(FRotator(90, 180, 0));
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetText(FText::FromString(TEXT("NEXT CHAMBER  >")));
	Label->SetTextRenderColor(FColor(80, 220, 235));
	Label->SetWorldSize(35);
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->RegisterComponent();
}
