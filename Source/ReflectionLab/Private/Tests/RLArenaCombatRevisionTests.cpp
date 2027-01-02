#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Combat/RLExplosiveBossStaggerVisual.h"
#include "Framework/RLArenaExperimentComponent.h"
#include "Framework/RLBallisticsExperimentComponent.h"
#include "Framework/RLMirrorArenaComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLRobotMinionCharacter.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/Components/RLEnemySpawnVisualComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Particles/ParticleSystemComponent.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/RLFixedTurret.h"
#include "Combat/RLAccelerationBarrier.h"
#include "Combat/RLBreakableWall.h"
#include "Components/ChildActorComponent.h"
#include "Enemies/RLExplosiveBossPart.h"
#include "Enemies/RLExplosiveLaserLanes.h"
#include "Player/RLPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectileFieldResponseComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Data/RLArenaExperimentDataAsset.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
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
		ERLChamberEncounter::Explosion, ERLChamberEncounter::OverloadRally,
		ERLChamberEncounter::CrossReturnTwins, ERLChamberEncounter::Mirror,
		ERLChamberEncounter::FinalBoss
	};
	const ERLChamberApproachRule ExpectedApproaches[] = {
		ERLChamberApproachRule::Standard, ERLChamberApproachRule::Rally, ERLChamberApproachRule::CrossReturn,
		ERLChamberApproachRule::Standard, ERLChamberApproachRule::Standard
	};
	if (!TestEqual(TEXT("Campaign length"), Run->Rounds.Num(), static_cast<int32>(UE_ARRAY_COUNT(ExpectedEncounters)))) { return false; }

	// Room previews do not include static geometry from the campaign's persistent level.
	const UWorld* Main = LoadObject<UWorld>(nullptr, TEXT("/Game/ReflectionLab/Maps/Main.Main"));
	if (!TestNotNull(TEXT("Campaign host level"), Main ? Main->PersistentLevel.Get() : nullptr)) { return false; }
	TArray<AActor*> Arena;
	for (AActor* Template : Main->PersistentLevel->Actors)
	{
		if (!IsValid(Template) || !Template->IsA<AStaticMeshActor>()) { continue; }
		FActorSpawnParameters Params;
		Params.Template = Template;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// Main has not registered its components, so use the authored root transform.
		const FTransform Placement = Template->GetRootComponent()->GetRelativeTransform();
		AActor* Copy = World->SpawnActor<AActor>(Template->GetClass(), Placement, Params);
		if (!TestNotNull(TEXT("Host mesh"), Copy)) { return false; }
		if (Copy->ActorHasTag(TEXT("RL.LegacyArena"))) { Arena.Add(Copy); }
	}
	TestTrue(TEXT("Main has a blocking legacy fixture before streaming"), Arena.ContainsByPredicate(
		[](const AActor* Fixture) { return Fixture->GetActorEnableCollision(); }));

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
	for (const AActor* Fixture : Arena)
	{
		TestTrue(TEXT("Legacy arena leaves no visible or blocking fixtures"), Fixture->IsHidden() && !Fixture->GetActorEnableCollision());
	}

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
			if (Round.ContinuesInSameRoom(Stage))
			{
				const auto* ClosedGate = Campaign->FindRoomMarker(Approach.GetRoomTag(TEXT("ExitDoor")));
				TestTrue(TEXT("Shared room retains closed exit"), ClosedGate && ClosedGate->GetActorEnableCollision());
				continue;
			}
			const bool bNextIsBoss = Stage + 1 == Round.GetChamberApproachCount();
			const auto* EndDoor = Campaign->FindRoomMarker(Approach.GetRoomTag(TEXT("CorridorEndDoor")));
			if (Round.ChamberEncounter == ERLChamberEncounter::Mirror && Stage == 0 &&
				!TestNotNull(TEXT("Reflection corridor has a second door"), EndDoor)) { return false; }
			if (EndDoor) { TestTrue(TEXT("Corridor end starts closed"), EndDoor->GetActorEnableCollision()); }
			Campaign->OpenApproachRoute(Approach, bNextIsBoss);
			const AActor* Gate = Campaign->FindRoomMarker(Approach.GetRoomTag(TEXT("ExitDoor")));
			TestTrue(TEXT("Practice clear opens its gate"), Gate && !Gate->GetActorEnableCollision());
			const AActor* Destination = bNextIsBoss ? Campaign->GetBossRoomEntry()
				: Campaign->GetApproachRoomEntry(Round.GetChamberApproach(Stage + 1));
			if (!Gate || !TestNotNull(TEXT("Destination beyond open gate"), Destination)) { return false; }
			FVector Start = Gate->GetActorLocation() - Gate->GetActorForwardVector() * 160.;
			Start.Z = Destination->GetActorLocation().Z;
			FHitResult Blocker;
			if (World->SweepSingleByChannel(Blocker, Start, Destination->GetActorLocation(), FQuat::Identity,
				ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), FCollisionQueryParams(NAME_None, false, Player)))
			{
				AddError(FString::Printf(TEXT("R%d stage %d: %s blocks the open gate to %s"),
					Index + 1, Stage + 1, *GetNameSafe(Blocker.GetActor()), *Destination->GetName()));
			}
			if (!bNextIsBoss)
			{
				const auto* Entry = Campaign->GetApproachRoomEntry(Round.GetChamberApproach(Stage + 1));
				if (!TestNotNull(TEXT("Next room entry"), Entry)) { return false; }
				if (EndDoor)
				{
					// The actor must stay visible to draw its moving panel. Collision switches immediately.
					TestFalse(TEXT("Far door is passable as soon as opening starts"), EndDoor->GetActorEnableCollision());
					static_cast<UActorComponent*>(Campaign)->TickComponent(0.2f, LEVELTICK_All, nullptr);
					TestTrue(TEXT("Lowering door is visible but passable"), !EndDoor->IsHidden() && !EndDoor->GetActorEnableCollision());
					Player->SetActorLocation((Gate->GetActorLocation() + EndDoor->GetActorLocation()) * 0.5);
					TestFalse(TEXT("Walking through the corridor does not trigger closure"), Campaign->TryEnterApproachRoom(Round, Stage + 1, Player));
					TestFalse(TEXT("Corridor midpoint keeps far door passable"), EndDoor->GetActorEnableCollision());
					static_cast<UActorComponent*>(Campaign)->TickComponent(0.21f, LEVELTICK_All, nullptr);
					TestTrue(TEXT("Fully lowered door stays hidden and passable"), EndDoor->IsHidden() && !EndDoor->GetActorEnableCollision());
				}
				Player->SetActorLocation(Entry->GetActorLocation());
				TestTrue(TEXT("The player enters the next practice room"),
					Campaign->TryEnterApproachRoom(Round, Stage + 1, Player));
				TestTrue(TEXT("Next practice room is ready"), Campaign->PrepareApproachRoom(Round, Stage + 1));
				if (EndDoor)
				{
					TestTrue(TEXT("Entry closes far door behind player"), !EndDoor->IsHidden() && EndDoor->GetActorEnableCollision());
					static_cast<UActorComponent*>(Campaign)->TickComponent(0.41f, LEVELTICK_All, nullptr);
					TestTrue(TEXT("Raised door remains visible and blocking"), !EndDoor->IsHidden() &&
						EndDoor->GetRootComponent()->IsVisible() && EndDoor->GetActorEnableCollision());
				}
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
		const int32 ExpectedTiers[] = {1, 3, 4, 2, 5};
		TestEqual(TEXT("Moving an encounter preserves its firing cadence"),
			Round.AttackFrequencyRound > 0 ? Round.AttackFrequencyRound : Index + 1, ExpectedTiers[Index]);
		TestEqual(TEXT("Reward stays with Explosion and Overload"), Round.bOfferChamberReward,
			Encounter == ERLChamberEncounter::Explosion || Encounter == ERLChamberEncounter::OverloadRally);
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

	auto* Cracks = Wall->FindComponentByClass<UInstancedStaticMeshComponent>();
	if (!TestNotNull(TEXT("Wall cracks"), Cracks)) { return false; }
	const int32 InitialCount = Cracks->GetInstanceCount();
	TestTrue(TEXT("Cracks visible before damage"), Cracks->IsVisible() && InitialCount > 0);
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
	TestFalse(TEXT("No floating cracks"), Cracks->IsVisible());
	Wall->RestoreHealth();
	TestTrue(TEXT("Reset restores initial cracks"), Cracks->IsVisible() && Cracks->GetInstanceCount() == InitialCount);
	Wall->HitByExplosion(WallLocation);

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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLShotChargeTest, "ReflectionLab.Combat.ShotCharge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLShotChargeTest::RunTest(const FString& Parameters)
{
	FRevisionWorld Context;
	auto* World = Context.World;
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	auto* Pool = World->GetSubsystem<URLEnemyPoolSubsystem>();
	const FTransform Transform(FRotator::ZeroRotator, FVector(0, 0, 100));
	for (const TCHAR* Path : {
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLEnemyCharacter.BP_RLEnemyCharacter_C"),
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLRobotMinion.BP_RLRobotMinion_C") })
	{
		auto* Class = LoadClass<ARLEnemyCharacter>(nullptr, Path);
		if (!TestNotNull(TEXT("Shooter class"), Class)) { return false; }
		auto* Enemy = Pool->AcquireEnemy(Class, Transform);
		if (!TestNotNull(TEXT("Shooter"), Enemy)) { return false; }
		auto* Sprite = Enemy->FindComponentByClass<UMaterialBillboardComponent>();
		auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
		if (!TestNotNull(TEXT("Charge material bound on shooter BP"), Sprite)) { return false; }
		Enemy->FindComponentByClass<URLEnemySpawnVisualComponent>()->CancelSpawn();
		Attack->StopFiring();
		Attack->PrepareShot(.5f);
		TestFalse(TEXT("No charge during cooldown"), Sprite->IsVisible());
		for (int32 i = 0; i < 5; ++i) { ++GFrameCounter; World->Tick(LEVELTICK_All, .05f); }
		TestTrue(TEXT("Charge during windup"), Sprite->IsVisible());
		Attack->OnShotSpawned.ExecuteIfBound();
		TestFalse(TEXT("Release hides charge"), Sprite->IsVisible());
		Attack->PrepareShot(.2f);
		Attack->StopFiring();
		TestFalse(TEXT("Interrupt hides charge"), Sprite->IsVisible());
		Attack->PrepareShot(.5f);
		Enemy->ReturnToPool();
		auto* Reused = Pool->AcquireEnemy(Class, Transform);
		TestTrue(TEXT("Same sprite reused"), Reused == Enemy && Reused->FindComponentByClass<UMaterialBillboardComponent>() == Sprite);
		for (int32 i = 0; i < 5; ++i) { ++GFrameCounter; World->Tick(LEVELTICK_All, .05f); }
		TestFalse(TEXT("Cancelled windup cannot reappear after reuse"), Sprite->IsVisible());
		Reused->ReturnToPool();
	}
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
	auto* Plating = Minion->FindComponentByClass<URLEnemyShieldComponent>();
	if (!Plating) { return false; }
	TestEqual(TEXT("Opening aim"), URLBossLaserComponent::HubAimTime(5), 2.f);
	TestEqual(TEXT("Ring phase aim"), URLBossLaserComponent::HubAimTime(4), 1.7f);
	TestEqual(TEXT("Double phase aim"), URLBossLaserComponent::HubAimTime(2), 1.4f);
	TestEqual(TEXT("Solo aim"), URLBossLaserComponent::HubAimTime(0), 1.4f);
	Minion->StartWithPracticeLaser();
	TestEqual(TEXT("Six layers"), Plating->RobotLayers(), 6);
	TestTrue(TEXT("Armor covers robot"), Plating->GetShieldRadius() >= 180.f);
	Plating->LockHub(true);
	Plating->HitRobotArmor(6, FVector::ForwardVector);
	TestEqual(TEXT("Linked hub retains armor"), Plating->RobotLayers(), 6);
	Plating->LockHub(false);
	Plating->HitRobotArmor(3, FVector::ForwardVector);
	TestEqual(TEXT("Friendly beam removes three"), Plating->RobotLayers(), 3);
	Plating->EmergencyBoost();
	Plating->EmergencyBoost();
	TestEqual(TEXT("Emergency boosts once"), Plating->RobotLayers(), 5);
	Plating->SetCooling(true);
	Plating->TryAbsorbReflectedProjectile(FVector::ForwardVector);
	TestEqual(TEXT("Cooling return removes three"), Plating->RobotLayers(), 2);
	TestTrue(TEXT("Bat can finish cooling armor"), Minion->ProvokeBatCounter());
	TestFalse(TEXT("Bat broke shield"), Plating->IsEmitterActive());
	Plating->ReceiveSupply();
	TestFalse(TEXT("Supply cannot instantly restore"), Plating->IsEmitterActive());
	Plating->InitRobotArmor();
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
	TestTrue(TEXT("Practice laser uses the room rules"), Laser->IsPractice());
	TestFalse(TEXT("Cannot restart an active telegraph"), Laser->RequestLaser());
	Laser->Cancel(true);
	TestTrue(TEXT("A provocation can cut the cooldown short"), Laser->RequestLaser());
	TestFalse(TEXT("A second request cannot queue another attack"), Laser->RequestLaser());
	TickLaser();
	TestTrue(TEXT("Provocation still telegraphs before firing"), Laser->IsPreparing());
	Minion->ReturnToPool();
	if (!TestEqual(TEXT("Reused minion"), Pool->AcquireEnemy(MinionClass, Transform),
		static_cast<ARLEnemyCharacter*>(Minion))) { return false; }
	FinishSpawn();
	TickLaser();
	TestFalse(TEXT("A boss summon does not inherit room rules"), Laser->IsPractice());
	TestFalse(TEXT("A boss summon has no grid armor"), Plating->IsGridRobot());
	TestFalse(TEXT("A boss summon cannot be provoked"), Laser->RequestLaser());
	auto* Armor = Minion->FindComponentByClass<URLEnemyShieldComponent>();
	if (!TestNotNull(TEXT("Shield component"), Armor)) { return false; }
	Armor->SetEmitter(true);
	Armor->Reinforce();
	for (int32 Hit = 0; Hit < 4; ++Hit)
	{
		Armor->TryAbsorbReflectedProjectile(FVector::ForwardVector);
		TestTrue(TEXT("Armored shooter survives four returned shots"), Armor->IsEmitterActive());
	}
	Armor->TryAbsorbReflectedProjectile(FVector::ForwardVector);
	TestFalse(TEXT("Fifth return breaks grid armor"), Armor->IsEmitterActive());
	Armor->SetEmitter(true);
	Armor->Reinforce();
	Armor->SetGridState(false, false);
	Armor->TryAbsorbReflectedProjectile(FVector::ForwardVector);
	TestTrue(TEXT("First fallback hit"), Armor->IsEmitterActive());
	Armor->TryAbsorbReflectedProjectile(FVector::ForwardVector);
	TestFalse(TEXT("Second fallback hit"), Armor->IsEmitterActive());
	Armor->SetEmitter(true);
	Armor->Reinforce();
	Armor->DisruptSupply(FVector::ForwardVector);
	TestFalse(TEXT("Laser breaks armor immediately"), Armor->IsEmitterActive());
	Minion->ReturnToPool();
	if (!Pool->AcquireEnemy(MinionClass, Transform)) { return false; }
	FinishSpawn();
	Armor->SetEmitter(true);
	Armor->TryAbsorbReflectedProjectile(FVector::ForwardVector);
	TestFalse(TEXT("No armor on reuse"), Armor->IsEmitterActive());
	Armor->InitLaserGuard();
	Armor->TryAbsorbReflectedProjectile(FVector::ForwardVector);
	TestTrue(TEXT("Guard resists reflected shots"), Armor->IsEmitterActive());
	Armor->DisruptSupply(FVector::ForwardVector);
	TestFalse(TEXT("Beam removes guard shield"), Armor->IsEmitterActive());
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
	ARLExplosiveLaserLanes* Lanes = nullptr;
	for (TActorIterator<ARLExplosiveLaserLanes> It(World); It; ++It) { Lanes = *It; }
	if (!TestNotNull(TEXT("R01 contains the laser lanes"), Lanes)) { return false; }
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

	TestNull(TEXT("No boss-room supply turret"), Chamber->EncounterTurret.Get());
	const auto CheckCoreBombs = [&](int32 Expected)
	{
		TArray<ARLProjectile*> Bombs;
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->GetOwner() == Boss && It->IsExplosive()) { Bombs.Add(*It); }
		}
		TestEqual(TEXT("Live core bombs"), Bombs.Num(), Expected);
		for (auto* Bomb : Bombs)
		{
			const FVector Aim = (Reflector->GetActorLocation() - Bomb->GetActorLocation()).GetSafeNormal2D();
			TestTrue(TEXT("Core targets the player"), Aim.Dot(Bomb->GetActorForwardVector()) > 0.999);
			TestTrue(TEXT("Core bomb speed"), FMath::IsNearlyEqual(Bomb->GetTravelSpeed(), 820.f, 0.1f));
			TestTrue(TEXT("Core bomb can be parried"), Bomb->Reflect(Reflector, Reflector, -Aim, FRLProjectileReflectionParams()));
			Pool->ReleaseProjectile(Bomb);
		}
	};
	const float InitialTime = Chamber->Elapsed;
	const float FirstVolley = Chamber->NextExplosiveVolley;
	Chamber->Elapsed = FirstVolley + 0.01f;
	Chamber->UpdateExplosiveBoss();
	CheckCoreBombs(1);
	Chamber->UpdateExplosiveBoss();
	CheckCoreBombs(0);
	// The laser assertions below use the original encounter clock.
	Chamber->Elapsed = InitialTime;
	Chamber->NextExplosiveVolley = FirstVolley;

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
	Parts.Sort([Boss](const ARLExplosiveBossPart& A, const ARLExplosiveBossPart& B)
	{
		return FVector::DotProduct(A.GetActorLocation() - B.GetActorLocation(), Boss->GetActorRightVector()) < 0;
	});
	Parts[0]->HitByNormalProjectile(Parts[0]->GetActorLocation());
	TestEqual(TEXT("Ordinary returns do not damage modules"), Parts[0]->GetRemainingHealth(), 60);

	auto* Definition = NewObject<URLProjectileDefinitionDataAsset>();
	Definition->Behavior = ERLProjectileBehavior::Explosive;
	Definition->ExplosionDamage = 1;
	// Exercise overlapping hits even when the mounts span the full arena.
	Definition->ReflectedExplosionRadius = FVector::Dist2D(Parts[0]->GetActorLocation(), Parts[1]->GetActorLocation()) * 0.7f;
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
	TestEqual(TEXT("Hostile blast leaves modules intact"), Parts[0]->GetRemainingHealth(), 60);
	TestTrue(TEXT("Core starts shielded"), Boss->IsShieldEmitterActive());
	auto* Health = Boss->FindComponentByClass<URLHealthComponent>();
	Health->InitializeHealth(10.0f);
	const FVector AimedBlast = FMath::Lerp(Parts[0]->GetActorLocation(), Parts[1]->GetActorLocation(), 0.35);
	Explode(AimedBlast, true);
	TestEqual(TEXT("An overlapping blast damages the closer module"), Parts[0]->GetRemainingHealth(), 50);
	TestEqual(TEXT("That blast leaves the second module intact"), Parts[1]->GetRemainingHealth(), 60);
	Explode(AimedBlast, true);
	for (int32 Hit = 2; Hit < 5; ++Hit) { Explode(AimedBlast, true); }
	TestEqual(TEXT("Five blasts leave one hit of health"), Parts[0]->GetRemainingHealth(), 10);
	TestTrue(TEXT("Five blasts leave the core shielded"), Boss->IsShieldEmitterActive());
	Explode(AimedBlast, true);
	TestEqual(TEXT("The sixth blast breaks the part"), Parts[0]->GetRemainingHealth(), 0);
	TestFalse(TEXT("The destroyed part no longer blocks"), Parts[0]->GetCollisionComponent()->IsCollisionEnabled());
	TestTrue(TEXT("Breaking one part exposes the core"), Chamber->IsExplosiveBossExposed());
	const auto HasStars = [&]()
	{
		for (TActorIterator<ARLExplosiveBossStaggerVisual> It(World); It; ++It)
		{
			if (IsValid(*It) && It->GetOwner() == Boss) { return true; }
		}
		return false;
	};
	TestTrue(TEXT("Stars mark the damage window"), HasStars());
	TestFalse(TEXT("The boss shield is disabled during exposure"), Boss->IsShieldEmitterActive());
	const FVector BossLocation = Boss->GetActorLocation();
	const FVector TowardBoss = (BossLocation - Reflector->GetActorLocation()).GetSafeNormal2D();
	TestTrue(TEXT("R01 bat target includes the optic radius"), Boss->GetBatTargetRadius() >= 130.f);
	Reflector->SetActorLocation(BossLocation - TowardBoss * 400.0);
	Reflector->SetActorRotation(TowardBoss.Rotation());
	TestFalse(TEXT("A swing outside melee range misses"), Chamber->TryStrikeExplosiveBoss(Reflector));
	Reflector->SetActorLocation(BossLocation - TowardBoss * 320.0);
	Reflector->SetActorRotation((-TowardBoss).Rotation());
	TestFalse(TEXT("A swing facing away misses"), Chamber->TryStrikeExplosiveBoss(Reflector));
	Reflector->SetActorRotation(TowardBoss.Rotation());
	TestEqual(TEXT("Ordinary damage cannot hurt the exposed core"), Boss->TakeDamage(1, FDamageEvent(), Controller, Reflector), 0.0f);
	TestTrue(TEXT("A swing at 320 reaches the exposed optic"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestEqual(TEXT("The bat removes two HP"), Health->GetCurrentHealth(), 8.0f);
	TestTrue(TEXT("The core stays exposed below the damage cap"), Chamber->IsExplosiveBossExposed());
	for (int32 Hit = 0; Hit < 6; ++Hit) { Parts[2]->HitByExplosion(Parts[2]->GetActorLocation()); }
	TestEqual(TEXT("Stagger protects the other modules"), Parts[2]->GetRemainingHealth(), 60);
	TestTrue(TEXT("The final swing before the cap can apply partial damage"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestEqual(TEXT("One exposure is capped at a quarter of maximum HP"), Health->GetCurrentHealth(), 7.5f);
	TestFalse(TEXT("Reaching the cap ends the exposure immediately"), Chamber->IsExplosiveBossExposed());
	TestTrue(TEXT("The cap starts an invulnerable recovery"), Chamber->IsExplosiveBossRecovering());
	TestFalse(TEXT("Stars vanish at the damage cap"), HasStars());
	TestTrue(TEXT("The forming barrier starts transparent"), ShieldMesh->IsVisible() && ShieldOpacity() == 0.f);
	TestFalse(TEXT("No instant shield on the last hit"), Boss->IsShieldEmitterActive());
	TestEqual(TEXT("Recovery rejects direct damage"), Boss->TakeBatHit(1.f, Reflector), 0.f);
	const auto AdvanceEncounter = [Chamber](float Seconds)
	{
		static_cast<UActorComponent*>(Chamber)->TickComponent(Seconds, LEVELTICK_All, nullptr);
	};
	AdvanceEncounter(0.4f);
	TestTrue(TEXT("Half opacity halfway through recovery"), FMath::IsNearlyEqual(ShieldOpacity(), 0.06f));
	Parts[2]->HitByExplosion(Parts[2]->GetActorLocation());
	TestEqual(TEXT("Forming shield does not unlock part damage"), Parts[2]->GetRemainingHealth(), 60);
	AdvanceEncounter(0.35f);
	TestFalse(TEXT("Recovery denies follow-up strikes"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestFalse(TEXT("The shield still waits"), Boss->IsShieldEmitterActive());
	CheckCoreBombs(0);
	AdvanceEncounter(0.06f);
	TestTrue(TEXT("The shield returns after recovery"), Boss->IsShieldEmitterActive());
	const float FirstRepairDeadline = Chamber->Elapsed + 30.f;
	TestEqual(TEXT("A recovered shield stays at full opacity"), ShieldOpacity(), 0.12f);
	AdvanceShield(0.05f);
	TestFalse(TEXT("Swings beyond the cap deal no damage"), Chamber->TryStrikeExplosiveBoss(Reflector));
	using ESpecial = URLLinearChamberComponent::ESpecial;
	const float BeforePattern = Chamber->Elapsed;
	Chamber->SpecialIndex = 1;
	TestTrue(TEXT("At 75 percent the second pattern is focus fire"), Chamber->SelectSpecial() == ESpecial::Focus);
	Chamber->BeginSpecial(ESpecial::Focus, *Reflector);
	Chamber->UpdateSpecial(*Reflector);
	Chamber->Elapsed += 0.8f;
	Chamber->UpdateSpecial(*Reflector);
	TArray<ARLProjectile*> FocusShots;
	for (TActorIterator<ARLProjectile> It(World); It; ++It)
	{
		if (It->IsPoolActive() && It->GetOwner() == Boss) { FocusShots.Add(*It); }
	}
	TestEqual(TEXT("Only the three intact mounts fire"), FocusShots.Num(), 3);
	for (auto* Shot : FocusShots) { Pool->ReleaseProjectile(Shot); }
	Health->InitializeHealth(10.f, 5.f);
	TestTrue(TEXT("At half health the second pattern requests extra bombs"), Chamber->SelectSpecial() == ESpecial::Supply);
	Chamber->BeginSpecial(ESpecial::Supply, *Reflector);
	for (float Step : {0.5f, 0.16f, 0.49f, 0.49f})
	{
		Chamber->Elapsed += Step;
		Chamber->UpdateSpecial(*Reflector);
	}
	TestEqual(TEXT("Three bomb requests in one burst"), Chamber->SpecialShots, 3);
	CheckCoreBombs(3);
	TestTrue(TEXT("Normal bomb cadence restarts after supply"), Chamber->NextExplosiveVolley > Chamber->Elapsed);
	Health->InitializeHealth(10.f, 7.5f);
	Chamber->Elapsed = BeforePattern;
	Chamber->SpecialIndex = 0;
	AdvanceEncounter(6.03f);
	TestTrue(TEXT("The core remains shielded after early recovery"), Boss->IsShieldEmitterActive());
	TestFalse(TEXT("A close swing cannot hit the shielded core"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestEqual(TEXT("The first part is still broken"), Parts[0]->GetRemainingHealth(), 0);
	TestEqual(TEXT("A shielded core rejects damage"), Boss->TakeDamage(1, FDamageEvent(), nullptr, Reflector), 0.0f);
	for (int32 Hit = 0; Hit < 6; ++Hit) { Explode(PairCenter, true); }
	TestEqual(TEXT("A separate blast destroys the second module"), Parts[1]->GetRemainingHealth(), 0);
	TestFalse(TEXT("A shield that breaks during its fade hides and stops ticking"),
		ShieldMesh->IsVisible() || Shield->IsComponentTickEnabled());
	TestTrue(TEXT("A new exposure restores the damage allowance"), Chamber->TryStrikeExplosiveBoss(Reflector));
	AdvanceEncounter(3.00f);
	TestEqual(TEXT("First part stays destroyed"), Parts[0]->GetRemainingHealth(), 0);
	TestFalse(TEXT("Converted emitter stays nonblocking"), Parts[0]->GetCollisionComponent()->IsCollisionEnabled());
	TestFalse(TEXT("Second stagger remains active"), Boss->IsShieldEmitterActive());
	AdvanceEncounter(3.03f);
	TestTrue(TEXT("Timeout also starts recovery"), Chamber->IsExplosiveBossRecovering());
	TestFalse(TEXT("The timed-out core cannot be struck"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestFalse(TEXT("Stars vanish on timeout"), HasStars());
	TestFalse(TEXT("Shield collision waits through timed recovery"), Boss->IsShieldEmitterActive());
	TestTrue(TEXT("Timeout starts the visual fade"), ShieldMesh->IsVisible() && ShieldOpacity() > 0.f && ShieldOpacity() < 0.12f);
	AdvanceEncounter(0.8f);
	TestTrue(TEXT("The timed-out core restores its shield"), Boss->IsShieldEmitterActive());
	TInlineComponentArray<UBoxComponent*> Boxes(Lanes);
	if (!TestEqual(TEXT("Four editable lane boxes"), Boxes.Num(), 4)) { return false; }
	const auto* ArenaBounds = Chamber->FindRoomMarker(TEXT("RoomBounds"));
	if (!TestNotNull(TEXT("Boss arena bounds"), ArenaBounds)) { return false; }
	for (const UBoxComponent* Box : Boxes)
	{
		TestEqual(TEXT("Lane covers the full depth of the arena"), Box->GetScaledBoxExtent().Y,
			FMath::Abs(ArenaBounds->GetActorScale3D().Y) * 100.0);
	}
	auto* Target = World->SpawnActor<ARLPlayerCharacter>();
	if (!TestNotNull(TEXT("Laser test player"), Target)) { return false; }
	Target->GetHealthComponent()->InitializeHealth(10);
	Target->SetActorLocation(Lanes->GetActorTransform().TransformPosition(FVector(-812.5, 0, 96)));
	const float LaserStart = Chamber->Elapsed + 2.14f;
	Lanes->Update(LaserStart, Target, false, false);
	Lanes->Update(LaserStart + 1.15f, Target, false, false);
	TestEqual(TEXT("Charge is harmless"), Target->GetCurrentHealth(), 10.f);
	Lanes->Update(LaserStart + 1.25f, Target, false, false);
	TestEqual(TEXT("Simultaneous discharge at the A/B boundary hits once"), Target->GetCurrentHealth(), 9.f);
	Lanes->Update(LaserStart + 1.45f, Target, false, false);
	TestEqual(TEXT("Afterglow is harmless"), Target->GetCurrentHealth(), 9.f);
	Target->Destroy();
	const auto* PartCollider = Parts[2]->GetCollisionComponent();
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
	TestTrue(TEXT("Bomb sweep hits the intact part"), Impact.GetActor() == Parts[2]);
	TestTrue(TEXT("Bomb sweep hits the separate collider"), Impact.GetComponent() == PartCollider);
	TestEqual(TEXT("The part takes damage immediately on impact"), Parts[2]->GetRemainingHealth(), 50);
	TestTrue(TEXT("The bomb starts returning to the pool without waiting for its fuse"), ImpactShot->IsFadingOut());
	for (int32 Index : {2, 3})
	{
		for (int32 Hit = 0; Hit < 6; ++Hit) { Parts[Index]->HitByExplosion(Parts[Index]->GetActorLocation()); }
		TestTrue(TEXT("Each new break grants a stagger"), Chamber->IsExplosiveBossExposed());
		AdvanceEncounter(6.4f);
		TestEqual(TEXT("Only intact mounts allow the shield to reform"), ShieldMesh->IsVisible(), Index == 2);
		AdvanceEncounter(0.5f);
	}
	TestTrue(TEXT("Surviving the fourth stagger unlocks final phase"), Chamber->IsExplosiveBossFinal());
	const float ExpectedRepair = FMath::Min(FirstRepairDeadline, Chamber->Elapsed + 5.f);
	TestFalse(TEXT("Final core is vulnerable to returns"), Boss->RequiresBatHit() || Boss->IsShieldEmitterActive());
	TestTrue(TEXT("Final core accepts ordinary damage"), Boss->TakeDamage(1, FDamageEvent(), Controller, Reflector) > 0);
	TestTrue(TEXT("Final core accepts uncapped bat hits"), Boss->TakeBatHit(3, Reflector) > 2.5f);
	auto* Presentation = Boss->FindComponentByClass<URLExplosiveBossPresentationComponent>();
	if (!TestNotNull(TEXT("Explosive boss presentation"), Presentation)) { return false; }
	auto Lamps = Boss->GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("ReactorAlarm"));
	TestEqual(TEXT("Two gantry alarms installed"), Lamps.Num(), 2);
	TestTrue(TEXT("Final blows reached critical health"), Health->GetCurrentHealth() <= Health->GetMaxHealth()*0.25f);
	Presentation->UpdateMachinery(34.1f, *Reflector, nullptr, 0.f);
	TestTrue(TEXT("A warning lamp is lit at critical health"), Lamps.ContainsByPredicate([](const UActorComponent* Lamp)
	{
		return CastChecked<UStaticMeshComponent>(Lamp)->IsVisible();
	}));
	TInlineComponentArray<UParticleSystemComponent*> Vents(Boss);
	TestTrue(TEXT("A cooling vent activates at critical health"), Vents.ContainsByPredicate([](const UParticleSystemComponent* Vent)
	{
		return Vent->IsActive();
	}));
	TInlineComponentArray<UStaticMeshComponent*> Panels(Lanes);
	Panels.RemoveAll([](const UStaticMeshComponent* Panel) { return Panel->ComponentHasTag(TEXT("SpecialTelegraph")); });
	TestEqual(TEXT("Four converted emitters including panels and wings"), Panels.Num(), 16);
	AdvanceEncounter(2.1f);
	AdvanceEncounter(0.2f);
	TestTrue(TEXT("Final sweep starts with a visible warning"), Panels.ContainsByPredicate([](const UStaticMeshComponent* Mesh)
	{
		return Mesh->IsVisible() && Mesh->GetComponentScale().Y > 5;
	}));
	const float RepairCheckStart = Chamber->Elapsed;
	// Manually step the boss clock in the isolated test world. No world timers or player input.
	const auto ActiveShots = [World]()
	{
		int32 Count = 0;
		for (TActorIterator<ARLProjectile> It(World); It; ++It) { Count += It->IsPoolActive() ? 1 : 0; }
		return Count;
	};
	Chamber->CancelSpecial();
	const int32 BeforeFan = ActiveShots();
	Chamber->BeginSpecial(ESpecial::Fan, *Reflector);
	for (int32 Frame = 0; Frame < 34; ++Frame)
	{
		Chamber->Elapsed += 0.1f;
		Chamber->UpdateSpecial(*Reflector);
	}
	TestEqual(TEXT("Fan launches thirteen parryable shots"), ActiveShots() - BeforeFan, 13);
	TestTrue(TEXT("Fan ends"), Chamber->ActiveSpecial == ESpecial::None);
	Chamber->BeginSpecial(ESpecial::Rings, *Reflector);
	for (int32 Frame = 0; Frame < 34; ++Frame)
	{
		Chamber->Elapsed += 0.1f;
		Chamber->UpdateSpecial(*Reflector);
	}
	TestEqual(TEXT("Critical sequence tracks three independent rings"), Chamber->ExplosiveRings.Num(), 3);
	Chamber->CancelSpecial();
	for (ESpecial Attack : {ESpecial::Barrage, ESpecial::Cross, ESpecial::Pulse, ESpecial::Sweep})
	{
		auto* Victim = World->SpawnActor<ARLPlayerCharacter>();
		if (!TestNotNull(TEXT("Hazard target"), Victim)) { return false; }
		Victim->GetHealthComponent()->InitializeHealth(10);
		Victim->SetActorLocation(Boss->GetActorLocation() + Boss->GetActorForwardVector()*300);
		Chamber->BeginSpecial(Attack, *Victim);
		Chamber->Elapsed += 0.8f;
		Chamber->UpdateSpecial(*Victim);
		TestEqual(TEXT("Telegraph deals no damage"), Victim->GetHealthComponent()->GetCurrentHealth(), 10.f);
		TestFalse(TEXT("Special blocks lane volleys"), Lanes->Update(Chamber->Elapsed, Victim, false, true));
		Chamber->Elapsed += 0.25f;
		Chamber->UpdateSpecial(*Victim);
		Chamber->Elapsed += 1.4f;
		Chamber->UpdateSpecial(*Victim);
		TestEqual(TEXT("Impact or swept beam hits once"), Victim->GetHealthComponent()->GetCurrentHealth(), 9.f);
		Chamber->Elapsed += 1.4f;
		Chamber->UpdateSpecial(*Victim);
		TestTrue(TEXT("Hazard releases the attack slot"), Chamber->ActiveSpecial == ESpecial::None);
		Victim->Destroy();
	}
	// Resume the encounter clock after isolated hazard checks.
	Chamber->Elapsed = RepairCheckStart;
	AdvanceEncounter(ExpectedRepair - RepairCheckStart - 0.2f);
	TestEqual(TEXT("First emitter stays active until the repair delay"), Parts[0]->GetRemainingHealth(), 0);
	Reflector->SetActorLocation(Parts[0]->GetCollisionComponent()->Bounds.Origin);
	AdvanceEncounter(0.3f);
	TestEqual(TEXT("Repair waits until the player clears the mount"), Parts[0]->GetRemainingHealth(), 0);
	Reflector->SetActorLocation(BossLocation - TowardBoss * 320.0);
	const float RemainingHP = Health->GetCurrentHealth();
	AdvanceEncounter(0.05f);
	TestFalse(TEXT("Repair ends the empty rack phase"), Chamber->IsExplosiveBossFinal());
	TestTrue(TEXT("Core shield returns"), Boss->IsShieldEmitterActive() && Boss->RequiresBatHit());
	TestEqual(TEXT("Repair does not heal the core"), Health->GetCurrentHealth(), RemainingHP);
	TestEqual(TEXT("Oldest mount has full HP"), Parts[0]->GetRemainingHealth(), 60);
	TestTrue(TEXT("Repaired collider is enabled"), Parts[0]->GetCollisionComponent()->IsCollisionEnabled());
	TestEqual(TEXT("Other emitters stay broken"), Parts[1]->GetRemainingHealth(), 0);
	TestEqual(TEXT("Repair removes only the matching laser"), Panels.FilterByPredicate([](const UStaticMeshComponent* Mesh)
	{
		return IsValid(Mesh);
	}).Num(), 12);
	for (int32 Hit = 0; Hit < 6; ++Hit) { Explode(Parts[0]->GetActorLocation(), true); }
	TestTrue(TEXT("Rebreaking a repaired mount grants another stagger"), Chamber->IsExplosiveBossExposed());
	AdvanceEncounter(6.9f);
	TestTrue(TEXT("Rebroken mount converts to a laser again"), Chamber->IsExplosiveBossFinal());
	Chamber->BeginSpecial(ESpecial::Cross, *Reflector);
	Chamber->UpdateSpecial(*Reflector);
	Chamber->ClearEncounter();
	TestFalse(TEXT("Cleanup ends final phase"), Chamber->IsExplosiveBossFinal());
	TestNull(TEXT("Cleanup removes emitter visuals"), Lanes->FindComponentByClass<UStaticMeshComponent>());
	TestTrue(TEXT("Cleanup removes gantry alarms"), Boss->GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("ReactorAlarm")).IsEmpty());
	for (const ARLExplosiveBossPart* Part : Parts)
	{
		if (!TestTrue(TEXT("A child actor survives encounter cleanup"), IsValid(Part))) { return false; }
		TestTrue(TEXT("Inactive parts are hidden"), Part->IsHidden());
		TestFalse(TEXT("Inactive parts do not block"), Part->GetCollisionComponent()->IsCollisionEnabled());
	}
	Chamber->BeginEncounter(ERLChamberEncounter::Explosion, Boss);
	TestTrue(TEXT("A new encounter clears repair deadlines"), !Chamber->PartRepairTimes.ContainsByPredicate([](float Time) { return Time > 0.f; }));
	for (const ARLExplosiveBossPart* Part : Parts)
	{
		TestFalse(TEXT("Re-entering shows the original child actor"), Part->IsHidden());
		TestTrue(TEXT("Re-entering enables the original collider"), Part->GetCollisionComponent()->IsCollisionEnabled());
		TestEqual(TEXT("Re-entering restores the original part health"), Part->GetRemainingHealth(), 60);
	}
	for (int32 Hit = 0; Hit < 6; ++Hit) { Explode(Parts[1]->GetActorLocation(), true); }
	AdvanceEncounter(6.9f);
	AdvanceEncounter(29.9f);
	TestEqual(TEXT("A single emitter remains converted for thirty seconds"), Parts[1]->GetRemainingHealth(), 0);
	AdvanceEncounter(0.2f);
	TestEqual(TEXT("A single broken mount recovers without breaking the others"), Parts[1]->GetRemainingHealth(), 60);
	for (int32 Hit = 0; Hit < 6; ++Hit) { Explode(Parts[1]->GetActorLocation(), true); }
	TestEqual(TEXT("Second destruction removes the repaired mount"), Parts[1]->GetRemainingHealth(), 0);
	TestTrue(TEXT("Second destruction reopens the core"), Chamber->IsExplosiveBossExposed());
	Reflector->SetActorLocationAndRotation(Boss->GetActorLocation() + Boss->GetActorForwardVector()*320,
		(-Boss->GetActorForwardVector()).Rotation());
	FHitResult RepeatHit;
	FCollisionQueryParams Sight(SCENE_QUERY_STAT(RepeatStrike), false, Reflector);
	Sight.AddIgnoredActor(Boss);
	FHitResult Blocker;
	World->LineTraceSingleByChannel(Blocker, Reflector->GetActorLocation(), Boss->GetActorLocation(), ECC_WorldStatic, Sight);
	TestNotNull(TEXT("A fan projectile crosses the repeat swing"), Cast<ARLProjectile>(Blocker.GetActor()));
	auto* Wall = World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Wall->SetActorLocation(Boss->GetActorLocation() + Boss->GetActorForwardVector()*160);
	TestFalse(TEXT("A real wall behind the projectile still blocks the swing"), Boss->TryGetBatHit(*Reflector, RepeatHit));
	Box->DestroyComponent();
	Wall->Destroy();
	TestTrue(TEXT("Core is in reach after repair"), Boss->TryGetBatHit(*Reflector, RepeatHit));
	TestTrue(TEXT("Remaining HP can be depleted during a repeat stagger"), Chamber->TryStrikeExplosiveBoss(Reflector));
	TestTrue(TEXT("The repeat stagger can finish the boss"), Health->IsDead());
	return true;
}
#endif
