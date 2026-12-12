#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Framework/RLArenaExperimentComponent.h"
#include "Framework/RLBallisticsExperimentComponent.h"
#include "Framework/RLMirrorArenaComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLRobotMinionCharacter.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/Components/RLEnemySpawnVisualComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/RLFixedTurret.h"
#include "Combat/RLAccelerationBarrier.h"
#include "Combat/RLBreakableWall.h"
#include "Components/ChildActorComponent.h"
#include "Enemies/RLExplosiveBossPart.h"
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
#include "Materials/MaterialInstanceDynamic.h"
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
		~FRevisionWorld()
		{
			if (World)
			{
				World->EndPlay(EEndPlayReason::Quit);
				World->DestroyWorld(false);
				GEngine->DestroyWorldContext(World);
			}
		}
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
	const ERLChamberEncounter ExpectedEncounters[] = {
		ERLChamberEncounter::Explosion, ERLChamberEncounter::Mirror,
		ERLChamberEncounter::OverloadRally, ERLChamberEncounter::CrossReturnTwins,
		ERLChamberEncounter::FinalBoss
	};
	const ERLChamberApproachRule ExpectedApproaches[] = {
		ERLChamberApproachRule::Standard, ERLChamberApproachRule::Standard, ERLChamberApproachRule::Rally,
		ERLChamberApproachRule::CrossReturn, ERLChamberApproachRule::Standard
	};
	if (!TestEqual(TEXT("Campaign length"), Run->Rounds.Num(), static_cast<int32>(UE_ARRAY_COUNT(ExpectedEncounters)))) { return false; }

	auto* Owner = World->SpawnActor<AActor>();
	auto* Campaign = NewObject<URLLinearChamberComponent>(Owner);
	Campaign->RegisterComponent();
	auto DockedRounds = Run->Rounds;
	for (int32 Index = 1; Index < DockedRounds.Num(); ++Index) { DockedRounds[Index].RoomWorldOffset = FVector::ZeroVector; }
	ERLCampaignRoomLoad RoomLoad = Campaign->LoadRooms(DockedRounds);
	if (RoomLoad == ERLCampaignRoomLoad::Loading)
	{
		World->BlockTillLevelStreamingCompleted();
		RoomLoad = Campaign->LoadRooms(DockedRounds);
	}
	if (!TestTrue(TEXT("Stored levels and gates load"), RoomLoad == ERLCampaignRoomLoad::Ready)) { return false; }

	const FCollisionShape RoundShot = FCollisionShape::MakeSphere(16);
	const auto IsBlocked = [World, RoundShot](const FVector& From, const FVector& To)
	{
		FHitResult Hit;
		return World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, RoundShot);
	};

	for (int32 Index = 0; Index < Run->Rounds.Num(); ++Index)
	{
		if (!TestTrue(TEXT("Room becomes ready"), Campaign->PrepareRoom(Index, Index > 0))) { return false; }
		const auto& Round = Run->Rounds[Index];
		TestTrue(TEXT("Each campaign room has its own authored practice wave"), Round.ChamberApproach.bEnabled);
		TestEqual(TEXT("Practice wave teaches the linked boss mechanic"), Round.ChamberApproach.Rule,
			ExpectedApproaches[Index]);
		if (!TestTrue(TEXT("Practice gates, spawns, and boss trigger are present"), Campaign->PrepareApproachRoom(Round)))
		{
			return false;
		}
		Campaign->MarkActive(false);
		const AActor* PracticeGate = Campaign->FindRoomMarker(Round.ChamberApproach.GetRoomTag(TEXT("ExitDoor")));
		TestTrue(TEXT("Practice gate stays shut during the normal wave"),
			PracticeGate && PracticeGate->GetActorEnableCollision());
		const FBox2D PracticeBounds = Campaign->GetProjectilePlayArea();
		const FVector PracticeStart = Campaign->GetSpawnTransform(Round.ChamberApproach.GetRoomTag(TEXT("PlayerSpawn"))).GetLocation();
		TestTrue(TEXT("The projectile play area covers the practice start"), PracticeBounds.IsInside(FVector2D(PracticeStart)));
		const FVector Origin = Campaign->FindRoomMarker(TEXT("RoomRoot"))->GetActorLocation();
		if (Index == 0) { TestEqual(TEXT("First room anchors the campaign"), Origin, Round.RoomWorldOffset); }
		else { TestFalse(TEXT("Docked room ignores its legacy offset"), Origin.Equals(DockedRounds[Index].RoomWorldOffset)); }
		TArray<ARLProjectileMirrorWall*> DeployingMirrors;
		if (ExpectedEncounters[Index] == ERLChamberEncounter::Mirror)
		{
			for (AActor* Actor : Campaign->GetActiveLevel()->Actors)
			{
				if (auto* Wall = Cast<ARLProjectileMirrorWall>(Actor); Wall && Wall->ActorHasTag(TEXT("DeployableMirror")))
				{
					DeployingMirrors.Add(Wall);
					TestTrue(TEXT("An undeployed mirror is hidden and non-colliding"), Wall->IsHidden() && !Wall->GetActorEnableCollision());
					TestTrue(TEXT("The mirror reflects hostile and returned projectiles"), Wall->AllowsBounce(true) && Wall->AllowsBounce(false));
				}
			}
			TestEqual(TEXT("Four authored mirrors enclose the room"), DeployingMirrors.Num(), 4);
		}
		auto* Player = World->SpawnActor<ACharacter>(PracticeStart, FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Pawn to exercise the boss trigger"), Player)) { return false; }
		TestFalse(TEXT("Clearing practice alone does not enter the boss fight"), Campaign->TryEnterBossRoom(Player));
		for (int32 Stage = 0; Stage < Round.GetChamberApproachCount(); ++Stage)
		{
			const auto& Approach = Round.GetChamberApproach(Stage);
			const bool bNextIsBoss = Stage + 1 == Round.GetChamberApproachCount();
			const auto* EndDoor = Campaign->FindRoomMarker(Approach.GetRoomTag(TEXT("CorridorEndDoor")));
			if (Round.ChamberEncounter == ERLChamberEncounter::Mirror && Stage == 0 &&
				!TestNotNull(TEXT("Reflection corridor has a second door"), EndDoor)) { return false; }
			if (EndDoor) { TestTrue(TEXT("Corridor end starts closed"), EndDoor->GetActorEnableCollision()); }
			Campaign->OpenApproachRoute(Approach, bNextIsBoss);
			const AActor* Gate = Campaign->FindRoomMarker(Approach.GetRoomTag(TEXT("ExitDoor")));
			TestTrue(TEXT("Practice clear opens its gate"), Gate && !Gate->GetActorEnableCollision());
			if (!bNextIsBoss)
			{
				const auto* Entry = Campaign->GetApproachRoomEntry(Round.GetChamberApproach(Stage + 1));
				if (!TestNotNull(TEXT("Next room entry"), Entry)) { return false; }
				if (EndDoor)
				{
					Player->SetActorLocation((Gate->GetActorLocation() + EndDoor->GetActorLocation()) * 0.5);
					TestFalse(TEXT("Walking through the corridor does not trigger closure"), Campaign->TryEnterApproachRoom(Round, Stage + 1, Player));
					TestTrue(TEXT("Far door stays open throughout crossing"), EndDoor->IsHidden() && !EndDoor->GetActorEnableCollision());
				}
				Player->SetActorLocation(Entry->GetActorLocation());
				TestTrue(TEXT("The player enters the next practice room"),
					Campaign->TryEnterApproachRoom(Round, Stage + 1, Player));
				TestTrue(TEXT("Next practice room is ready"), Campaign->PrepareApproachRoom(Round, Stage + 1));
				if (EndDoor) { TestTrue(TEXT("Entry closes far door behind player"), !EndDoor->IsHidden() && EndDoor->GetActorEnableCollision()); }
			}
		}
		Player->SetActorLocation(Campaign->GetBossRoomEntry()->GetActorLocation());
		TestTrue(TEXT("Walking into the authored volume enters the boss room"), Campaign->TryEnterBossRoom(Player));
		TestFalse(TEXT("Projectile bounds switch away from the practice room"),
			Campaign->GetProjectilePlayArea().IsInside(FVector2D(PracticeStart)));
		Player->Destroy();
		Campaign->MarkActive();
		for (const auto* Wall : DeployingMirrors)
		{
			TestTrue(TEXT("The mirrors deploy by the start of combat"), !Wall->IsHidden() && Wall->GetActorEnableCollision());
			FVector Inward = Wall->GetActorRightVector().GetSafeNormal2D();
			if (FVector::DotProduct(Origin - Wall->GetActorLocation(), Inward) < 0) { Inward *= -1; }
			const FVector Center(Wall->GetActorLocation().X, Wall->GetActorLocation().Y, Origin.Z + 100);
			FHitResult PawnHit;
			World->SweepSingleByChannel(PawnHit, Center + Inward * 250, Center - Inward * 110,
				FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(42, 90));
			TestTrue(TEXT("Deployed panel blocks a swept pawn capsule"), PawnHit.GetActor() == Wall);
		}
		TestFalse(TEXT("Cannot enter the connector before clearing the room"), Campaign->BeginConnector(Index + 1));
		const auto Encounter = Run->Rounds[Index].ChamberEncounter;
		TestEqual(TEXT("Encounter follows the campaign order"), Encounter, ExpectedEncounters[Index]);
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
					// The directional boss's shield, rather than static cover, protects the front.
					if (bFinalRoom && !IsBlocked(Start, Target)) { continue; }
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
		for (const auto* Wall : DeployingMirrors)
		{
			TestFalse(TEXT("Clearing the boss room disables every deployed mirror before the exit opens"),
				Wall->GetActorEnableCollision());
		}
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
	auto Strike = [&](URLProjectileDefinitionDataAsset* Definition, bool bReflect, bool bDirect = false)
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
		if (Shot->IsExplosive() && !bDirect)
		{
			// The blast reaches the wall face while its centre is outside the radius.
			Shot->SetActorLocation(WallLocation + FVector(6.0 - Shot->GetExplosionRadius(), 0, 100));
			Shot->Detonate();
		}
		else
		{
			if (bDirect) { Shot->SetActorLocation(WallLocation + FVector(-30, 0, 100)); }
			Shot->GetContactComponent()->ResolveProjectileContact(Wall);
		}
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
	Wall = World->SpawnActor<ARLBreakableWall>(WallLocation, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Explosive-only wall"), Wall)) { return false; }
	Wall->SetRequiresExplosion(true);
	Strike(Normal, true, true);
	TestEqual(TEXT("Explosive-only cover rejects reflected normal shots"), Wall->GetRemainingHealth(), 10);
	Strike(Explosive, true, true);
	TestEqual(TEXT("Reflected explosive destroys cover immediately on contact"), Wall->GetRemainingHealth(), 0);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLRobotPracticeLaserTest, "ReflectionLab.Combat.RobotPracticeLaser",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLRobotPracticeLaserTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context;
	UWorld* World = Context.World;
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	UClass* MinionClass = LoadClass<ARLRobotMinionCharacter>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLRobotMinion.BP_RLRobotMinion_C"));
	auto* Pool = World->GetSubsystem<URLEnemyPoolSubsystem>();
	if (!TestNotNull(TEXT("Saved robot minion class"), MinionClass) || !Pool) { return false; }
	const FTransform Transform(FRotator::ZeroRotator, FVector(0, 0, 100));
	auto* Minion = Cast<ARLRobotMinionCharacter>(Pool->AcquireEnemy(MinionClass, Transform));
	if (!TestNotNull(TEXT("Practice minion"), Minion)) { return false; }
	auto* Laser = Minion->FindComponentByClass<URLBossLaserComponent>();
	if (!TestNotNull(TEXT("Laser"), Laser)) { return false; }
	auto TickLaser = [Laser]() { static_cast<UActorComponent*>(Laser)->TickComponent(0.05f, LEVELTICK_All, nullptr); };
	auto FinishSpawn = [Minion]()
	{
		if (auto* Visual = Minion->FindComponentByClass<URLEnemySpawnVisualComponent>(); Visual && Minion->IsSpawning())
		{
			Visual->TickComponent(5.0f, LEVELTICK_All, nullptr);
		}
	};
	Minion->StartWithPracticeLaser();
	TickLaser();
	FinishSpawn();
	TickLaser();
	TestFalse(TEXT("The queued opening laser does not prepare with no target"), Laser->IsPreparing());
	auto* Target = World->SpawnActor<ACharacter>(FVector(850, 0, 100), FRotator::ZeroRotator);
	auto* Controller = World->SpawnActor<APlayerController>();
	if (!Target || !Controller) { return false; }
	Controller->Possess(Target);
	TickLaser();
	TestTrue(TEXT("Approach minion starts with the usual laser telegraph"), Laser->IsPreparing());
	TestFalse(TEXT("The opening telegraph does not skip to damage"), Laser->IsFiring());
	Minion->ReturnToPool();
	if (!TestEqual(TEXT("Reused minion"), Pool->AcquireEnemy(MinionClass, Transform),
		static_cast<ARLEnemyCharacter*>(Minion))) { return false; }
	FinishSpawn();
	TickLaser();
	TestFalse(TEXT("Ordinary minion activation has no opening laser queued"), Laser->IsPreparing());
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
	ERLCampaignRoomLoad LoadResult = Chamber->LoadRooms(Run->Rounds);
	if (LoadResult == ERLCampaignRoomLoad::Loading)
	{
		World->BlockTillLevelStreamingCompleted();
		LoadResult = Chamber->LoadRooms(Run->Rounds);
	}
	if (!TestTrue(TEXT("Explosive room loaded"),
		LoadResult == ERLCampaignRoomLoad::Ready && Chamber->PrepareRoom(0, false))) { return false; }
	TestEqual(TEXT("The encounter spawns only the boss"), Run->Rounds[0].EnemyCountOverride, 1);
	if (!TestNotNull(TEXT("The encounter has a dedicated boss blueprint class"), Run->Rounds[0].EnemyClass.Get()))
	{
		return false;
	}
	auto* Boss = World->GetSubsystem<URLEnemyPoolSubsystem>()->AcquireEnemy(
		Run->Rounds[0].EnemyClass, Chamber->GetSpawnTransform(TEXT("BossSpawnPoint")));
	auto* Reflector = World->SpawnActor<ACharacter>();
	auto* Controller = World->SpawnActor<APlayerController>();
	auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Boss || !Reflector || !Controller || !Pool) { return false; }
	Reflector->SetActorLocation(Chamber->GetSpawnTransform(TEXT("PlayerSpawnPoint")).GetLocation());
	Controller->Possess(Reflector);
	const FQuat SpawnRotation = Chamber->GetSpawnTransform(TEXT("BossSpawnPoint")).GetRotation();
	Boss->SetActorRotation(SpawnRotation * FRotator(0.0f, 35.0f, 0.0f).Quaternion());
	Chamber->BeginEncounter(ERLChamberEncounter::Explosion, Boss);
	auto* SpawnVisual = Boss->FindComponentByClass<URLEnemySpawnVisualComponent>();
	if (SpawnVisual && Boss->IsSpawning()) { SpawnVisual->TickComponent(5.0f, LEVELTICK_All, nullptr); }
	if (!TestFalse(TEXT("The boss spawn presentation has finished"), Boss->IsSpawning())) { return false; }
	auto* Shield = Boss->FindComponentByClass<URLEnemyShieldComponent>();
	auto* ShieldMesh = FindObjectFast<UStaticMeshComponent>(Boss, TEXT("ShieldVisual"));
	auto* ShieldMaterial = ShieldMesh ? Cast<UMaterialInstanceDynamic>(ShieldMesh->GetMaterial(0)) : nullptr;
	if (!TestNotNull(TEXT("Shield material"), ShieldMaterial) || !TestNotNull(TEXT("Shield component"), Shield)) { return false; }
	const auto ShieldOpacity = [ShieldMaterial]() { return ShieldMaterial->K2_GetScalarParameterValue(TEXT("FadeOpacity")); };
	const auto AdvanceShield = [Shield](float Seconds)
	{
		static_cast<UActorComponent*>(Shield)->TickComponent(Seconds, LEVELTICK_All, nullptr);
	};
	TestTrue(TEXT("The shield is active from the first visible frame"), Boss->IsShieldEmitterActive() && ShieldMesh->IsVisible());
	TestEqual(TEXT("The initial shield starts transparent"), ShieldOpacity(), 0.0f);
	AdvanceShield(0.125f);
	TestEqual(TEXT("The shield quickly becomes visible during the fade"), ShieldOpacity(), 0.09f);
	AdvanceShield(0.125f);
	TestEqual(TEXT("The fade finishes at the original opacity"), ShieldOpacity(), 0.12f);
	TestFalse(TEXT("A fully formed shield no longer ticks"), Shield->IsComponentTickEnabled());
	TestTrue(TEXT("The encounter restores the authored boss rotation"), Boss->GetActorQuat().Equals(SpawnRotation));
	const FVector OriginalPlayerPosition = Reflector->GetActorLocation();
	Reflector->SetActorLocation(Boss->GetActorLocation() + FVector(0.0, 600.0, 0.0));
	if (auto* Movement = Boss->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->TickComponent(0.016f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("The boss does not turn toward a player on its flank"), Boss->GetActorQuat().Equals(SpawnRotation));
	Reflector->SetActorLocation(OriginalPlayerPosition);

	TArray<ARLExplosiveBossPart*> Parts;
	for (TActorIterator<ARLExplosiveBossPart> It(World); It; ++It) { Parts.Add(*It); }
	if (!TestEqual(TEXT("Four modules spawn"), Parts.Num(), 4)) { return false; }
	for (const ARLExplosiveBossPart* Part : Parts)
	{
		const auto* ChildComponent = Part->GetParentComponent();
		TestTrue(TEXT("The boss blueprint owns the part through a child actor component"),
			ChildComponent && ChildComponent->GetChildActor() == Part);
		TestTrue(TEXT("Each module belongs to and is attached to the boss"),
			Part->GetOwner() == Boss && Part->GetAttachParentActor() == Boss);
		TestFalse(TEXT("The part mesh has no gameplay collision"), Part->GetWallMesh()->IsCollisionEnabled());
		TestTrue(TEXT("A separate collider blocks on the intact part"), Part->GetCollisionComponent()->IsCollisionEnabled());
	}
	const FVector PartLocation = Parts[0]->GetActorLocation();
	const FVector BossLocationBeforeMove = Boss->GetActorLocation();
	Boss->SetActorLocation(BossLocationBeforeMove + FVector(75.0, 0.0, 0.0));
	TestTrue(TEXT("The mount moves with the boss"), Parts[0]->GetActorLocation().Equals(PartLocation + FVector(75.0, 0.0, 0.0)));
	Boss->SetActorLocation(BossLocationBeforeMove);
	Parts.Sort([](const ARLExplosiveBossPart& A, const ARLExplosiveBossPart& B)
	{
		return A.GetActorLocation().Y < B.GetActorLocation().Y;
	});
	Parts[0]->HitByNormalProjectile(Parts[0]->GetActorLocation());
	TestEqual(TEXT("Ordinary returns do not damage modules"), Parts[0]->GetRemainingHealth(), 30);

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
	TestEqual(TEXT("Hostile blast leaves modules intact"), Parts[0]->GetRemainingHealth(), 30);
	TestTrue(TEXT("Core starts shielded"), Boss->IsShieldEmitterActive());
	auto* Health = Boss->FindComponentByClass<URLHealthComponent>();
	Health->InitializeHealth(10.0f);
	const FVector AimedBlast = FMath::Lerp(Parts[0]->GetActorLocation(), Parts[1]->GetActorLocation(), 0.35);
	Explode(AimedBlast, true);
	TestEqual(TEXT("An overlapping blast damages the closer module"), Parts[0]->GetRemainingHealth(), 20);
	TestEqual(TEXT("That blast leaves the second module intact"), Parts[1]->GetRemainingHealth(), 30);
	Explode(AimedBlast, true);
	TestTrue(TEXT("Two blasts leave the part alive and the core shielded"), Boss->IsShieldEmitterActive());
	Explode(AimedBlast, true);
	TestEqual(TEXT("The third blast breaks the part"), Parts[0]->GetRemainingHealth(), 0);
	TestFalse(TEXT("The destroyed part no longer blocks"), Parts[0]->GetCollisionComponent()->IsCollisionEnabled());
	TestTrue(TEXT("Breaking one part exposes the core"), Chamber->IsExplosiveBossExposed());
	TestFalse(TEXT("The boss shield is disabled during exposure"), Boss->IsShieldEmitterActive());
	const FVector BossLocation = Boss->GetActorLocation();
	const FVector TowardBoss = (BossLocation - Reflector->GetActorLocation()).GetSafeNormal2D();
	Reflector->SetActorLocation(BossLocation - TowardBoss * 320.0);
	Reflector->SetActorRotation(TowardBoss.Rotation());
	TestFalse(TEXT("A swing outside melee range misses"), Chamber->TryStrikeExplosiveBoss(Reflector));
	Reflector->SetActorLocation(BossLocation - TowardBoss * 160.0);
	Reflector->SetActorRotation((-TowardBoss).Rotation());
	TestFalse(TEXT("A swing facing away misses"), Chamber->TryStrikeExplosiveBoss(Reflector));
	Reflector->SetActorRotation(TowardBoss.Rotation());
	TestEqual(TEXT("Ordinary damage cannot hurt the exposed core"), Boss->TakeDamage(1, FDamageEvent(), Controller, Reflector), 0.0f);
	TestTrue(TEXT("A close swing hits the exposed core"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestEqual(TEXT("The bat removes two HP"), Health->GetCurrentHealth(), 8.0f);
	TestTrue(TEXT("The core stays exposed below the damage cap"), Chamber->IsExplosiveBossExposed());
	for (int32 Hit = 0; Hit < 3; ++Hit) { Parts[2]->HitByExplosion(Parts[2]->GetActorLocation()); }
	TestTrue(TEXT("The final swing before the cap can apply partial damage"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestEqual(TEXT("One exposure is capped at a quarter of maximum HP"), Health->GetCurrentHealth(), 7.5f);
	TestFalse(TEXT("Reaching the cap ends the exposure immediately"), Chamber->IsExplosiveBossExposed());
	TestTrue(TEXT("Reaching the cap restores the shield without advancing time"), Boss->IsShieldEmitterActive());
	TestEqual(TEXT("A recovered shield restarts the fade at zero"), ShieldOpacity(), 0.0f);
	AdvanceShield(0.05f);
	TestFalse(TEXT("Swings beyond the cap deal no damage"), Chamber->TryStrikeExplosiveBoss(Reflector));
	const auto AdvanceEncounter = [Chamber](float Seconds)
	{
		static_cast<UActorComponent*>(Chamber)->TickComponent(Seconds, LEVELTICK_All, nullptr);
	};
	AdvanceEncounter(6.03f);
	TestTrue(TEXT("The core remains shielded after early recovery"), Boss->IsShieldEmitterActive());
	TestFalse(TEXT("A close swing cannot hit the shielded core"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestEqual(TEXT("The first part is still broken"), Parts[0]->GetRemainingHealth(), 0);
	TestEqual(TEXT("A shielded core rejects damage"), Boss->TakeDamage(1, FDamageEvent(), nullptr, Reflector), 0.0f);
	for (int32 Hit = 0; Hit < 3; ++Hit) { Explode(PairCenter, true); }
	TestEqual(TEXT("A separate blast destroys the second module"), Parts[1]->GetRemainingHealth(), 0);
	TestFalse(TEXT("A shield that breaks during its fade hides and stops ticking"),
		ShieldMesh->IsVisible() || Shield->IsComponentTickEnabled());
	TestTrue(TEXT("A new exposure restores the damage allowance"), Chamber->TryStrikeExplosiveBoss(Reflector));
	AdvanceEncounter(3.00f);
	TestEqual(TEXT("First part has regenerated at full health"), Parts[0]->GetRemainingHealth(), 30);
	TestTrue(TEXT("Regenerated part blocks projectiles again"), Parts[0]->GetCollisionComponent()->IsCollisionEnabled());
	TestEqual(TEXT("Second part has its own regeneration time"), Parts[1]->GetRemainingHealth(), 0);
	TestFalse(TEXT("Regeneration does not shorten the latest exposure"), Boss->IsShieldEmitterActive());
	const auto* PartCollider = Parts[0]->GetCollisionComponent();
	const FVector ImpactTarget = PartCollider->Bounds.Origin;
	const FVector ShotDirection = -PartCollider->GetForwardVector();
	auto* ImpactShot = Pool->AcquireProjectile(ARLProjectile::StaticClass(),
		FTransform(ShotDirection.Rotation(), ImpactTarget - ShotDirection * 120.0), nullptr, nullptr);
	if (!TestNotNull(TEXT("Bomb for swept impact"), ImpactShot)) { return false; }
	ImpactShot->InitializeFromDefinition(Definition, nullptr);
	TestTrue(TEXT("Impact bomb reflected"), ImpactShot->Reflect(
		Reflector, Reflector, ShotDirection, FRLProjectileReflectionParams()));
	FHitResult Impact;
	ImpactShot->SetActorLocation(ImpactTarget, true, &Impact);
	TestTrue(TEXT("Bomb sweep hits the regenerated part"), Impact.GetActor() == Parts[0]);
	TestTrue(TEXT("Bomb sweep hits the separate collider"), Impact.GetComponent() == PartCollider);
	TestEqual(TEXT("The part takes damage immediately on impact"), Parts[0]->GetRemainingHealth(), 20);
	TestTrue(TEXT("The bomb starts returning to the pool without waiting for its fuse"), ImpactShot->IsFadingOut());
	AdvanceEncounter(3.03f);
	TestTrue(TEXT("An exposure below the damage cap still expires on time"), Boss->IsShieldEmitterActive());
	Chamber->ClearEncounter();
	for (const ARLExplosiveBossPart* Part : Parts)
	{
		if (!TestTrue(TEXT("A child actor survives encounter cleanup"), IsValid(Part))) { return false; }
		TestTrue(TEXT("Inactive parts are hidden"), Part->IsHidden());
		TestFalse(TEXT("Inactive parts do not block"), Part->GetCollisionComponent()->IsCollisionEnabled());
	}
	Chamber->BeginEncounter(ERLChamberEncounter::Explosion, Boss);
	for (const ARLExplosiveBossPart* Part : Parts)
	{
		TestFalse(TEXT("Re-entering shows the original child actor"), Part->IsHidden());
		TestTrue(TEXT("Re-entering enables the original collider"), Part->GetCollisionComponent()->IsCollisionEnabled());
		TestEqual(TEXT("Re-entering restores the original part health"), Part->GetRemainingHealth(), 30);
	}
	return true;
}
#endif
