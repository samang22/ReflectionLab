#if WITH_DEV_AUTOMATION_TESTS

#include "Components/StaticMeshComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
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
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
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
	if (!WaitForSpawn(Runner,Gun)) { return false; }
	TStrongObjectPtr<URLProjectileDefinitionDataAsset> TestDefinition(NewObject<URLProjectileDefinitionDataAsset>());
	auto* NormalDefinition = TestDefinition.Get();
	NormalDefinition->FadeOutDuration = 0.f;
	const auto FireReflectedFrom = [&](ARLEnemyCharacter& Origin)
	{
		const FTransform Spawn(FRotator::ZeroRotator, FVector(-400, 0, 100));
		auto* Shot = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(), Spawn, &Origin, &Origin);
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
	ReturnShot(Gun, Gun);
	TestEqual(TEXT("Self returns ignored"), Gun->GetBarrierHits(), 3);
	TestEqual(TEXT("No early bat damage"), Runner->TakeBatHit(4.f, Player), 0.f);
	if (!TestTrue(TEXT("Prepare dash"), Runner->Dash->StartShieldCharge())) { return false; }
	ReturnShot(Gun, Runner);
	TestFalse(TEXT("Dash interrupted"), Runner->Dash->IsActive());
	TestEqual(TEXT("Interrupt counts twice"), Runner->GetBarrierHits(), 1);
	ReturnShot(Gun, Runner);
	TestFalse(TEXT("First shield breaks"), Runner->IsShieldEmitterActive());
	TestEqual(TEXT("Single break still protected"), Runner->TakeBatHit(4.f, Player), 0.f);
	Runner->UpdateTwins(.71f, NormalDefinition);
	if (!TestTrue(TEXT("Visible supply line"), Runner->TransferSegments.Num() > 2 && Runner->TransferSegments[0]->IsVisible())) { return false; }
	auto PointsToward = [&](const ARLCrossReturnBoss* Target)
	{
		const auto* Arm = Runner->TransferSegments[1].Get();
		return Arm->IsVisible() && FVector::DotProduct(Arm->GetForwardVector(), Target->GetActorLocation() - Arm->GetComponentLocation()) > 0.;
	};
	TestTrue(TEXT("Orange feeds broken cyan"), PointsToward(Runner));
	TestFalse(TEXT("Visual has no collision"), Runner->TransferSegments[0]->IsCollisionEnabled());
	bool bSupply = false;
	for (TActorIterator<ARLProjectile> It(World); It; ++It)
	{
		bSupply |= It->IsPoolActive() && !It->IsReflected() && It->WasLaunchedBy(Runner);
	}
	TestTrue(TEXT("Exposed runner supplies ammo"), bSupply);
	Runner->UpdateTwins(4.31f, NormalDefinition);
	TestEqual(TEXT("Timeout restores broken shield"), Runner->GetBarrierHits(), 3);
	TestFalse(TEXT("Repair hides supply"), Runner->TransferSegments[0]->IsVisible());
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
	for (int32 Cycle=0; Cycle<4; ++Cycle)
	{
		Open();
		Gun->TakeBatHit(100.f,Player);
		if (Cycle<3) { Runner->UpdateTwins(.81f,NormalDefinition); }
	}
	TestFalse(TEXT("Both defeated"), Gun->IsPoolActive() || Runner->IsPoolActive());
	return true;
}
#endif
