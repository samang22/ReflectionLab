#if WITH_DEV_AUTOMATION_TESTS

#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/Components/RLTwinReactorComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/RLPlayerCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLTwinCoreTest, "ReflectionLab.Campaign.TwinCores",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLTwinCoreTest::RunTest(const FString& Parameters)
{
	const auto Settings = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->EndPlay(EEndPlayReason::Quit); World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL Url(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(Url);
	World->InitializeActorsForPlay(Url);
	World->BeginPlay();

	auto* Controller = World->SpawnActor<APlayerController>();
	UClass* PlayerClass = LoadClass<ARLPlayerCharacter>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Player/BP_RLPlayerCharacter.BP_RLPlayerCharacter_C"));
	auto* Player = PlayerClass ? World->SpawnActor<ARLPlayerCharacter>(
		PlayerClass, FVector(-1100, 0, 100), FRotator::ZeroRotator) : nullptr;
	auto* EnemyPool = World->GetSubsystem<URLEnemyPoolSubsystem>();
	auto* ProjectilePool = World->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!TestNotNull(TEXT("Controller"), Controller) || !TestNotNull(TEXT("Player"), Player) ||
		!TestNotNull(TEXT("Enemy pool"), EnemyPool) || !TestNotNull(TEXT("Projectile pool"), ProjectilePool))
	{
		return false;
	}
	Controller->Possess(Player);
	Player->GetCharacterMovement()->DisableMovement();
	if (!TestEqual(TEXT("The practice encounter can find the possessed player"), UGameplayStatics::GetPlayerPawn(World, 0),
		static_cast<APawn*>(Player))) { return false; }
	auto* Type = LoadClass<ARLCrossReturnBoss>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLCrossReturnBoss.BP_RLCrossReturnBoss_C"));
	auto* Material = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/ReflectionLab/Art/Materials/Enemies/M_BossChargeDecal.M_BossChargeDecal"));
	if (!Type || !Material) { return false; }
	auto Acquire = [&](double Y)
	{
		return Cast<ARLCrossReturnBoss>(EnemyPool->AcquireEnemy(Type, FTransform(FVector(-500,Y,100))));
	};
	auto WaitForSpawn = [&](ARLCrossReturnBoss* A, ARLCrossReturnBoss* B)
	{
		for (int32 Step=0; Step<100 && (A->IsSpawning() || B->IsSpawning()); ++Step)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, .05f);
		}
		return TestFalse(TEXT("Spawn completed"), A->IsSpawning() || B->IsSpawning());
	};
	auto* Runner = Acquire(500);
	auto* Gun = Acquire(-500);
	if (!Runner || !Gun) { return false; }
	Runner->HealthComponent->InitializeHealth(320.f);
	Runner->LinkTwin(*Gun, true, Material);
	Gun->LinkTwin(*Runner, false, Material);
	if (!TestTrue(TEXT("Both reactor rigs deploy"), Runner->Reactor->IsDeployed() && Gun->Reactor->IsDeployed())) { return false; }
	TestTrue(TEXT("Spawn ring halves share their center"), Runner->Reactor->Parts.Last()->GetComponentLocation().Equals(
		Gun->Reactor->Parts.Last()->GetComponentLocation(), .1));
	const auto CheckSize = [this](const ARLCrossReturnBoss& Unit)
	{
		TestTrue(TEXT("Both roles retain authored rig scale"), Unit.Reactor->GetRelativeScale3D().Equals(FVector(1.5)));
		TestTrue(TEXT("Barrier follows larger body"), FMath::IsNearlyEqual(Unit.ShieldCollision->GetScaledSphereRadius(), 148.5f));
		const auto* Foot = Unit.Reactor->Parts[8].Get();
		const double Sole = Foot->GetComponentLocation().Z - Foot->GetComponentScale().Z * 14.;
		const double Floor = Unit.GetActorLocation().Z - Unit.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		TestTrue(TEXT("Idle sole stays on the floor"), FMath::IsNearlyEqual(Sole, Floor, .1));
	};
	const double SpawnHeight = Runner->Reactor->Parts[0]->GetRelativeLocation().Z;
	if (!WaitForSpawn(Runner,Gun)) { return false; }
	TestTrue(TEXT("Starts crouched, rises to combat height"), SpawnHeight < Runner->Reactor->Parts[0]->GetRelativeLocation().Z - 30.);
	for (auto* Unit : {Runner, Gun})
	{
		CheckSize(*Unit);
		TestFalse(TEXT("No visible mannequin"), Unit->GetMesh()->IsVisible());
		TestTrue(TEXT("Rig reaches its collision root"), Unit->Reactor->GetRelativeLocation().IsNearlyZero());
		for (const auto& Part : Unit->Reactor->Parts)
		{
			TestTrue(TEXT("Cosmetic joint only"), Part && Part->GetStaticMesh() && !Part->IsCollisionEnabled());
		}
	}
	TestTrue(TEXT("Distinct torso models"), Runner->Reactor->Parts[0]->GetStaticMesh() != Gun->Reactor->Parts[0]->GetStaticMesh());
	TStrongObjectPtr<URLProjectileDefinitionDataAsset> TestDefinition(NewObject<URLProjectileDefinitionDataAsset>());
	auto* NormalDefinition = TestDefinition.Get();
	NormalDefinition->FadeOutDuration = 0.f;
	auto* ProjectileType = LoadClass<ARLProjectile>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Projectiles/BP_RLProjectile.BP_RLProjectile_C"));
	if (!TestNotNull(TEXT("Live projectile class"), ProjectileType)) { return false; }
	const auto FireReflectedFrom = [&](ARLEnemyCharacter& Origin)
	{
		const FTransform Spawn(FRotator::ZeroRotator, FVector(-400, 0, 100));
		auto* Shot = ProjectilePool->AcquireProjectile(ProjectileType, Spawn, &Origin, &Origin);
		if (Shot)
		{
			Shot->InitializeFromDefinition(NormalDefinition, Player);
			TestTrue(TEXT("Shot reflected"), Shot->Reflect(Player, Player, FVector::ForwardVector, {}));
		}
		return Shot;
	};
	auto ReturnShot = [&](ARLCrossReturnBoss* From, ARLCrossReturnBoss* To)
	{
		auto* Shot = FireReflectedFrom(*From);
		if (TestNotNull(TEXT("Acquire shot"), Shot)) { Shot->GetContactComponent()->ResolveProjectileContact(To); }
	};
	// Aim into the other twin, then sidestep only after seeing the fixed warning.
	auto Advance = [&](int32 Steps)
	{
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, .05f);
		}
	};
	Runner->GetCharacterMovement()->DisableMovement();
	Gun->GetCharacterMovement()->DisableMovement();
	Runner->SetActorLocation(FVector(0, 0, 100));
	Gun->SetActorLocation(FVector(-1450, 0, 100));
	Player->SetActorLocation(FVector(-500, 400, 100));
	Runner->Dash->Settings->PreparationDuration = 1.f;
	if (!TestTrue(TEXT("Start baited rush"), Runner->Dash->StartShieldCharge())) { return false; }
	Advance(4);
	TestTrue(TEXT("Runner folds for charge"), Runner->Reactor->Fold > .6f);
	TestFalse(TEXT("Off-axis aim misses the gun"), Runner->Dash->IsPartnerInPath());
	Advance(10);
	TestFalse(TEXT("Full preparation window tracks the player"), Runner->Dash->IsDirectionLocked());
	Player->SetActorLocation(FVector(-500, 0, 100));
	Advance(7);
	TestTrue(TEXT("Locked warning gives a sidestep window"), Runner->Dash->IsDirectionLocked() && Runner->IsWindingUp());
	TestTrue(TEXT("Preview predicts the gunner impact"), Runner->Dash->IsPartnerInPath());
	const FVector LockPoint = Runner->Preview->GetComponentLocation();
	if (!TestTrue(TEXT("Locked guide replaces the yellow decal"), !Runner->Preview->IsVisible() &&
		!Runner->Dash->DashGuide.IsEmpty() && Runner->Dash->DashGuide.Last()->IsVisible())) { return false; }
	Player->SetActorLocation(FVector(-500, 400, 100));
	Advance(15);
	TestTrue(TEXT("No movement during warning"), Runner->Dash->IsDirectionLocked() && Runner->GetActorLocation().Equals(FVector(0,0,100),.1));
	TestTrue(TEXT("Sidestep does not redirect locked path"), Runner->Preview->GetComponentLocation().Equals(LockPoint,.1));
	Advance(4);
	TestTrue(TEXT("Dash begins after the hold"), Runner->Dash->IsCharging() && Runner->GetActorLocation().X < 0.);
	TestFalse(TEXT("Guide clears at launch"), Runner->Preview->IsVisible() || Runner->Dash->DashGuide[0]->IsVisible());
	Advance(14);
	TestFalse(TEXT("Impact ends rush"), Runner->Dash->IsActive());
	TestEqual(TEXT("Impact costs runner a barrier point"), Runner->GetBarrierHits(), 2);
	TestEqual(TEXT("Impact costs gun a barrier point"), Gun->GetBarrierHits(), 2);
	TestTrue(TEXT("Both interrupted on contact"), Runner->InterruptedLeft > 1.f && Gun->InterruptedLeft > 1.f);
	// The same line must stop at a standing player but pass through an invulnerable roll.
	for (bool bRoll : {false, true})
	{
		Runner->RestoreBarrier();
		Gun->RestoreBarrier();
		Runner->SetActorLocation(FVector(0, 0, 100));
		Player->SetActorLocation(FVector(-500, 0, 100));
		if (!TestTrue(TEXT("Start contact rush"), Runner->Dash->StartShieldCharge())) { return false; }
		Advance(40);
		const float Before = Player->GetCurrentHealth();
		if (bRoll)
		{
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			TestTrue(TEXT("Dodge starts"), Player->GetDodgeRollComponent()->TryStartRoll(FVector::ForwardVector));
			Player->GetCharacterMovement()->DisableMovement();
		}
		Advance(16);
		TestEqual(TEXT("Only roll avoids body damage"), Player->GetCurrentHealth() == Before, bRoll);
		TestEqual(TEXT("Only roll lets the runner reach the gunner"), Gun->GetBarrierHits(), bRoll ? 2 : 3);
		Runner->Dash->Cancel();
		Player->GetDodgeRollComponent()->StopRoll();
	}
	Runner->RestoreBarrier();
	Gun->RestoreBarrier();
	Runner->SetActorLocation(FVector(-500,500,100));
	Gun->SetActorLocation(FVector(-500,-500,100));
	Player->SetActorLocation(FVector(-1100,0,100));
	Gun->VolleyLeft = 2;
	ReturnShot(Gun, Gun);
	TestEqual(TEXT("Invalid return leaves volley alone"), Gun->VolleyLeft, 2);
	ReturnShot(Runner, Gun);
	TestEqual(TEXT("Valid return cancels the volley"), Gun->VolleyLeft, 0);
	TestTrue(TEXT("Non-breaking hit interrupts"), Gun->InterruptedLeft > 0.f && Gun->GetBarrierHits() == 2);
	Gun->RestoreBarrier();
	TestEqual(TEXT("Self returns ignored"), Gun->GetBarrierHits(), 3);
	TestEqual(TEXT("No early bat damage"), Runner->TakeBatHit(4.f, Player), 0.f);
	if (!TestTrue(TEXT("Prepare dash"), Runner->Dash->StartShieldCharge())) { return false; }
	Advance(22);
	TestTrue(TEXT("Fixed warning is still interruptible"), Runner->Dash->IsDirectionLocked());
	ReturnShot(Gun, Runner);
	TestFalse(TEXT("Dash interrupted"), Runner->Dash->IsActive());
	Advance(1);
	TestFalse(TEXT("Interrupted dash clears warning"), Runner->Preview->IsVisible() || Runner->Dash->DashGuide[0]->IsVisible());
	TestEqual(TEXT("Interrupt counts twice"), Runner->GetBarrierHits(), 1);
	// Subsequent combat steps call UpdateTwins directly, without ticking the presentation.
	Advance(4);
	TestTrue(TEXT("Interrupted runner releases the charge pose"), FMath::IsNearlyZero(Runner->Reactor->Fold));
	ReturnShot(Gun, Runner);
	TestFalse(TEXT("First shield breaks"), Runner->IsShieldEmitterActive());
	TestEqual(TEXT("Single break still protected"), Runner->TakeBatHit(4.f, Player), 0.f);
	// Strike just before the exposed runner's scheduled shot.
	Runner->UpdateTwins(.58f, NormalDefinition);
	TestTrue(TEXT("Bat interrupts the exposed attacker"), Runner->TryBatBackflow());
	Runner->UpdateTwins(.60f, NormalDefinition);
	if (!TestTrue(TEXT("Visible supply line"), Runner->TransferSegments.Num() > 2 && Runner->TransferSegments[0]->IsVisible())) { return false; }
	auto PointsToward = [&](const ARLCrossReturnBoss* Target)
	{
		const auto* Arm = Runner->TransferSegments[1].Get();
		return Arm->IsVisible() && FVector::DotProduct(Arm->GetForwardVector(), Target->GetActorLocation() - Arm->GetComponentLocation()) > 0.;
	};
	TestTrue(TEXT("Orange feeds broken cyan"), PointsToward(Runner));
	TestFalse(TEXT("Visual has no collision"), Runner->TransferSegments[0]->IsCollisionEnabled());
	auto RunnerHasShot = [&]()
	{
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && !It->IsReflected() && It->WasLaunchedBy(Runner)) { return true; }
		}
		return false;
	};
	TestFalse(TEXT("No shot during bat follow-up window"), RunnerHasShot());
	Runner->UpdateTwins(.06f, NormalDefinition);
	TestTrue(TEXT("Exposed runner resumes firing after a pause"), RunnerHasShot());
	Runner->UpdateTwins(3.78f, NormalDefinition);
	TestEqual(TEXT("Timeout restores broken shield"), Runner->GetBarrierHits(), 3);
	TestFalse(TEXT("Repair hides supply"), Runner->TransferSegments[0]->IsVisible());
	TestEqual(TEXT("Backflow damage survives repair of the other twin"), Gun->GetBarrierHits(), 2);
	Gun->RestoreBarrier();
	// Exercise the actual melee overlap, angle check and result used for bat follow-ups.
	for (int32 I = 0; I < 3; ++I) { ReturnShot(Gun, Runner); }
	Player->SetActorLocationAndRotation(Runner->GetActorLocation() - FVector(160, 0, 0), FRotator::ZeroRotator);
	auto Swing = [&]()
	{
		bool bCounter = false;
		FHitResult Hit;
		return Player->GetParryComponent()->TryStrikeNearbyEnemies(*Player, Runner, false, bCounter, Hit);
	};
	Runner->UpdateTwins(.38f, NormalDefinition);
	const float BeforeFirstHit = Runner->GetRepairSeconds();
	TestTrue(TEXT("Backflow counts as a bat hit"), Swing());
	TestEqual(TEXT("First strike leaves the repair deadline intact"), Runner->GetRepairSeconds(), BeforeFirstHit);
	TestEqual(TEXT("Backflow hits donor only"), Gun->GetBarrierHits(), 2);
	TestTrue(TEXT("Backflow arrows point to the gun"), PointsToward(Gun));
	Runner->UpdateTwins(.26f, NormalDefinition);
	TestTrue(TEXT("Supply resumes after pulse"), PointsToward(Runner));
	Runner->UpdateTwins(.12f, NormalDefinition);
	const float BeforeFollowUp = Runner->GetRepairSeconds();
	TestTrue(TEXT("Second bat strike"), Swing());
	TestEqual(TEXT("Follow-up leaves the repair deadline intact"), Runner->GetRepairSeconds(), BeforeFollowUp);
	Runner->UpdateTwins(.38f, NormalDefinition);
	TestTrue(TEXT("Second swing refreshes stun on the struck twin"), Runner->InterruptedLeft > 0.f);
	TestTrue(TEXT("Volley still delayed after original stun expired"), Runner->ShotDelay > 0.f && Runner->ShotDelay < .3f);
	TestTrue(TEXT("Third bat strike"), Swing());
	TestEqual(TEXT("Backflow opens both"), Gun->GetStaggerSeconds(), 7.f);
	const double BeforeStagger = Runner->Reactor->Parts[0]->GetRelativeLocation().Z;
	Runner->Reactor->UpdateRig(.3f);
	TestTrue(TEXT("Runner slumps during shared stagger"), Runner->Reactor->Parts[0]->GetRelativeLocation().Z < BeforeStagger - 25.);
	TestEqual(TEXT("No health damage on opening swing"), Runner->HealthComponent->GetCurrentHealth(), 320.f);
	Runner->UpdateTwins(7.1f, NormalDefinition);
	TestFalse(TEXT("Cannot backflow during recovery"), Swing());
	Runner->UpdateTwins(.81f, NormalDefinition);
	Player->SetActorLocation(FVector(-1100,0,100));
	auto Open = [&]()
	{
		for (int32 I=0; I<3; ++I) { ReturnShot(Runner,Gun); }
		TestTrue(TEXT("Cyan feeds broken orange"), PointsToward(Gun));
		for (int32 I=0; I<3; ++I) { ReturnShot(Gun,Runner); }
		TestFalse(TEXT("Stagger hides supply"), Runner->TransferSegments[0]->IsVisible());
		TestEqual(TEXT("Shared stagger"), Gun->GetStaggerSeconds(), 7.f);
	};
	Open();
	for (TActorIterator<ARLProjectile> It(World); It; ++It)
	{
		TestFalse(TEXT("Hostile rounds cleared"), It->IsPoolActive() && !It->IsReflected());
	}
	Runner->UpdateTwins(7.01f, NormalDefinition);
	TestEqual(TEXT("Recovery invulnerable"), Gun->TakeBatHit(4.f,Player), 0.f);
	Runner->UpdateTwins(.81f, NormalDefinition);
	TestTrue(TEXT("Both barriers return"), Gun->IsShieldEmitterActive() && Runner->IsShieldEmitterActive());
	Open();
	Gun->TakeBatHit(4.f,Player);
	Runner->TakeBatHit(100.f,Player);
	TestEqual(TEXT("Shared cap"), Gun->HealthComponent->GetCurrentHealth(), 240.f);
	TestEqual(TEXT("Mirrored health"), Runner->HealthComponent->GetCurrentHealth(), 240.f);
	TestEqual(TEXT("Cap ends stagger"), Runner->GetStaggerSeconds(), 0.f);
	Runner->StopTwins();
	EnemyPool->ReleaseEnemy(Gun);
	EnemyPool->ReleaseEnemy(Runner);
	Runner = Acquire(500);
	Gun = Acquire(-500);
	if (!Runner || !Gun) { return false; }
	Runner->HealthComponent->InitializeHealth(320.f);
	Runner->LinkTwin(*Gun, true, Material);
	Gun->LinkTwin(*Runner, false, Material);
	if (!WaitForSpawn(Runner,Gun)) { return false; }
	TestEqual(TEXT("Fresh attempt"), Runner->GetRecoverySeconds(), 0.f);
	CheckSize(*Runner);
	CheckSize(*Gun);
	for (int32 Cycle=0; Cycle<4; ++Cycle)
	{
		Open();
		Gun->TakeBatHit(100.f,Player);
		if (Cycle<3) { Runner->UpdateTwins(.81f,NormalDefinition); }
	}
	TestFalse(TEXT("Both defeated"), Gun->IsPoolActive() || Runner->IsPoolActive());
	TestFalse(TEXT("Pooled rigs stop ticking"), Gun->Reactor->IsDeployed() || Runner->Reactor->IsDeployed());
	int32 CollapseCount = 0;
	for (TActorIterator<ARLTwinReactorCollapse> It(World); It; ++It) { ++CollapseCount; }
	TestEqual(TEXT("Exactly one joint collapse"), CollapseCount, 1);
	for (int32 I=0; I<24; ++I) { ++GFrameCounter; World->Tick(LEVELTICK_All,.05f); }
	TestFalse(TEXT("No remaining collapse actor"), !!TActorIterator<ARLTwinReactorCollapse>(World));
	return true;
}
#endif
