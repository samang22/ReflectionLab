#if WITH_DEV_AUTOMATION_TESTS

#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/Components/RLTwinReactorComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLRingAttackPoolSubsystem.h"
#include "Player/Components/RLHitRecoveryComponent.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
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
	auto* Rings = World->GetSubsystem<URLRingAttackPoolSubsystem>();
	if (!TestNotNull(TEXT("Ring pool"), Rings)) { return false; }
	auto* RingData = NewObject<URLRingAttackDataAsset>();
	RingData->Settings.StartRadius = 100.f;
	// Stay in the band after ending a roll. Only the rescue ring consumes the dodge.
	for (const bool bRescue : { true, false })
	{
		const FTransform Center(Player->GetActorLocation() - FVector(100,0,0));
		auto* Ring = Rings->AcquireRing(Center, nullptr, nullptr, RingData, false);
		if (!TestNotNull(TEXT("Pooled ring"), Ring)) { return false; }
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Player->GetDodgeRollComponent()->ResetCooldown();
		Player->StartRoll(FVector::RightVector);
		TestTrue(TEXT("Roll on contact"), Player->IsRolling());
		const float Health = Player->GetCurrentHealth();
		TestTrue(TEXT("Ring starts"), bRescue ? Ring->StartRescuePulse() : Ring->StartAttack());
		TestEqual(TEXT("Safe during roll"), Player->GetCurrentHealth(), Health);
		Player->GetDodgeRollComponent()->StopRoll();
		Ring->Tick(.01f);
		TestEqual(TEXT("Only a rescue dodge prevents repeat contact"), Player->GetCurrentHealth() == Health, bRescue);
		Ring->ReturnToPool();
	}
	Player->GetDodgeRollComponent()->ResetCooldown();
	Player->FindComponentByClass<URLHitRecoveryComponent>()->EndRecovery();
	Player->GetHealthComponent()->InitializeHealth(Player->GetMaxHealth());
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
	// The 1.5x chassis protrudes well beyond the two 45 cm movement capsules.
	Gun->SetActorLocation(FVector(-1450, 170, 100));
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
	TestTrue(TEXT("Preview accepts a 170 cm glancing hit on the gunner"), Runner->Dash->IsPartnerInPath());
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
	Gun->SetActorLocation(FVector(-1450, 0, 100));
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
	TestTrue(TEXT("Third strike retains melee feedback"), Swing());
	TestEqual(TEXT("Bat spam only reverses once"), Gun->GetBarrierHits(), 2);
	TestFalse(TEXT("Spent pulse stays spent"), Runner->CanBackflow());
	ReturnShot(Gun,Gun);
	TestFalse(TEXT("Self return does not refill"), Runner->CanBackflow());
	ReturnShot(Runner,Gun);
	TestTrue(TEXT("Cross-return recharges the exposed twin"), Runner->CanBackflow());
	TestTrue(TEXT("Fresh pulse from the next swing"), Swing());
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
	Runner->UpdateTwins(.81f, NormalDefinition);
	Player->SetActorLocation(Gun->GetActorLocation() + FVector(0,180,0));
	for (int32 I=0; I<3; ++I) { ReturnShot(Gun,Runner); }
	TestTrue(TEXT("Distant ring starts on its base warning"), FMath::IsNearlyEqual(Runner->RingDelay, .8f));
	TestTrue(TEXT("Near gun leaves room for the traveling ring"), Runner->SecondFanWait > .85f && Runner->SecondFanWait <= 2.35f);
	const auto PendingPulse = Runner->RescueRing;
	Runner->StopTwins();
	TestFalse(TEXT("Stopping cancels the pending pulse"), PendingPulse.IsValid() && PendingPulse->IsPoolActive());
	Player->SetActorLocation(FVector(-1100,0,100));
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
	const auto NextPhase = [&]()
	{
		TestEqual(TEXT("Full exposure"), Gun->GetStaggerSeconds(), 7.f);
		Gun->TakeBatHit(100.f,Player);
		Runner->UpdateTwins(.81f,NormalDefinition);
	};
	Open();
	NextPhase();
	TestFalse(TEXT("No lock at three quarters"), Gun->HasTwinGuard());
	Runner->SetActorLocation(FVector(-500,500,100));
	Gun->SetActorLocation(FVector(-500,-500,100));
	Player->SetActorLocation(FVector(-500,0,100));
	Runner->UpdateTwins(.56f,NormalDefinition);
	TestTrue(TEXT("Straight line triggers lateral movement"), FMath::Abs(Runner->GetActorLocation().X + 500.) > 50.);
	const FVector BeforeAim = Runner->GetActorLocation();
	Runner->ShotDelay = .3f;
	// Stay inside the runner's aim hold, before the gun's first ordinary shot at 0.65 s.
	Runner->UpdateTwins(.05f,NormalDefinition);
	TestTrue(TEXT("Runner plants feet before shooting"), Runner->GetActorLocation().Equals(BeforeAim, .1));
	auto* Source = FireReflectedFrom(*Gun);
	auto* Child = FireReflectedFrom(*Gun);
	if (!Source || !Child) { return false; }
	Child->CopyLaunchOrigin(*Source);
	Runner->TryHandleReflectedProjectile(*Source);
	Runner->TryHandleReflectedProjectile(*Child);
	TestEqual(TEXT("One ordinary shot and its split cost a single pip"), Runner->GetBarrierHits(), 2);
	ReturnShot(Gun, Runner);
	TestTrue(TEXT("One pip primes the gun before the break"), Gun->IsRescuePrimed() && !Runner->IsCoveringRunner());
	Player->SetActorLocation(Runner->GetActorLocation() + FVector(0,-145,0));
	ReturnShot(Gun, Runner);
	TestTrue(TEXT("Gun prepares rescue fan"), Runner->IsCoveringRunner());
	TestTrue(TEXT("Nearby ring waits for distant gunfire"), Runner->RingDelay > 1.2f && Runner->RingDelay < 1.9f);
	const float ShotAt = Runner->ShotDelay;
	TestTrue(TEXT("Local shot follows incoming second fan"), ShotAt > 1.92f);
	TestTrue(TEXT("First reverse pulse"), Runner->TryBatBackflow());
	auto CountGunShots = [&]()
	{
		int32 Count = 0;
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && !It->IsReflected() && It->WasLaunchedBy(Gun)) { ++Count; }
		}
		return Count;
	};
	Runner->UpdateTwins(.34f,NormalDefinition);
	TestEqual(TEXT("Cover is telegraphed before firing"), CountGunShots(), 0);
	Runner->UpdateTwins(.02f,NormalDefinition);
	TestEqual(TEXT("Backflow did not cancel the first five pellets"), CountGunShots(), 5);
	Runner->UpdateTwins(.82f,NormalDefinition);
	TestEqual(TEXT("Gap before second fan"), CountGunShots(), 5);
	Runner->UpdateTwins(.04f,NormalDefinition);
	TestEqual(TEXT("Second fan at 1.20"), CountGunShots(), 10);
	Runner->UpdateTwins(.66f,NormalDefinition);
	TestEqual(TEXT("Gap before third fan"), CountGunShots(), 10);
	Runner->UpdateTwins(.04f,NormalDefinition);
	TestEqual(TEXT("All three fans"), CountGunShots(), 15);
	TestTrue(TEXT("One active ring survives the melee interrupt"), Runner->RescueRing.IsValid() &&
		Runner->RescueRing->IsPoolActive() && Runner->RingDelay <= 0.f);
	TestFalse(TEXT("No extra early runner shot"), RunnerHasShot());
	Runner->UpdateTwins(FMath::Max(.01f, ShotAt - 1.92f + .02f), NormalDefinition);
	TestTrue(TEXT("Runner keeps its aimed shot"), RunnerHasShot());
	const auto RescueRing = Runner->RescueRing;
	ReturnShot(Runner,Gun);
	ReturnShot(Runner,Gun);
	TestEqual(TEXT("Stagger clears cover rounds"), CountGunShots(), 0);
	TestFalse(TEXT("No ring damage during stagger"), RescueRing.IsValid() && RescueRing->IsPoolActive());
	NextPhase();
	TestTrue(TEXT("Last opening target guarded"), Runner->HasTwinGuard() && !Gun->HasTwinGuard());
	TestTrue(TEXT("Protection link and hexagon"), Runner->TwinGuides.Num() >= 7 && Runner->TwinGuides[6]->IsVisible());
	for (int32 I = 0; I < 4; ++I) { ReturnShot(Gun,Runner); }
	TestEqual(TEXT("Repeated hits cannot remove protected pip"), Runner->GetBarrierHits(), 1);
	TestTrue(TEXT("Blocked hit flashes the protection"), Runner->GuardFlash > 0.f);
	const auto DrawCounter = [&](ARLCrossReturnBoss* Unit)
	{
		Player->SetActorLocationAndRotation(Unit->GetActorLocation() - FVector(180,0,0), FRotator::ZeroRotator);
		FHitResult Hit;
		bool bCounter = false;
		const bool bSwing = Player->GetParryComponent()->TryStrikeNearbyEnemies(*Player, Runner, true, bCounter, Hit);
		TestTrue(TEXT("Guard hit provokes the protected twin"), bSwing && bCounter);
		Advance(7);
		bool bFound = false;
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && Unit->AttackComponent->IsBatCounter(**It))
			{
				bFound = It->WasLaunchedBy(Unit) && !It->IsReflected() && It->GetVelocity().X < 0.;
				It->ReturnToPool();
			}
		}
		TestTrue(TEXT("Aimed enemy counter retains its origin"), bFound);
	};
	DrawCounter(Runner);
	for (int32 I = 0; I < 3; ++I) { ReturnShot(Runner,Gun); }
	TestTrue(TEXT("Gun exposed, rescue dash armed and lock removed"), Runner->IsRescueDash() && !Runner->HasTwinGuard());
	Runner->UpdateTwins(5.01f,NormalDefinition);
	TestTrue(TEXT("Repair preserves memory and stops rescue"), Runner->HasTwinGuard() && !Runner->IsRescueDash());
	Runner->RestoreBarrier();
	Runner->SetActorLocation(FVector(0,0,100));
	Gun->SetActorLocation(FVector(-1450,0,100));
	Player->SetActorLocation(FVector(-500,0,100));
	for (int32 I = 0; I < 3; ++I) { ReturnShot(Runner,Gun); }
	TestTrue(TEXT("Reverse pulse leaves rescue running"), Gun->TryBatBackflow() && Runner->IsRescueDash());
	TestTrue(TEXT("Shorter pursuit keeps the full lock window"), FMath::IsNearlyEqual(Runner->Dash->GetWarningDuration(), 1.5f));
	Runner->UpdateTwins(.26f,NormalDefinition);
	Runner->UpdateTwins(.22f,NormalDefinition);
	Runner->UpdateTwins(.22f,NormalDefinition);
	TestEqual(TEXT("Exposed gun supplies three charge counters"), CountGunShots(), 3);
	Advance(15);
	TestTrue(TEXT("Rescue locked on gun"), Runner->Dash->IsDirectionLocked() && Runner->Dash->IsPartnerInPath());
	Player->SetActorLocation(FVector(-500,400,100));
	Advance(36);
	TestEqual(TEXT("Rescue collision removes both remaining pips"), Runner->GetBarrierHits(), 0);
	NextPhase();
	TestTrue(TEXT("Guard swaps to gun at one quarter"), !Runner->HasTwinGuard() && Gun->HasTwinGuard());
	DrawCounter(Gun);
	Player->SetActorLocation(FVector(-950,200,100));
	Runner->SetActorLocation(FVector(-450,200,100));
	Gun->SetActorLocation(FVector(-1450,200,100));
	Runner->UpdateTwins(.76f,NormalDefinition);
	TestTrue(TEXT("Final pair warning"), Runner->IsCrossfireWarning());
	Runner->UpdateTwins(.99f,NormalDefinition);
	TestEqual(TEXT("No early pair"), CountGunShots(), 0);
	Runner->UpdateTwins(.02f,NormalDefinition);
	TestTrue(TEXT("X is scheduled after + at equal range"), Runner->RunnerFireIn > 0.f);
	uint32 Volley = Runner->CrossfireId;
	const auto ReturnVolley = [&](ARLCrossReturnBoss* From, ARLCrossReturnBoss* To)
	{
		auto* Shot = FireReflectedFrom(*From);
		if (!Shot) { AddError(TEXT("No paired projectile")); return; }
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->WasLaunchedBy(From) && !It->IsReflected() && It->GetPairedVolley() == Volley)
			{
				Shot->CopyLaunchOrigin(**It);
				break;
			}
		}
		TestEqual(TEXT("Reflected split carries the actual pair identifier"), Shot->GetPairedVolley(), Volley);
		To->TryHandleReflectedProjectile(*Shot);
	};
	ReturnVolley(Gun,Runner);
	TestTrue(TEXT("First cross hit scores without cancelling its partner"), Runner->CrossfireReturns == 1 && Runner->RunnerFireIn > 0.f);
	ReturnVolley(Gun,Runner);
	TestEqual(TEXT("A split cannot score twice"), Runner->GetBarrierHits(), 2);
	Runner->UpdateTwins(.55f,NormalDefinition);
	TestTrue(TEXT("Committed second shot still launches"), Runner->RunnerFireIn < 0.f && RunnerHasShot());
	ReturnVolley(Runner,Gun);
	TestEqual(TEXT("First pair alone grants no extra hits"), Runner->GetBarrierHits(), 2);
	TestEqual(TEXT("Gun also retains two pips"), Gun->GetBarrierHits(), 2);
	for (int32 I=0; I<20 && !Runner->IsReverseVolley(); ++I) { Runner->UpdateTwins(.05f,NormalDefinition); }
	TestTrue(TEXT("Second pair announced"), Runner->RepositionLeft > 0.f);
	const FVector PreviousGun = Gun->GetActorLocation();
	const FVector PreviousRunner = Runner->GetActorLocation();
	for (int32 I=0; I<26 && Runner->ArrivalLeft <= 0.f; ++I) { Runner->UpdateTwins(.05f,NormalDefinition); }
	TestTrue(TEXT("Both twins reposition"), !PreviousGun.Equals(Gun->GetActorLocation(),1.) &&
		!PreviousRunner.Equals(Runner->GetActorLocation(),1.));
	TestTrue(TEXT("Reversed volley schedules X before + at comparable range"), Runner->GunFireIn > 0.f && Runner->RunnerFireIn < 0.f);
	++Volley;
	ReturnVolley(Runner,Gun);
	TestEqual(TEXT("Third success does not grant bonus"), Runner->GetBarrierHits(), 2);
	Runner->UpdateTwins(.8f,NormalDefinition);
	ReturnVolley(Gun,Runner);
	TestEqual(TEXT("All four returns break both barriers"), Runner->GetStaggerSeconds(), 7.f);
	TestFalse(TEXT("Double break stops patterns"), Runner->IsCoveringRunner() || Runner->IsRescueDash() || Runner->IsCrossfireWarning());
	// Allow the stagger to expire. Repeat with one deliberately missed return.
	Runner->UpdateTwins(7.01f,NormalDefinition);
	Runner->UpdateTwins(.81f,NormalDefinition);
	Runner->SetActorLocation(FVector(-450,200,100));
	Gun->SetActorLocation(FVector(-1450,200,100));
	for (int32 I=0; I<120 && !(Runner->IsReverseVolley() && Runner->ArrivalLeft > 0.f &&
		Runner->GunFireIn < 0.f && Runner->RunnerFireIn < 0.f); ++I) { Runner->UpdateTwins(.05f,NormalDefinition); }
	TestTrue(TEXT("Fresh volley id on retry"), Runner->CrossfireId > Volley);
	Volley = Runner->CrossfireId;
	ReturnVolley(Gun,Runner);
	ReturnVolley(Runner,Gun);
	++Volley;
	ReturnVolley(Runner,Gun);
	for (int32 I=0; I<80 && !Runner->MissedShots; ++I) { Runner->UpdateTwins(.05f,NormalDefinition); }
	TestEqual(TEXT("Only missed orange shot is queued"), int32(Runner->MissedShots), 4);
	const int32 BeforeReply = CountGunShots();
	Runner->UpdateTwins(.27f,NormalDefinition);
	TestEqual(TEXT("One miss triggers one reply"), CountGunShots(), BeforeReply+1);
	TestEqual(TEXT("No remaining penalties"), int32(Runner->MissedShots), 0);
	TestTrue(TEXT("Last stagger protects X on retry"), Runner->HasTwinGuard() && !Gun->HasTwinGuard());
	// The gun has one pip left. Remove its protection of X before breaking X's last pip.
	ReturnShot(Runner,Gun);
	TestTrue(TEXT("Exposing the gun unlocks X"), !Runner->HasTwinGuard() && !Gun->GetBarrierHits());
	ReturnShot(Gun,Runner);
	ReturnShot(Gun,Runner);
	TestEqual(TEXT("The missed finale is recoverable"), Runner->GetStaggerSeconds(), 7.f);
	Gun->TakeBatHit(100.f,Player);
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
