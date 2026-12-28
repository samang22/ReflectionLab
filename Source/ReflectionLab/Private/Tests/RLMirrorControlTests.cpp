#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLProjectileMirrorWall.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemySpawnVisualComponent.h"
#include "Enemies/Components/RLMirrorEnemyComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLMirrorControlTest, "ReflectionLab.Campaign.MirrorControl",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLMirrorControlTest::RunTest(const FString& Parameters)
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("Mirror test world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	auto* Previous = World->SpawnActor<ARLProjectileMirrorWall>(FVector(-3500, 0, 100), FRotator::ZeroRotator);
	auto* North = World->SpawnActor<ARLProjectileMirrorWall>(FVector(0, 1200, 100), FRotator::ZeroRotator);
	auto* South = World->SpawnActor<ARLProjectileMirrorWall>(FVector(0, -1200, 100), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("Mirror panels"), Previous && North && South)) { return false; }
	Previous->Tags = { TEXT("RL.CrossTarget"), TEXT("RL.LinkNorth") };
	North->Tags = { TEXT("RL.CrossTarget"), TEXT("RL.ControlTarget"), TEXT("RL.ControlNorth") };
	South->Tags = { TEXT("RL.CrossTarget"), TEXT("RL.ControlTarget"), TEXT("RL.ControlSouth") };

	auto* Marker = World->SpawnActor<AActor>();
	auto* Chamber = NewObject<URLLinearChamberComponent>(Marker);
	Chamber->RegisterComponent();
	// EndPlay uses the world's timer manager. Unregister before destroying the test world.
	ON_SCOPE_EXIT { Chamber->DestroyComponent(); };
	auto* Pool = World->GetSubsystem<URLEnemyPoolSubsystem>();
	auto* Dummy = LoadClass<ARLEnemyCharacter>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLEnemyCharacter.BP_RLEnemyCharacter_C"));
	if (!TestTrue(TEXT("Enemy pool and dummy"), Pool && Dummy)) { return false; }
	auto SpawnEnemy = [&](double Y)
	{
		auto* Enemy = Pool->AcquireEnemy(Dummy, FTransform(FVector(0, Y, 100)));
		if (Enemy && Enemy->IsSpawning())
		{
			Enemy->FindComponentByClass<URLEnemySpawnVisualComponent>()->TickComponent(4.f, LEVELTICK_All, nullptr);
		}
		return Enemy;
	};
	auto* Definition = NewObject<URLProjectileDefinitionDataAsset>();
	auto SpawnRole = [&](FName SpawnTag, FName RoleTag, double Y) -> URLMirrorEnemyComponent*
	{
		Marker->Tags = { SpawnTag, RoleTag };
		auto* Enemy = SpawnEnemy(Y);
		if (!Enemy) { return nullptr; }
		Chamber->ConfigureBankEnemy(*Enemy, Marker, Definition);
		return Enemy->FindComponentByClass<URLMirrorEnemyComponent>();
	};
	auto* First = SpawnRole(TEXT("BankControlEnemySpawn"), TEXT("RL.ControlNorth"), 800);
	auto* Second = SpawnRole(TEXT("BankControlEnemySpawn"), TEXT("RL.ControlSouth"), -800);
	auto* Shooter = SpawnRole(TEXT("BankCrossfireEnemySpawn"), TEXT("RL.BankSniper"), -3000);
	if (!TestTrue(TEXT("Control operators and old sniper"), First && Second && Shooter)) { return false; }
	First->Advance();
	Second->Advance();
	TestTrue(TEXT("Independent ownership"), North->GetPossessor() == First->GetOwner() && South->GetPossessor() == Second->GetOwner());
	TestTrue(TEXT("Earlier sniper excludes control room"), Shooter->Mirrors.Num() == 1 && Shooter->Mirrors.Contains(Previous));
	auto* Nearby = SpawnEnemy(-500);
	if (!TestNotNull(TEXT("Nearby dummy"), Nearby)) { return false; }
	TestTrue(TEXT("Nearby shield initially active"), Nearby->IsShieldEmitterActive());
	Second->OnKilled();
	TestNull(TEXT("South captured first"), South->GetPossessor());
	TestFalse(TEXT("Capture breaks nearby shield"), Nearby->IsShieldEmitterActive());
	TestTrue(TEXT("North remains held"), North->GetPossessor() == First->GetOwner());
	auto* Reused = CastChecked<ARLEnemyCharacter>(First->GetOwner());
	Reused->ReturnToPool();
	TestNull(TEXT("Reset releases remaining panel"), North->GetPossessor());
	auto* Final = SpawnRole(TEXT("BankControlFinalEnemySpawn"), TEXT("RL.BankSniper"), 800);
	if (!TestNotNull(TEXT("Final sniper"), Final)) { return false; }
	TestTrue(TEXT("Reused operator has a fresh role"), Final->GetOwner() == Reused && !Final->LinkedWall.IsValid());
	TestTrue(TEXT("Final sniper only uses control room"), Final->Mirrors.Num() == 2 &&
		Final->Mirrors.Contains(North) && Final->Mirrors.Contains(South));
	TestTrue(TEXT("Final sniper takes the open slot"), Reused->FindComponentByClass<URLEnemyAttackComponent>()->TryStartCrossfireAttack(true));
	TestFalse(TEXT("A second warning waits"), Shooter->GetOwner()->FindComponentByClass<URLEnemyAttackComponent>()->TryStartCrossfireAttack(true));
	return true;
}

#endif
