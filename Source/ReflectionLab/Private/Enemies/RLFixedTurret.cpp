#include "Enemies/RLFixedTurret.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/SceneComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float BarrelTipDistance = 98.0f;
	constexpr float DeploymentSeconds = 0.45f;

	const FVector BarrelDirections[] = {
		FVector::ForwardVector, FVector::RightVector,
		-FVector::RightVector, -FVector::ForwardVector
	};
}

ARLFixedTurret::ARLFixedTurret()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetCanBeDamaged(false);

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Assembly = CreateDefaultSubobject<USceneComponent>(TEXT("Assembly"));
	Assembly->SetupAttachment(GetRootComponent());
	Mount = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mount"));
	Mount->SetupAttachment(GetRootComponent());
	Mount->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mount->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Panel(
		TEXT("/Game/ReflectionLab/Art/Materials/World/MI_ArenaWall.MI_ArenaWall"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Accent(
		TEXT("/Game/ReflectionLab/Art/Materials/World/M_LabGuideCyan.M_LabGuideCyan"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Warning(
		TEXT("/Game/ReflectionLab/Art/Materials/Projectiles/MI_Projectile_Hostile.MI_Projectile_Hostile"));
	BarrelMaterial = Accent.Object;
	WarningMaterial = Warning.Object;
	Housing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Housing"));
	Housing->SetupAttachment(Assembly);
	Housing->SetStaticMesh(Cube.Object);
	Housing->SetMaterial(0, Panel.Object);
	Housing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Housing->SetCanEverAffectNavigation(false);
	Housing->SetRelativeScale3D(FVector(1.22, 1.22, 0.8));

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(BarrelDirections); ++Index)
	{
		auto* Barrel = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Barrel%d"), Index));
		Barrel->SetupAttachment(Assembly);
		Barrel->SetStaticMesh(Cube.Object);
		Barrel->SetMaterial(0, Accent.Object);
		Barrel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Barrel->SetCanEverAffectNavigation(false);
		Barrel->SetRelativeScale3D(FVector(0.65, 0.2, 0.24));
		Barrels.Add(Barrel);
	}
	static ConstructorHelpers::FClassFinder<ARLProjectile> Shot(
		TEXT("/Game/ReflectionLab/Gameplay/Projectiles/BP_RLProjectile"));
	static ConstructorHelpers::FObjectFinder<URLProjectileDefinitionDataAsset> Normal(
		TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_Normal.DA_Projectile_Normal"));
	ProjectileClass = Shot.Class;
	ProjectileDefinition = Normal.Object;
}

ARLWallTurret::ARLWallTurret()
{
	BodyBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("BodyBlocker"));
	BodyBlocker->SetupAttachment(GetRootComponent());
	BodyBlocker->SetCollisionObjectType(ECC_WorldDynamic);
	BodyBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyBlocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	BodyBlocker->SetGenerateOverlapEvents(false);
	BodyBlocker->SetCanEverAffectNavigation(false);
	BodyBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ARLFixedTurret::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyPresentation();
}

void ARLFixedTurret::ApplyPresentation()
{
	const float Scale = GetFootprintScale();
	// Keep the muzzle on the combat plane and the mounting frame grounded.
	const FVector Footprint(Scale, Scale, 1.0f);
	Mount->SetStaticMesh(MountMesh);
	Mount->SetRelativeScale3D(Footprint);
	if (BodyBlocker)
	{
		BodyBlocker->SetCollisionEnabled(BodyMesh ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
		if (BodyMesh)
		{
			FBox Bounds = BodyMesh->GetBoundingBox().ShiftBy(FVector(0, 0, MuzzleHeight));
			if (MountMesh) { Bounds += MountMesh->GetBoundingBox(); }
			const FRotator Facing = GetBarrelDirection(0).Rotation();
			BodyBlocker->SetBoxExtent(Bounds.GetExtent() * Footprint);
			BodyBlocker->SetRelativeLocationAndRotation(Facing.RotateVector(Bounds.GetCenter() * Footprint), Facing);
		}
	}
	Mount->SetRelativeRotation(GetBarrelDirection(0).Rotation());
	if (BodyMesh)
	{
		Housing->SetStaticMesh(BodyMesh);
		Housing->EmptyOverrideMaterials();
		Housing->SetRelativeScale3D(Footprint);
		Housing->SetRelativeRotation(GetBarrelDirection(0).Rotation());
	}
	Housing->SetRelativeLocation(FVector(0, 0, BodyMesh ? MuzzleHeight : MuzzleHeight - 23.0f));
	for (int32 Index = 0; Index < Barrels.Num(); ++Index)
	{
		auto* Barrel = Barrels[Index].Get();
		const bool bUsed = !BodyMesh && Index < GetBarrelCount();
		Barrel->SetVisibility(bUsed);
		Barrel->SetHiddenInGame(!bUsed);
		if (bUsed)
		{
			const FVector Direction = GetBarrelDirection(Index);
			Barrel->SetRelativeLocation(Direction * 65.0f + FVector(0, 0, MuzzleHeight));
			Barrel->SetRelativeRotation(Direction.Rotation());
		}
	}
}

void ARLFixedTurret::BeginPlay()
{
	Super::BeginPlay();
	ApplyPresentation();
	if (BodyMesh && GetDeploymentDepth() == 0) { Slide = -24.0f; }
	SetIndicator(false, false);
	bEnabledByLevel = bStartsEnabled;
	SetDeploymentHeight(-GetDeploymentDepth());
	if (bShowLaneGuide) { BuildLaneGuide(); }
	RunMode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (RunMode.IsValid())
	{
		RunMode->OnRunStateChanged.AddUniqueDynamic(this, &ThisClass::HandleRunStateChanged);
	}
	RefreshActivation();
}

void ARLFixedTurret::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(FireTimer);
	GetWorldTimerManager().ClearTimer(WarningTimer);
	if (RunMode.IsValid())
	{
		RunMode->OnRunStateChanged.RemoveDynamic(this, &ThisClass::HandleRunStateChanged);
	}
	Super::EndPlay(Reason);
}

void ARLFixedTurret::ConfigureTelegraphedFire(float Interval, float Delay)
{
	SetTurretEnabled(false);
	ShotInterval = FMath::Max(0.3f, Interval);
	FirstShotDelay = FMath::Max(0.0f, Delay);
	BuildLaneGuide();
	SetTurretEnabled(true);
}

void ARLFixedTurret::BuildLaneGuide()
{
	if (!LaneGuide)
	{
		LaneGuide = NewObject<UStaticMeshComponent>(this);
		LaneGuide->SetupAttachment(GetRootComponent());
		LaneGuide->SetStaticMesh(Barrels[0]->GetStaticMesh());
		LaneGuide->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		LaneGuide->SetCanEverAffectNavigation(false);
		LaneGuide->SetCastShadow(false);
		LaneGuide->RegisterComponent();
	}
	const FVector Direction = GetBarrelDirection(0);
	LaneGuide->SetRelativeLocation(Direction * (320.0f - BarrelTipDistance * (1.0f - GetFootprintScale())) + FVector(0, 0, 2.5f));
	LaneGuide->SetRelativeRotation(Direction.Rotation());
	LaneGuide->SetRelativeScale3D(FVector(4.4f, 0.10f, 0.02f));
	LaneGuide->SetMaterial(0, BarrelMaterial);
	LaneGuide->SetVisibility(bFiringAllowed);
}

void ARLFixedTurret::SetTurretEnabled(bool bEnabled)
{
	bEnabledByLevel = bEnabled;
	if (HasActorBegunPlay()) { RefreshActivation(); }
}

void ARLFixedTurret::HandleRunStateChanged(ERLRunState NewState, int32 RoundIndex)
{
	RefreshActivation();
}

void ARLFixedTurret::RefreshActivation()
{
	const bool bCombat = !RunMode.IsValid() ||
		(RunMode->GetRunState() == ERLRunState::PlayingRound && !RunMode->IsCurrentRoundTutorial());
	const bool bShouldFire = bEnabledByLevel && bCombat;
	if (bFiringAllowed == bShouldFire) { return; }

	bFiringAllowed = bShouldFire;
	GetWorldTimerManager().ClearTimer(FireTimer);
	GetWorldTimerManager().ClearTimer(WarningTimer);
	ClearWarning();
	if (LaneGuide) { LaneGuide->SetVisibility(bFiringAllowed); }
	const float Depth = GetDeploymentDepth();
	if (Depth > 0.0f) { SetActorTickEnabled(true); }
	if (bFiringAllowed)
	{
		const float TimeToRise = Depth > 0.0f ? (-DeploymentHeight / Depth) * DeploymentSeconds : 0.0f;
		const float FirstFire = FMath::Max(0.01f, FirstShotDelay + TimeToRise);
		GetWorldTimerManager().SetTimer(FireTimer, this, &ThisClass::FireVolley,
			FMath::Max(0.1f, ShotInterval), true, FirstFire);
		if (LaneGuide || BodyMesh)
		{
			GetWorldTimerManager().SetTimer(WarningTimer, this, &ThisClass::WarnBeforeVolley,
				ShotInterval, true, FMath::Max(0.001f, FirstFire - FMath::Min(0.2f, ShotInterval * 0.8f)));
		}
	}
}

void ARLFixedTurret::SetDeploymentHeight(float Height)
{
	DeploymentHeight = Height;
	Assembly->SetRelativeLocation(GetBarrelDirection(0) * (Slide * GetFootprintScale()) + FVector(0, 0, Height));
}

void ARLFixedTurret::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Depth = GetDeploymentDepth();
	const float TargetHeight = bFiringAllowed ? 0.0f : -Depth;
	const float TargetSlide = BodyMesh && Depth == 0 && !bFiringAllowed && !bFlashing ? -24.0f : 0.0f;
	Slide = FMath::FInterpConstantTo(Slide, TargetSlide, DeltaSeconds, 160.0f);
	if (bFlashing)
	{
		FlashAge += DeltaSeconds;
		Housing->SetCustomPrimitiveDataFloat(0, 2.5f + 2.0f * FMath::Cos(FlashAge * 20.0f * PI));
	}
	SetDeploymentHeight(FMath::FInterpConstantTo(DeploymentHeight, TargetHeight, DeltaSeconds, Depth / DeploymentSeconds));
	if (DeploymentHeight == TargetHeight && Slide == TargetSlide && !bFlashing) { SetActorTickEnabled(false); }
}

void ARLFixedTurret::FireVolley()
{
	ClearWarning();
	if (bFiringAllowed) { SpawnVolley(ProjectileDefinition, bUseProjectileBehavior); }
}

bool ARLFixedTurret::FireManualVolley(URLProjectileDefinitionDataAsset* Definition, float LaunchSpeed)
{
	SetManualWarning(false);
	return !bEnabledByLevel && RunMode.IsValid() &&
		RunMode->GetRunState() == ERLRunState::PlayingRound && SpawnVolley(Definition, true, LaunchSpeed);
}

bool ARLFixedTurret::TryGetMuzzleTransform(FTransform& OutTransform, int32 BarrelIndex) const
{
	if (BarrelIndex < 0 || BarrelIndex >= GetBarrelCount()) { return false; }
	const FVector LocalDirection = GetBarrelDirection(BarrelIndex);
	const FVector Direction = GetActorTransform().TransformVectorNoScale(LocalDirection).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return false; }
	const FVector Location = GetActorTransform().TransformPosition(
		LocalDirection * ((BarrelTipDistance + Slide) * GetFootprintScale()) + FVector(0, 0, MuzzleHeight));
	OutTransform = FTransform(Direction.Rotation(), Location);
	return true;
}

