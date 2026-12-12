#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Combat/RLProjectile.h"
#include "Enemies/RLFixedTurret.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLFixedTurretTest, "ReflectionLab.Combat.FixedTurrets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLFixedTurretTest::RunTest(const FString& Parameters)
{
	const auto Settings = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr,
		true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	UClass* WallClass = LoadClass<ARLWallTurret>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLWallTurret.BP_RLWallTurret_C"));
	UClass* FloorClass = LoadClass<ARLFloorTurret>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLFloorTurret.BP_RLFloorTurret_C"));
	auto* Wall = TestNotNull(TEXT("Saved wall turret class"), WallClass)
		? World->SpawnActor<ARLWallTurret>(WallClass, FVector(2000, 0, 0), FRotator(0, 90, 0)) : nullptr;
	auto* Floor = TestNotNull(TEXT("Saved floor turret class"), FloorClass)
		? World->SpawnActor<ARLFloorTurret>(FloorClass) : nullptr;
	auto Advance = [World](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 0.05f);
		}
	};
	auto CollectDirections = [World](const AActor* Turret)
	{
		TArray<FVector> Directions;
		for (TActorIterator<ARLProjectile> Shot(World); Shot; ++Shot)
		{
			if (Shot->IsPoolActive() && Shot->GetOwner() == Turret)
			{
				Directions.Add(Shot->GetActorForwardVector());
			}
		}
		return Directions;
	};
	if (TestNotNull(TEXT("Wall turret"), Wall) && TestNotNull(TEXT("Floor turret"), Floor))
	{
		TestFalse(TEXT("Wall turret is invulnerable"), Wall->CanBeDamaged());
		TestFalse(TEXT("Floor turret is invulnerable"), Floor->CanBeDamaged());
		FTransform Tip;
		TestTrue(TEXT("Wall muzzle available"), Wall->TryGetMuzzleTransform(Tip));
		TestTrue(TEXT("Wall muzzle follows scaled retracted barrel"), FMath::IsNearlyEqual(
			FVector::Dist2D(Tip.GetLocation(), Wall->GetActorLocation()), 29.6, 0.01));
		const auto* Blocker = Wall->FindComponentByClass<UBoxComponent>();
		TestTrue(TEXT("Scaled wall turret blocks pawns only"), Blocker &&
			Blocker->IsQueryCollisionEnabled() && Blocker->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block &&
			Blocker->GetCollisionResponseToChannel(ECC_WorldDynamic) == ECR_Ignore &&
			FMath::IsNearlyEqual(Blocker->GetScaledBoxExtent().Y, 41.2, 0.1));
		Advance(16);
		const TArray<FVector> WallShots = CollectDirections(Wall);
		TestEqual(TEXT("Wall turret fires one shot"), WallShots.Num(), 1);
		if (WallShots.Num() == 1)
		{
			TestTrue(TEXT("Wall shot follows the rotated barrel"), WallShots[0].Equals(FVector::RightVector, 0.01));
		}
		TestEqual(TEXT("Floor turret does not fire during deployment and first shot delay"), CollectDirections(Floor).Num(), 0);
		Advance(10);
		const TArray<FVector> FloorShots = CollectDirections(Floor);
		TestEqual(TEXT("Floor turret fires four shots"), FloorShots.Num(), 4);
		for (const FVector& Expected : {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector})
		{
			TestTrue(TEXT("A shot travels along each floor turret barrel"), FloorShots.ContainsByPredicate(
				[&Expected](const FVector& Actual) { return Actual.Equals(Expected, 0.01); }));
		}
		Wall->SetTurretEnabled(false);
		Floor->SetTurretEnabled(false);
		for (TActorIterator<ARLProjectile> Shot(World); Shot; ++Shot)
		{
			if (Shot->IsPoolActive()) { Shot->ReturnToPool(); }
		}
		Advance(50);
		TestEqual(TEXT("Disabled wall turret does not fire again"), CollectDirections(Wall).Num(), 0);
		TestEqual(TEXT("Disabled floor turret does not fire again"), CollectDirections(Floor).Num(), 0);
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
