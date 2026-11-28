#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Framework/RLArenaExperimentComponent.h"
#include "Framework/RLBallisticsExperimentComponent.h"
#include "Framework/RLMirrorArenaComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/RLFixedTurret.h"
#include "Combat/RLAccelerationBarrier.h"
#include "Combat/RLBreakableWall.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectileFieldResponseComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Data/RLArenaExperimentDataAsset.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/Components/RLHealthComponent.h"

namespace
{
	struct FRevisionWorld
	{
		UWorld* World = nullptr;
		FRevisionWorld()
		{
			const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
				.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
			if (!World) { return; }
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
			World->SetGameMode(URL); World->InitializeActorsForPlay(URL); World->BeginPlay();
		}
		~FRevisionWorld() { if (World) { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); } }
	};

	URLArenaExperimentDataAsset* LoadExperiment(const TCHAR* Name)
	{
		return LoadObject<URLArenaExperimentDataAsset>(nullptr, *FString::Printf(TEXT("/Game/ReflectionLab/Data/Experiments/%s.%s"), Name, Name));
	}

	TSet<FIntPoint> WalkableCells(UWorld* World, float Radius)
	{
		TSet<FIntPoint> Visited;
		TArray<FIntPoint> Queue;
		Queue.Add(FIntPoint::ZeroValue); Visited.Add(FIntPoint::ZeroValue);
		const FIntPoint Steps[] = {FIntPoint(1,0), FIntPoint(-1,0), FIntPoint(0,1), FIntPoint(0,-1)};
		for (int32 Index = 0; Index < Queue.Num(); ++Index)
		{
			for (const FIntPoint& Step : Steps)
			{
				const FIntPoint Next = Queue[Index] + Step;
				if (FMath::Abs(Next.X) > 17 || FMath::Abs(Next.Y) > 17 || Visited.Contains(Next)) { continue; }
				FHitResult Hit;
				const FVector Start(Queue[Index].X*100, Queue[Index].Y*100, 130);
				const FVector End(Next.X*100, Next.Y*100, 130);
				if (!World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, 130)))
				{ Visited.Add(Next); Queue.Add(Next); }
			}
		}
		return Visited;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLAccelerationBarrierTest, "ReflectionLab.Experiments.AccelerationBarrier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLAccelerationBarrierTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context; UWorld* World = Context.World;
	if (!TestNotNull(TEXT("World"), World)) { return false; }
	auto* Authored = LoadExperiment(TEXT("DA_AccelerationField"));
	if (!TestNotNull(TEXT("Authored acceleration settings"), Authored)) { return false; }
	auto* Data = DuplicateObject<URLArenaExperimentDataAsset>(Authored, World);
	TestTrue(TEXT("Return filters enabled in real asset"), Data->Acceleration.bEnableReturnBarriers);
	auto* Owner = World->SpawnActor<AActor>();
	auto* Field = NewObject<URLBallisticsExperimentComponent>(Owner); Field->RegisterComponent();
	if (!TestTrue(TEXT("Configure filters"), Field->Configure(Data))) { return false; }
	int32 FilterCount = 0;
	for (TActorIterator<ARLAccelerationBarrier> It(World); It; ++It) { ++FilterCount; }
	TestEqual(TEXT("Two filters"), FilterCount, 2);
	FHitResult PawnHit;
	TestTrue(TEXT("Player cannot walk through filter"), World->LineTraceSingleByChannel(PawnHit, FVector(0,0,100), FVector(1400,0,100), ECC_Pawn));
	for (int32 Index = 0; Index < 16; ++Index)
	{
		FTransform Spawn;
		TestTrue(TEXT("Enemy spawn behind filter is free"), Field->FindBarrierSpawn(Index, 16, Spawn));
		TestTrue(TEXT("Enemy remains outside filter"), FMath::Abs(Spawn.GetLocation().X) > 1000);
	}
	auto* Shots = World->GetSubsystem<URLProjectilePoolSubsystem>();
	auto* Definition = NewObject<URLProjectileDefinitionDataAsset>(); Definition->ProjectileSpeed = 1000;
	auto* Reflector = World->SpawnActor<ACharacter>(FVector(0,500,96), FRotator::ZeroRotator);
	auto Fire = [&](const FVector& Position, const FVector& Direction, bool bReflected)
	{
		auto* Shot = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(Direction.Rotation(), Position), Owner, nullptr);
		Shot->InitializeFromDefinition(Definition, nullptr);
		if (bReflected)
		{
			FRLProjectileReflectionParams Params; Params.SpeedMultiplier = 1;
			Shot->Reflect(Reflector, Reflector, Direction, Params);
		}
		return Shot;
	};
	auto* Shot = Fire(FVector(1400,0,80), -FVector::ForwardVector, false);
	Shot->FindComponentByClass<UProjectileMovementComponent>()->TickComponent(0.6f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Hostile shot enters through filter"), Shot->IsPoolActive() && !Shot->IsFadingOut() && Shot->GetActorLocation().X < 950);
	Shots->ReleaseProjectile(Shot);
	Shot = Fire(FVector(0,1600,80), FVector::ForwardVector, true);
	Shot->GetFieldResponse()->SetSpeedMultiplier(2); // Speed alone must never qualify.
	Shot->FindComponentByClass<UProjectileMovementComponent>()->TickComponent(0.8f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Fast but uncharged return is absorbed"), Shot->IsFadingOut() || !Shot->IsPoolActive());
	Shots->ReleaseProjectile(Shot);
	Shot = Fire(FVector(0,0,80), FVector::ForwardVector, true);
	// One large sweep crosses the field and filter before the post-physics experiment tick.
	Shot->FindComponentByClass<UProjectileMovementComponent>()->TickComponent(1.4f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Swept accelerated return passes filter"), Shot->IsPoolActive() && !Shot->IsFadingOut() && Shot->GetActorLocation().X > 1000);
	TestTrue(TEXT("Actual field crossing grants charge"), Shot->GetFieldResponse()->HasAccelerationCharge());
	Shots->ReleaseProjectile(Shot);
	for (const auto& Center : Data->FieldLayout.FieldCenters)
	{
		const FVector Direction = Center.X < 0 ? -FVector::ForwardVector : FVector::ForwardVector;
		Shot = Fire(FVector(0,Center.Y,80), Direction, true);
		Shot->FindComponentByClass<UProjectileMovementComponent>()->TickComponent(1.4f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Every authored field has a usable return route through its filter"),
			Shot->IsPoolActive() && !Shot->IsFadingOut() && FMath::Abs(Shot->GetActorLocation().X)>1000 && Shot->GetFieldResponse()->HasAccelerationCharge());
		Shots->ReleaseProjectile(Shot);
	}
	Shot = Fire(FVector(0,1600,80), FVector::ForwardVector, true);
	TestFalse(TEXT("Pooled charge does not leak"), Shot->GetFieldResponse()->HasAccelerationCharge());
	Shots->ReleaseProjectile(Shot);
	Field->ResetExperiment();
	Data->FieldLayout.FieldCenters = {FVector2D(1300,0)}; // Beyond the filter, not a valid prerequisite.
	TestTrue(TEXT("Reconfigure field beyond filter"), Field->Configure(Data));
	Shot = Fire(FVector(0,0,80), FVector::ForwardVector, true);
	Shot->FindComponentByClass<UProjectileMovementComponent>()->TickComponent(1.4f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("A future field beyond the contact cannot qualify"), Shot->IsFadingOut() || !Shot->IsPoolActive());
	Shots->ReleaseProjectile(Shot);
	Field->ResetExperiment();
	int32 Remaining = 0;
	for (TActorIterator<ARLAccelerationBarrier> It(World); It; ++It) { ++Remaining; }
	TestEqual(TEXT("Cleanup removes filters"), Remaining, 0);
	// The wave-level entry must not teleport the player or rebuild filters again.
	auto* Player = World->SpawnActor<ACharacter>(FVector(0,200,96), FRotator::ZeroRotator);
	auto* Controller = World->SpawnActor<APlayerController>(); Controller->Possess(Player);
	auto* Experiment = NewObject<URLArenaExperimentComponent>(Owner); Experiment->RegisterComponent();
	Experiment->Configure(Data);
	Player->SetActorLocation(FVector(100,200,96));
	Experiment->Configure(Data);
	TestTrue(TEXT("Next acceleration wave preserves player position"), Player->GetActorLocation().Equals(FVector(100,200,96)));
	Experiment->ResetExperiment();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLCrossfireMazeTest, "ReflectionLab.Experiments.CrossfireMaze",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLCrossfireMazeTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context; UWorld* World = Context.World;
	if (!TestNotNull(TEXT("World"), World)) { return false; }
	auto* Authored = LoadExperiment(TEXT("DA_CrossfireExperiment"));
	if (!TestNotNull(TEXT("Authored maze settings"), Authored)) { return false; }
	auto* Data = DuplicateObject<URLArenaExperimentDataAsset>(Authored, World);
	Data->Crossfire.TurretLayout.bEnabled = false;
	TestTrue(TEXT("Authored alternating lanes enabled"), Data->Crossfire.bAlternatingFiringLanes);
	TestEqual(TEXT("Four fixed walls and two gates"), Data->Crossfire.MazeWalls.Num(), 6);
	auto* Owner = World->SpawnActor<AActor>();
	auto* Maze = NewObject<URLArenaExperimentComponent>(Owner); Maze->RegisterComponent(); Maze->Configure(Data);
	if (!TestTrue(TEXT("Maze configured"), Maze->HasActiveExperiment())) { return false; }
	for (int32 Phase = 0; Phase < 2; ++Phase)
	{
		Maze->AdvanceExperiment(Phase == 0 ? Data->Crossfire.WarningDuration + Data->Crossfire.ShutterMoveDuration + 0.1f : Data->Crossfire.PhaseDuration);
		int32 Closed = 0;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			if (It->GetStaticMeshComponent()->GetCollisionEnabled() != ECollisionEnabled::NoCollision) { ++Closed; }
		}
		TestEqual(TEXT("Four fixed walls and one closed gate"), Closed, 5);
		const auto Reachable = WalkableCells(World, 130); // A 260cm corridor envelope, not just one capsule.
		TestTrue(TEXT("Wide central route remains between both lanes"),
			Reachable.Contains(FIntPoint(0,-17)) && Reachable.Contains(FIntPoint(0,17)));
		const FIntPoint OpenBank = Phase == 0 ? FIntPoint(14,7) : FIntPoint(-14,-7);
		const FIntPoint ClosedBank = Phase == 0 ? FIntPoint(-14,-7) : FIntPoint(14,7);
		TestTrue(TEXT("A 260cm route reaches the open enemy bank"), Reachable.Contains(OpenBank));
		TestFalse(TEXT("Closed bank cannot be reached through its cover"), Reachable.Contains(ClosedBank));

		for (int32 Index = 0; Index < 16; ++Index)
		{
			FTransform Spawn;
			TestTrue(TEXT("Maze keeps enemy spawns free"), Maze->FindTeamSpawn(Index, 16, Spawn));
			const FVector Start(Spawn.GetLocation().X, Spawn.GetLocation().Y, 80);
			const FVector Lane(0, Index % 2 == 0 ? -Data->Crossfire.LaneCenterOffset : Data->Crossfire.LaneCenterOffset, 80);
			FHitResult Trace;
			TestTrue(TEXT("Standing at center no longer exposes either enemy bank"),
				World->LineTraceSingleByChannel(Trace, Start, FVector(0,0,80), ECC_Visibility));
			const bool bBlocked = World->LineTraceSingleByChannel(Trace, Start, Lane, ECC_Visibility);
			TestEqual(TEXT("Moving to the open lane exposes its bank only"), bBlocked, Index % 2 == Phase);

		}
	}
	Maze->AdvanceExperiment(Data->Crossfire.PhaseDuration); // Group 0 closes again.
	const auto& Panel = *Data->Crossfire.MazeWalls.FindByPredicate([](const FRLCrossfireMazeWall& Wall)
	{ return !Wall.bAlwaysClosed && Wall.PhaseGroup == 0; });
	auto* Shots = World->GetSubsystem<URLProjectilePoolSubsystem>();
	auto* Definition = NewObject<URLProjectileDefinitionDataAsset>(); Definition->ProjectileSpeed = 1000;
	const FVector Launch(Panel.Center.X-150, Panel.Center.Y, 80);
	auto* Bullet = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(Launch), Owner, nullptr);
	Bullet->InitializeFromDefinition(Definition, nullptr);
	Bullet->FindComponentByClass<UProjectileMovementComponent>()->TickComponent(0.3f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Actual projectile stops at closed maze panel"), Bullet->IsFadingOut() || !Bullet->IsPoolActive());
	Shots->ReleaseProjectile(Bullet);
	Maze->AdvanceExperiment(Data->Crossfire.PhaseDuration);
	Bullet = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(Launch), Owner, nullptr);
	Bullet->InitializeFromDefinition(Definition, nullptr);
	Bullet->FindComponentByClass<UProjectileMovementComponent>()->TickComponent(0.3f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Actual projectile traverses opened maze panel"), Bullet->IsPoolActive() && !Bullet->IsFadingOut() && Bullet->GetActorLocation().X > Panel.Center.X);
	Shots->ReleaseProjectile(Bullet);
	Maze->ResetExperiment();
	// First group must never rise under a standing player.
	auto* Player = World->SpawnActor<ACharacter>(FVector(Panel.Center.X, Panel.Center.Y, 96), FRotator::ZeroRotator);
	auto* Controller = World->SpawnActor<APlayerController>(); Controller->Possess(Player);
	Maze->Configure(Data); Maze->AdvanceExperiment(Data->Crossfire.WarningDuration + Data->Crossfire.ShutterMoveDuration + 0.1f);
	FHitResult Hit;
	TestFalse(TEXT("Occupied panel remains open"), World->LineTraceSingleByChannel(Hit,
		FVector(Panel.Center.X-150, Panel.Center.Y, 80), FVector(Panel.Center.X+150, Panel.Center.Y, 80), ECC_Visibility));
	Maze->ResetExperiment();
	Player->SetActorLocation(FVector(0,0,96));
	Maze->Configure(Data);
	auto* LeftEnemy = World->SpawnActor<ARLEnemyCharacter>(FVector(-1450,-700,96), FRotator::ZeroRotator);
	auto* RightEnemy = World->SpawnActor<ARLEnemyCharacter>(FVector(1450,700,96), FRotator::ZeroRotator);
	LeftEnemy->SetTutorialCombatControlled(true); RightEnemy->SetTutorialCombatControlled(true);
	Maze->RegisterEnemy(LeftEnemy,0); Maze->RegisterEnemy(RightEnemy,1);
	Maze->AdvanceExperiment(Data->Crossfire.WarningDuration + Data->Crossfire.ShutterMoveDuration + 0.1f);
	RightEnemy->ReturnToPool();
	Maze->AdvanceExperiment(Data->Crossfire.ShutterMoveDuration + 0.1f);
	TestFalse(TEXT("Last occupied bank opens without waiting for the next phase"), World->LineTraceSingleByChannel(Hit,
		FVector(-1450,-700,80), FVector(0,-700,80), ECC_Visibility));
	Maze->ResetExperiment();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLCrossfireTurretLayoutTest, "ReflectionLab.Experiments.CrossfireTurretLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLCrossfireTurretLayoutTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context;
	UWorld* World = Context.World;
	auto* Data = LoadExperiment(TEXT("DA_CrossfireExperiment"));
	if (!TestNotNull(TEXT("World"), World) || !TestNotNull(TEXT("Crossfire asset"), Data)) { return false; }
	auto* Experiment = NewObject<URLArenaExperimentComponent>(World->SpawnActor<AActor>());
	Experiment->RegisterComponent();
	Experiment->Configure(Data);
	const auto& Layout = Data->Crossfire.TurretLayout;
	TestTrue(TEXT("Saved turret layout is active"), Layout.bEnabled && Experiment->HasActiveExperiment());
	TestEqual(TEXT("Two covered enemies and one exposed enemy"), Layout.EnemyPositions.Num(), 3);

	auto HasBlockedShot = [World](const FVector& Start, const FVector& End)
	{
		FHitResult Hit;
		return World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_WorldStatic,
			FCollisionShape::MakeSphere(20));
	};
	const FVector LaneStart(-1400, 700, 100);
	const FVector LaneEnd(1250, 700, 100);
	TestFalse(TEXT("Turret fire lane stays open"), HasBlockedShot(LaneStart, LaneEnd));
	for (int32 Index = 0; Index < Layout.EnemyPositions.Num(); ++Index)
	{
		FTransform Spawn;
		TestTrue(TEXT("Configured enemy position is available"), Experiment->FindTeamSpawn(Index, 3, Spawn));
		const FVector Enemy(Layout.EnemyPositions[Index], 100);
		TestEqual(TEXT("Cover blocks both rear enemies from center"), HasBlockedShot(FVector(0, 0, 100), Enemy), Index > 0);
		TestFalse(TEXT("Moving to return fire lane opens a shot"), HasBlockedShot(LaneEnd, Enemy));
	}
	const auto Walkable = WalkableCells(World, 42);
	TestTrue(TEXT("Player can reach the firing lane"), Walkable.Contains(FIntPoint(12, 7)));
	TestTrue(TEXT("Player can also go around the other end of the wall"), Walkable.Contains(FIntPoint(12, -7)));
	TActorIterator<ARLWallTurret> Turret(World);
	if (TestTrue(TEXT("Wall turret spawned"), static_cast<bool>(Turret)))
	{
		const TWeakObjectPtr<ARLWallTurret> SpawnedTurret(*Turret);
		++Turret;
		TestFalse(TEXT("Exactly one turret"), static_cast<bool>(Turret));
		Experiment->ResetExperiment();
		TestFalse(TEXT("Finishing the encounter removes the turret"), SpawnedTurret.IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLExpandedMirrorTest, "ReflectionLab.Experiments.ExpandedMirrorRoutes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLExpandedMirrorTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context; UWorld* World = Context.World;
	if (!TestNotNull(TEXT("World"), World)) { return false; }
	auto* Data = LoadExperiment(TEXT("DA_MirrorArena"));
	if (!TestNotNull(TEXT("Authored mirror settings"), Data)) { return false; }
	TestTrue(TEXT("Cover extended beyond old 270cm"), Data->Mirror.ShotBarrierLength > 270);
	auto* Owner = World->SpawnActor<AActor>();
	auto* Arena = NewObject<URLMirrorArenaComponent>(Owner); Arena->RegisterComponent();
	if (!TestTrue(TEXT("Expanded mirror arena configured"), Arena->Configure(Data))) { return false; }
	auto* Shots = World->GetSubsystem<URLProjectilePoolSubsystem>();
	auto* Definition = NewObject<URLProjectileDefinitionDataAsset>(); Definition->ProjectileSpeed = 1000;
	auto* Reflector = World->SpawnActor<ACharacter>(FVector(3000,3000,96), FRotator::ZeroRotator);
	for (int32 Index = 0; Index < 8; ++Index)
	{
		FTransform Spawn;
		if (!TestTrue(TEXT("Enemy spawn free"), Arena->FindSpawn(Index, Spawn))) { continue; }
		FVector Enemy = Spawn.GetLocation(); Enemy.Z = 80;
		ARLProjectileMirrorWall* Wall = nullptr;
		for (TActorIterator<ARLProjectileMirrorWall> It(World); It; ++It)
		{
			if (It->GetActorLocation().X * Enemy.X > 0 && It->GetActorLocation().Y * (Enemy.Y >= 0 ? 1 : -1) > 0) { Wall = *It; break; }
		}
		if (!TestNotNull(TEXT("Quadrant mirror exists"), Wall)) { continue; }
		for (float Y : {-180.0f, 0.0f, 180.0f})
		{
			FHitResult Block;
			TestTrue(TEXT("Direct route from central fighting area is covered"), World->SweepSingleByChannel(Block,
				FVector(0,Y,80), Enemy, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(16)));
		}
		for (bool bReturn : {false, true})
		{
			const FVector Start = bReturn ? FVector(0,0,80) : Enemy;
			const FVector Target = bReturn ? Enemy : FVector(0,0,80);
			const FVector Aim = Wall->GetMirroredTarget(Target,16);
			const FVector Direction = (Aim-Start).GetSafeNormal();
			auto* Shot = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(Direction.Rotation(), Start), Owner, nullptr);
			Shot->InitializeFromDefinition(Definition, nullptr);
			if (bReturn) { FRLProjectileReflectionParams Params; Params.SpeedMultiplier = 1; Shot->Reflect(Reflector, Reflector, Direction, Params); }
			auto* Movement = Shot->FindComponentByClass<UProjectileMovementComponent>();
			const int32 Steps = FMath::RoundToInt(FVector::Dist2D(Start,Aim)/20);
			for (int32 Step = 0; Step < Steps && Shot->IsPoolActive() && !Shot->IsFadingOut(); ++Step) { Movement->TickComponent(0.02f, LEVELTICK_All, nullptr); }
			TestTrue(TEXT("Expanded cover preserves real swept mirror route"), Shot->IsPoolActive() && !Shot->IsFadingOut() && FVector::Dist2D(Shot->GetActorLocation(),Target)<80);
			TestTrue(TEXT("Route actually bounced"), Shot->GetFieldResponse()->GetMirrorBounceCount() > 0);
			Shots->ReleaseProjectile(Shot);
		}
	}
	Arena->ResetArena();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLCampaignBlockoutTest, "ReflectionLab.Campaign.AuthoredRoomRoutes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLCampaignBlockoutTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context;
	UWorld* World = Context.World;
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	const auto* Run = LoadObject<URLRunDefinitionDataAsset>(nullptr,
		TEXT("/Game/ReflectionLab/Data/Difficulty/DA_LinearRun.DA_LinearRun"));
	if (!TestNotNull(TEXT("Campaign definition"), Run)) { return false; }
	if (!TestEqual(TEXT("Campaign length"), Run->Rounds.Num(), 5)) { return false; }
	TestEqual(TEXT("Campaign starts in the explosive room"),
		Run->Rounds[0].ChamberEncounter, ERLChamberEncounter::Explosion);

	auto* Owner = World->SpawnActor<AActor>();
	auto* Campaign = NewObject<URLLinearChamberComponent>(Owner);
	Campaign->RegisterComponent();
	if (!TestTrue(TEXT("Stored levels and gates load"),
		Campaign->LoadRooms(Run->Rounds) == ERLCampaignRoomLoad::Ready)) { return false; }

	const FCollisionShape RoundShot = FCollisionShape::MakeSphere(16);
	const auto IsBlocked = [World, RoundShot](const FVector& From, const FVector& To)
	{
		FHitResult Hit;
		return World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, RoundShot);
	};

	for (int32 Index = 0; Index < Run->Rounds.Num(); ++Index)
	{
		if (!TestTrue(TEXT("Room becomes ready"), Campaign->PrepareRoom(Index, Index > 0))) { return false; }
		const FVector Origin = Campaign->FindRoomMarker(TEXT("RoomRoot"))->GetActorLocation();
		TestEqual(TEXT("Room placed at the configured world offset"), Origin, Run->Rounds[Index].RoomWorldOffset);
		Campaign->MarkActive();
		TestFalse(TEXT("Cannot enter the connector before clearing the room"), Campaign->BeginConnector(Index + 1));
		const auto Encounter = Run->Rounds[Index].ChamberEncounter;
		TestFalse(TEXT("Tutorial is separate from the campaign"), Run->Rounds[Index].bIsTutorial);
		if (Encounter == ERLChamberEncounter::Cover)
		{
			FVector Boss = Campaign->GetSpawnTransform(TEXT("BossSpawnPoint")).GetLocation();
			Boss.Z = 100;
			TestTrue(TEXT("Cover blocks a direct central shot"), IsBlocked(Origin + FVector(0, 0, 100), Boss));
			TestFalse(TEXT("Side lane has room for a reflected shot"), IsBlocked(Origin + FVector(710, 700, 100), Boss));
		}
		if (Encounter == ERLChamberEncounter::Rhythm)
		{
			const FVector From = Origin + FVector(0, 240, 100);
			const FVector To = Origin + FVector(0, 420, 100);
			FHitResult Hit;
			TestTrue(TEXT("The rhythm rail restrains the player"), World->SweepSingleByChannel(
				Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(42, 90)));
			TestFalse(TEXT("The rhythm rail leaves the hazard's shot lane open"), IsBlocked(From, To));
		}
		if (Encounter == ERLChamberEncounter::Mirror || Encounter == ERLChamberEncounter::FinalBoss)
		{
			const bool bFinalRoom = Encounter == ERLChamberEncounter::FinalBoss;
			const FName TargetTag = bFinalRoom ? TEXT("BossAlternatePoint") : TEXT("BossSpawnPoint");
			FVector Target = Campaign->GetSpawnTransform(TargetTag).GetLocation();
			Target.Z = 100;
			auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
			auto* Definition = NewObject<URLProjectileDefinitionDataAsset>();
			Definition->ProjectileSpeed = 1000;
			auto* Reflector = World->SpawnActor<ACharacter>(Origin + FVector(0, 0, 450), FRotator::ZeroRotator);
			bool bHasReturnRoute = false;
			for (AActor* Actor : Campaign->GetActiveLevel()->Actors)
			{
				auto* Wall = Cast<ARLProjectileMirrorWall>(Actor);
				if (!IsValid(Wall)) { continue; }
				for (int32 LocalY = -750; LocalY <= 750 && !bHasReturnRoute; LocalY += 150)
				{
					const FVector Start = Origin + FVector(0, LocalY, 100);
					if (!IsBlocked(Start, Target)) { continue; }
					const FVector Aim = Wall->GetMirroredTarget(Target, 16);
					const FVector Direction = (Aim - Start).GetSafeNormal2D();
					FHitResult Hit;
					if (!World->SweepSingleByChannel(Hit, Start, Aim, FQuat::Identity, ECC_Visibility, RoundShot) ||
						Hit.GetActor() != Wall) { continue; }
					auto* Shot = Pool->AcquireProjectile(ARLProjectile::StaticClass(),
						FTransform(Direction.Rotation(), Start), Owner, nullptr);
					if (!Shot) { continue; }
					Shot->InitializeFromDefinition(Definition, nullptr);
					FRLProjectileReflectionParams Params;
					Params.SpeedMultiplier = 1;
					Shot->Reflect(Reflector, Reflector, Direction, Params);
					auto* Movement = Shot->FindComponentByClass<UProjectileMovementComponent>();
					const int32 Steps = FMath::CeilToInt(FVector::Dist2D(Start, Aim) / 20);
					for (int32 Step = 0; Step < Steps && Shot->IsPoolActive() && !Shot->IsFadingOut(); ++Step)
					{
						Movement->TickComponent(0.02f, LEVELTICK_All, nullptr);
						bHasReturnRoute |= Shot->GetFieldResponse()->GetMirrorBounceCount() > 0 &&
							FVector::DistSquared2D(Shot->GetActorLocation(), Target) < FMath::Square(58.0);
					}
					Pool->ReleaseProjectile(Shot);
				}
				if (bHasReturnRoute) { break; }
			}
			TestTrue(bFinalRoom ? TEXT("Final room has a real collision-based return route")
				: TEXT("Reflection room has a real collision-based return route"), bHasReturnRoute);
		}
		Campaign->MarkCleared();
		if (Index + 1 < Run->Rounds.Num())
		{
			Campaign->OpenRoomExit();
			TestTrue(TEXT("Clear unlocks the next connector"), Campaign->BeginConnector(Index + 1));
			TestFalse(TEXT("Connector cannot be entered twice"), Campaign->BeginConnector(Index + 1));
		}
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLBreakableWallTest, "ReflectionLab.Combat.BreakableWall",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLBreakableWallTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context;
	UWorld* World = Context.World;
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	const FVector WallLocation(500, 0, 0);
	auto* Wall = World->SpawnActor<ARLBreakableWall>(WallLocation, FRotator::ZeroRotator);
	auto* Reflector = World->SpawnActor<ACharacter>(FVector(-250, 0, 100), FRotator::ZeroRotator);
	auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Wall || !Reflector || !Pool) { return false; }

	auto* Normal = NewObject<URLProjectileDefinitionDataAsset>();
	auto* Explosive = NewObject<URLProjectileDefinitionDataAsset>();
	Explosive->Behavior = ERLProjectileBehavior::Explosive;
	auto Strike = [&](URLProjectileDefinitionDataAsset* Definition, bool bReflect)
	{
		auto* Shot = Pool->AcquireProjectile(ARLProjectile::StaticClass(),
			FTransform(FRotator::ZeroRotator, WallLocation + FVector(-300, 0, 100)), nullptr, nullptr);
		if (!TestNotNull(TEXT("Projectile"), Shot)) { return; }
		Shot->InitializeFromDefinition(Definition, nullptr);
		if (bReflect)
		{
			TestTrue(TEXT("Projectile reflected"),
				Shot->Reflect(Reflector, Reflector, FVector::ForwardVector, FRLProjectileReflectionParams()));
		}
		if (Shot->IsExplosive())
		{
			// The blast reaches the wall face while its centre is outside the radius.
			Shot->SetActorLocation(WallLocation + FVector(6.0 - Shot->GetExplosionRadius(), 0, 100));
			Shot->Detonate();
		}
		else { Shot->GetContactComponent()->ResolveProjectileContact(Wall); }
		Pool->ReleaseProjectile(Shot);
	};
	const auto Blocks = [&](ECollisionChannel Channel)
	{
		FHitResult Hit;
		return World->LineTraceSingleByChannel(Hit, WallLocation + FVector(-100, 0, 100),
			WallLocation + FVector(100, 0, 100), Channel) && Hit.GetActor() == Wall;
	};

	Strike(Normal, false);
	Strike(Explosive, false);
	TestEqual(TEXT("Hostile shots cannot damage the wall"), Wall->GetRemainingHealth(), 10);
	for (int32 Hit = 1; Hit <= 9; ++Hit)
	{
		Strike(Normal, true);
		TestEqual(TEXT("Each reflected normal shot deals one damage"), Wall->GetRemainingHealth(), 10 - Hit);
	}
	TestTrue(TEXT("Intact wall blocks pawns"), Blocks(ECC_Pawn));
	TestTrue(TEXT("Intact wall blocks projectiles"), Blocks(ECC_WorldDynamic));
	Strike(Normal, true);
	TestEqual(TEXT("Tenth normal shot breaks it"), Wall->GetRemainingHealth(), 0);
	TestFalse(TEXT("Destroyed wall no longer blocks pawns"), Blocks(ECC_Pawn));
	TestFalse(TEXT("Destroyed wall no longer blocks projectiles"), Blocks(ECC_WorldDynamic));

	Wall = World->SpawnActor<ARLBreakableWall>(WallLocation, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Fresh wall"), Wall)) { return false; }
	TestEqual(TEXT("Fresh wall starts at full health"), Wall->GetRemainingHealth(), 10);
	Strike(Explosive, true);
	TestEqual(TEXT("One reflected explosive breaks a fresh wall"), Wall->GetRemainingHealth(), 0);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLExplosiveBossPartsTest, "ReflectionLab.Campaign.ExplosiveBossParts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLExplosiveBossPartsTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context;
	UWorld* World = Context.World;
	const auto* Run = LoadObject<URLRunDefinitionDataAsset>(nullptr,
		TEXT("/Game/ReflectionLab/Data/Difficulty/DA_LinearRun.DA_LinearRun"));
	if (!World || !Run || Run->Rounds.IsEmpty()) { return false; }
	auto* Owner = World->SpawnActor<AActor>();
	auto* Chamber = NewObject<URLLinearChamberComponent>(Owner);
	Chamber->RegisterComponent();
	if (!TestTrue(TEXT("Explosive room loaded"),
		Chamber->LoadRooms(Run->Rounds) == ERLCampaignRoomLoad::Ready && Chamber->PrepareRoom(0, false))) { return false; }
	TestEqual(TEXT("The encounter spawns only the boss"), Run->Rounds[0].EnemyCountOverride, 1);
	auto* Boss = World->GetSubsystem<URLEnemyPoolSubsystem>()->AcquireEnemy(
		ARLEnemyCharacter::StaticClass(), Chamber->GetSpawnTransform(TEXT("BossSpawnPoint")));
	auto* Reflector = World->SpawnActor<ACharacter>();
	auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Boss || !Reflector || !Pool) { return false; }
	Chamber->BeginEncounter(ERLChamberEncounter::Explosion, Boss);

	TArray<ARLBreakableWall*> Parts;
	for (TActorIterator<ARLBreakableWall> It(World); It; ++It) { Parts.Add(*It); }
	if (!TestEqual(TEXT("Four modules spawn"), Parts.Num(), 4)) { return false; }
	Parts.Sort([](const ARLBreakableWall& A, const ARLBreakableWall& B)
	{
		return A.GetActorLocation().Y < B.GetActorLocation().Y;
	});
	Parts[0]->HitByNormalProjectile(Parts[0]->GetActorLocation());
	TestEqual(TEXT("Ordinary returns do not damage modules"), Parts[0]->GetRemainingHealth(), 10);

	auto* Definition = NewObject<URLProjectileDefinitionDataAsset>();
	Definition->Behavior = ERLProjectileBehavior::Explosive;
	Definition->ExplosionDamage = 1;
	Definition->ReflectedExplosionRadius = 300;
	const auto Explode = [&](FVector Location, bool bReflect)
	{
		Location.Z = 100;
		auto* Shot = Pool->AcquireProjectile(ARLProjectile::StaticClass(),
			FTransform(FRotator::ZeroRotator, Location), nullptr, nullptr);
		if (!TestNotNull(TEXT("Bomb"), Shot)) { return; }
		Shot->InitializeFromDefinition(Definition, nullptr);
		if (bReflect)
		{
			TestTrue(TEXT("Bomb reflected"),
				Shot->Reflect(Reflector, Reflector, FVector::ForwardVector, FRLProjectileReflectionParams()));
		}
		Shot->Detonate();
		Pool->ReleaseProjectile(Shot);
	};
	const FVector PairCenter = (Parts[0]->GetActorLocation() + Parts[1]->GetActorLocation()) * 0.5;
	Explode(PairCenter, false);
	TestEqual(TEXT("Hostile blast leaves modules intact"), Parts[0]->GetRemainingHealth(), 10);
	Explode(PairCenter, true);
	TestEqual(TEXT("One aimed blast can destroy the left pair"), Parts[0]->GetRemainingHealth() + Parts[1]->GetRemainingHealth(), 0);
	Explode(Parts[3]->GetActorLocation(), true);
	TestEqual(TEXT("Single blast removes the outer right module"), Parts[3]->GetRemainingHealth(), 0);
	TestEqual(TEXT("The inner right module is still intact"), Parts[2]->GetRemainingHealth(), 10);
	TestEqual(TEXT("Core is invulnerable while one module remains"),
		Boss->TakeDamage(1, FDamageEvent(), nullptr, Reflector), 0.0f);
	auto* Health = Boss->FindComponentByClass<URLHealthComponent>();
	const float HealthBefore = Health->GetCurrentHealth();
	Explode(Boss->GetActorLocation() + FVector(0, 100, 0), true);
	TestEqual(TEXT("Blast destroys the last module"), Parts[2]->GetRemainingHealth(), 0);
	TestTrue(TEXT("That same blast damages the exposed core"), Health->GetCurrentHealth() < HealthBefore);
	return true;
}
#endif