bool ARLFixedTurret::SpawnVolley(URLProjectileDefinitionDataAsset* Definition, bool bConfigureBehavior, float LaunchSpeed)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (DeploymentHeight < -KINDA_SMALL_NUMBER || !Pool || !ProjectileClass || !Definition)
	{
		return false;
	}

	bool bFired = false;
	for (int32 Index = 0; Index < GetBarrelCount(); ++Index)
	{
		FTransform Muzzle;
		if (!TryGetMuzzleTransform(Muzzle, Index)) { continue; }
		if (ARLProjectile* Shot = Pool->AcquireProjectile(ProjectileClass, Muzzle, this, nullptr))
		{
			Shot->InitializeFromDefinition(Definition, nullptr, bConfigureBehavior);
			if (LaunchSpeed > 0) { Shot->SetProjectileSpeed(LaunchSpeed, Muzzle.GetRotation().GetForwardVector()); }
			bFired = true;
		}
	}
	if (bFired && Definition->LaunchSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Definition->LaunchSound, GetActorLocation(),
			Definition->LaunchSoundVolume, Definition->LaunchSoundPitch);
	}
	return bFired;
}

void ARLFixedTurret::WarnBeforeVolley()
{
	if (bFiringAllowed && BodyMesh) { SetIndicator(true, true); }
	else if (bFiringAllowed && WarningMaterial)
	{
		Barrels[0]->SetMaterial(0, WarningMaterial);
	}
}

void ARLFixedTurret::ClearWarning()
{
	if (BodyMesh) { SetIndicator(bFiringAllowed, false); }
	else if (LaneGuide) { Barrels[0]->SetMaterial(0, BarrelMaterial); }
}

void ARLFixedTurret::SetManualWarning(bool bWarning)
{
	if (!bFiringAllowed && bWarning != bFlashing) { SetIndicator(bWarning, bWarning); }
}

void ARLFixedTurret::SetIndicator(bool bOn, bool bFlash)
{
	if (!BodyMesh) { return; }
	bFlashing = bFlash;
	FlashAge = 0.0f;
	Housing->SetCustomPrimitiveDataFloat(0, bFlash ? 4.5f : (bOn ? 1.0f : 0.0f));
	SetActorTickEnabled(true);
}

FVector ARLWallTurret::GetBarrelDirection(int32 Index) const
{
	const int32 DirectionIndex = static_cast<int32>(FireDirection);
	return BarrelDirections[FMath::Clamp(DirectionIndex, 0, static_cast<int32>(UE_ARRAY_COUNT(BarrelDirections)) - 1)];
}

FVector ARLFloorTurret::GetBarrelDirection(int32 Index) const
{
	return BarrelDirections[Index];
}
