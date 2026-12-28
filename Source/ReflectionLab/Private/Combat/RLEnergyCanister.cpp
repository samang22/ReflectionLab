#include "Combat/RLEnergyCanister.h"

#include "Combat/RLExplosionVisual.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Framework/RLPlaytest.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ARLEnergyCanister::ARLEnergyCanister()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetActorHiddenInGame(true);

	Sensor = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Sensor"));
	Sensor->SetupAttachment(GetRootComponent());
	Sensor->InitCapsuleSize(60.f, 70.f);
	Sensor->SetRelativeLocation(FVector(0, 0, 70));
	// Reuse the bomb's static-object blast query, but allow hostile and normal shots through.
	Sensor->SetCollisionObjectType(ECC_WorldStatic);
	Sensor->SetCollisionResponseToAllChannels(ECR_Ignore);
	Sensor->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	Sensor->SetGenerateOverlapEvents(true);
	Sensor->SetCanEverAffectNavigation(false);
	Sensor->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Housing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Housing"));
	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
	for (auto* Part : {Housing.Get(), Core.Get()})
	{
		Part->SetupAttachment(GetRootComponent());
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetReceivesDecals(false);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	HousingMesh = Cylinder.Object;
	Core->SetStaticMesh(Sphere.Object);
	Core->SetRelativeLocation(FVector(0, 0, 95));
	Core->SetRelativeScale3D(FVector(.85, .85, .9));
	Core->SetCastShadow(false);
	Core->bDisallowNanite = true;
}

void ARLEnergyCanister::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Housing->SetStaticMesh(HousingMesh);
	if (HousingMesh)
	{
		const FBox Bounds = HousingMesh->GetBoundingBox();
		const FVector Size = Bounds.GetSize().ComponentMax(FVector::OneVector);
		const FVector Scale = FVector(120, 120, 85) / Size;
		Housing->SetRelativeScale3D(Scale);
		Housing->SetRelativeLocation(FVector(0, 0, 42.5) - Bounds.GetCenter() * Scale);
	}
	Core->SetMaterial(0, EnergyMaterial);
}

void ARLEnergyCanister::SetChargeColor(bool bPrimed)
{
	if (!ChargeMaterial && EnergyMaterial) { ChargeMaterial = Core->CreateDynamicMaterialInstance(0, EnergyMaterial); }
	if (!ChargeMaterial) { return; }
	ChargeMaterial->SetVectorParameterValue(TEXT("ProjectileColor"),
		bPrimed ? FLinearColor(.08f, .85f, 1.f) : FLinearColor(1.f, .27f, .025f));
	ChargeMaterial->SetScalarParameterValue(TEXT("EmissiveIntensity"), bPrimed ? 14.f : 3.f);
}

void ARLEnergyCanister::SetEncounterActive(bool bActive)
{
	GetWorldTimerManager().ClearTimer(Fuse);
	if (Burst.IsValid()) { Burst->Destroy(); }
	Burst.Reset();
	bArmed = bActive;
	SetActorHiddenInGame(!bActive);
	if (bActive) { SetChargeColor(false); }
	Sensor->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ARLEnergyCanister::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(Fuse);
	Super::EndPlay(Reason);
}

bool ARLEnergyCanister::Prime()
{
	if (!bArmed) { return false; }
	// Reserve this node before scheduling so cycles and simultaneous blasts cannot retrigger it.
	bArmed = false;
	Sensor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetChargeColor(true);
	GetWorldTimerManager().SetTimer(Fuse, this, &ThisClass::Discharge, FMath::Max(.01f, FuseSeconds), false);
	return true;
}

void ARLEnergyCanister::Discharge()
{
	SetActorHiddenInGame(true);
	auto* World = GetWorld();
	const auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
	const auto* Chamber = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (Mode && (!Chamber || Mode->GetChamberBoss() || Mode->GetRunState() != ERLRunState::PlayingRound ||
		Mode->GetCurrentRoundNumber() != 1)) { return; }

	const FVector Center = Sensor->GetComponentLocation();
	FCollisionObjectQueryParams Types(ECC_WorldStatic);
	Types.AddObjectTypesToQuery(ECC_Pawn);
	TArray<FOverlapResult> Hits;
	World->OverlapMultiByObjectType(Hits, Center, FQuat::Identity, Types,
		FCollisionShape::MakeSphere(FMath::Max(ChainRadius, ShieldRadius)));
	int32 Broken = 0;
	for (const FOverlapResult& Hit : Hits)
	{
		if (auto* Next = Cast<ARLEnergyCanister>(Hit.GetActor()))
		{
			if (Next->GetLevel() == GetLevel() &&
				FVector::DistSquared2D(Next->GetActorLocation(), Center) <= FMath::Square(ChainRadius))
			{
				Next->Prime();
			}
			continue;
		}
		auto* Enemy = Cast<ARLEnemyCharacter>(Hit.GetActor());
		if (!Enemy || !Enemy->IsPoolActive() || Enemy->IsSpawning() || !Enemy->IsShieldEmitterActive()) { continue; }
		// Pooled enemies do not necessarily live in the streamed level containing this cell.
		if (Chamber && !Chamber->GetApproachEnemies().ContainsByPredicate(
			[Enemy](const auto& Member) { return Member.Get() == Enemy; })) { continue; }
		const FVector Offset = Enemy->GetActorLocation() - Center;
		if (Offset.SizeSquared2D() > FMath::Square(ShieldRadius)) { continue; }
		if (auto* Shield = Enemy->FindComponentByClass<URLEnemyShieldComponent>(); Shield && !Shield->IsSupportProtected())
		{
			Shield->BreakBarrier(Offset);
			++Broken;
		}
	}
	FRLPlaytest::Event(this, TEXT("canister_discharge"), Broken);
	if (GetNetMode() == NM_DedicatedServer) { return; }
	if (DischargeSound) { UGameplayStatics::PlaySoundAtLocation(this, DischargeSound, Center, .45f, 1.15f); }
	if (auto* Effect = World->SpawnActor<ARLExplosionVisual>(GetActorLocation(), FRotator::ZeroRotator))
	{
		Burst = Effect;
		Effect->ConfigureOverloadPulse();
		Effect->Initialize(Core->GetStaticMesh(), ChargeMaterial, FVector(.14, .045, .045),
			ShieldRadius, FLinearColor(.08f, .85f, 1.f));
	}
}
