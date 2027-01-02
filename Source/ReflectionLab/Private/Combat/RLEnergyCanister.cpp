#include "Combat/RLEnergyCanister.h"
#include "Components/InstancedStaticMeshComponent.h"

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
		bPrimed ? FLinearColor(.08f, .85f, 1.f) :
		(IsSupply() && !bEmergency ? FLinearColor(1.f, .74f, .09f) : FLinearColor(1.f, .22f, .025f)));
	ChargeMaterial->SetScalarParameterValue(TEXT("EmissiveIntensity"), bPrimed ? 14.f : bEmergency ? 6.f : 3.f);
}

void ARLEnergyCanister::SetEncounterActive(bool bActive)
{
	GetWorldTimerManager().ClearTimer(Fuse);
	GetWorldTimerManager().ClearTimer(SupplyTimer);
	GetWorldTimerManager().ClearTimer(TransferTimer);
	ExposedUntil = 0.;
	bEmergency = false;
	if (Links) { Links->ClearInstances(); }
	if (bActive && IsSupply())
	{
		if (!Links && EnergyMaterial)
		{
			Links = NewObject<UInstancedStaticMeshComponent>(this);
			Links->SetupAttachment(GetRootComponent());
			Links->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Links->SetCanEverAffectNavigation(false);
			Links->SetCastShadow(false);
			Links->SetStaticMesh(Core->GetStaticMesh());
			Links->RegisterComponent();
			if (auto* Mat = Links->CreateDynamicMaterialInstance(0, EnergyMaterial))
			{
				Mat->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(.8f,.52f,.06f));
				Mat->SetScalarParameterValue(TEXT("EmissiveIntensity"), 1.1f);
			}
		}
		GetWorldTimerManager().SetTimer(SupplyTimer, this, &ThisClass::SupplyPulse, .25f, true);
	}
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
	GetWorldTimerManager().ClearTimer(SupplyTimer);
	GetWorldTimerManager().ClearTimer(TransferTimer);
	Super::EndPlay(Reason);
}

bool ARLEnergyCanister::CanReflectIntoSupply() const
{
	return bArmed && IsSupply() && ExposedUntil > GetWorld()->GetTimeSeconds();
}

bool ARLEnergyCanister::ReceiveBeam()
{
	if (!IsSupply() || !bArmed) { return false; }
	if (CanReflectIntoSupply()) { return Prime(); }
	ExposeSupply();
	return true;
}

void ARLEnergyCanister::ExposeSupply()
{
	if (!bArmed || !IsSupply()) { return; }
	ExposedUntil = GetWorld()->GetTimeSeconds() + 6.;
	if (Links) { Links->ClearInstances(); }
	UE_LOG(LogTemp, Display, TEXT("R05 unstable %s"), *GetName());
	SetChargeColor(true);
}

void ARLEnergyCanister::EnterEmergency()
{
	if (!bArmed || bEmergency) { return; }
	bEmergency = true;
	const auto* Mode = GetWorld()->GetAuthGameMode();
	const auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (Room && Links)
	{
		for (const auto& Weak : Room->GetGridCells())
		{
			const auto* Other = Weak.Get();
			if (Other && !Other->IsArmed() && Other->ActorHasTag(TEXT("RL.North")) != ActorHasTag(TEXT("RL.North")) &&
				FMath::Abs(Other->GetActorLocation().X - GetActorLocation().X) < 100.f)
			{
				TransferFrom = Other->GetActorLocation();
				TransferAt = GetWorld()->GetTimeSeconds();
				GetWorldTimerManager().SetTimer(TransferTimer, this, &ThisClass::TransferPulse, .033f, true);
				break;
			}
		}
	}
	if (!CanReflectIntoSupply()) { SetChargeColor(false); }
}

void ARLEnergyCanister::TransferPulse()
{
	const float T = (GetWorld()->GetTimeSeconds() - TransferAt) / .75f;
	Links->ClearInstances();
	if (!bArmed || T >= 1.f) { GetWorldTimerManager().ClearTimer(TransferTimer); return; }
	const FVector End = GetActorLocation();
	for (int32 I = 0; I < 5; ++I)
	{
		const FVector Point = FMath::Lerp(TransferFrom, End, FMath::Max(0.f, T - I*.027f)) + FVector(0,0,65);
		Links->AddInstance(FTransform(FQuat::Identity, Point, FVector(.3f - I*.05f)), true);
	}
}

void ARLEnergyCanister::SupplyPulse()
{
	if (!bArmed) { return; }
	if (Links) { Links->ClearInstances(); }
	if (ExposedUntil > 0.)
	{
		if (CanReflectIntoSupply())
		{
			if (ChargeMaterial) { ChargeMaterial->SetScalarParameterValue(TEXT("EmissiveIntensity"), 9.f + 6.f * FMath::Sin(GetWorld()->GetTimeSeconds()*16.)); }
			return;
		}
		ExposedUntil = 0.;
		SetChargeColor(false);
	}
	auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (!Room) { return; }
	for (const auto& Weak : Room->GetApproachEnemies())
	{
		auto* Unit = Weak.Get();
		if (!Unit || !Unit->IsPoolActive() || Unit->IsSpawning()) { continue; }
		auto* Shield = Unit->FindComponentByClass<URLEnemyShieldComponent>();
		const bool bRobot = Shield->IsGridRobot();
		if (FVector::DistSquared2D(GetActorLocation(), Unit->GetActorLocation()) <= FMath::Square(bRobot ? 1100.f : ShieldRadius))
		{
			if (bEmergency && bRobot) { Shield->EmergencyBoost(); }
			Shield->ReceiveSupply();
			if (Links && !GetWorldTimerManager().IsTimerActive(TransferTimer) && (bRobot || Unit->IsShieldEmitterActive()))
			{
				const FVector Start = GetActorLocation() + FVector(0,0,12);
				const FVector Delta = (Unit->GetActorLocation() - Start).GetSafeNormal2D() *
					FVector::Dist2D(Unit->GetActorLocation(), Start);
				Links->AddInstance(FTransform(Delta.Rotation(), Start + Delta * .5f,
					FVector(Delta.Size() / 100.f, bRobot ? .09f : .036f, .036f)), true);
			}
		}
	}
}

bool ARLEnergyCanister::Prime()
{
	if (!bArmed) { return false; }
	// Reserve this node before scheduling so cycles and simultaneous blasts cannot retrigger it.
	bArmed = false;
	if (Links) { Links->ClearInstances(); }
	GetWorldTimerManager().ClearTimer(SupplyTimer);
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
		(!IsSupply() && Mode->GetCurrentRoundNumber() != 1))) { return; }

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
				if (IsSupply())
				{
					if (!Chamber || !Chamber->UsesSplitGrid() ||
						ActorHasTag(TEXT("RL.North")) == Next->ActorHasTag(TEXT("RL.North")))
					{
						Next->ExposeSupply();
					}
				}
				else if (!Next->IsSupply()) { Next->Prime(); }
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
			if (IsSupply()) { Shield->DisruptSupply(Offset); }
			else { Shield->BreakBarrier(Offset); }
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
