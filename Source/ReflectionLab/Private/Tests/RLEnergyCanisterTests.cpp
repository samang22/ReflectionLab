#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLEnergyCanister.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/RLPlayerCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLEnergyCanisterTest, "ReflectionLab.Combat.EnergyCanister",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLEnergyCanisterTest::RunTest(const FString& Parameters)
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
	auto Advance = [World](int32 Steps)
	{
		for (int32 I = 0; I < Steps; ++I) { ++GFrameCounter; World->Tick(LEVELTICK_All, .05f); }
	};

	auto* First = World->SpawnActor<ARLEnergyCanister>();
	auto* Second = World->SpawnActor<ARLEnergyCanister>(FVector(620,0,0), FRotator::ZeroRotator);
	auto* Last = World->SpawnActor<ARLEnergyCanister>(FVector(1240,0,0), FRotator::ZeroRotator);
	auto* Isolated = World->SpawnActor<ARLEnergyCanister>(FVector(1970,0,0), FRotator::ZeroRotator);
	if (!First || !Second || !Last || !Isolated) { return false; }
	for (auto* Cell : {First, Second, Last, Isolated})
	{
		TestTrue(TEXT("Dormant until this encounter"), Cell->IsHidden() && !Cell->Prime());
		Cell->SetEncounterActive(true);
	}
	auto* Player = World->SpawnActor<ARLPlayerCharacter>(FVector(-900,0,100), FRotator::ZeroRotator);
	auto* Nearby = World->SpawnActor<ARLEnemyCharacter>(FVector(0,500,100), FRotator::ZeroRotator);
	auto* Downstream = World->SpawnActor<ARLEnemyCharacter>(FVector(1240,500,100), FRotator::ZeroRotator);
	auto* Outside = World->SpawnActor<ARLEnemyCharacter>(FVector(1240,-660,100), FRotator::ZeroRotator);
	if (!Player || !Nearby || !Downstream || !Outside) { return false; }
	Player->GetCharacterMovement()->DisableMovement();
	for (auto* Enemy : {Nearby, Downstream, Outside})
	{
		Enemy->GetCharacterMovement()->GravityScale = 0.f;
		Enemy->SetTutorialCombatControlled(true);
		Enemy->SetTutorialMovementLocked(true);
		Enemy->SetShieldEmitter(true);
	}
	Advance(20);
	const auto* HP = Downstream->FindComponentByClass<URLHealthComponent>();
	const float InitialHealth = HP->GetCurrentHealth();
	auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!TestNotNull(TEXT("Projectile pool"), Pool)) { return false; }
	const FTransform Origin(FVector(-240,0,100));
	auto* Shot = Pool->AcquireProjectile(ARLProjectile::StaticClass(), Origin, Nearby, Nearby);
	if (!Shot) { return false; }
	Shot->InitializeFromDefinition(NewObject<URLProjectileDefinitionDataAsset>(), Player);
	TestTrue(TEXT("Parry ordinary shot"), Shot->Reflect(Player, Player, FVector::ForwardVector, {}));
	Shot->SetActorLocation(FVector(0,0,100));
	TestTrue(TEXT("Normal returns pass through"), Shot->IsPoolActive() && !Shot->IsFadingOut() && First->IsArmed());
	Shot->ReturnToPool();

	auto* Bomb = NewObject<URLProjectileDefinitionDataAsset>();
	Bomb->Behavior = ERLProjectileBehavior::Explosive;
	Bomb->ReflectedExplosionRadius = 300.f;
	Shot = Pool->AcquireProjectile(ARLProjectile::StaticClass(), Origin, Nearby, Nearby);
	if (!Shot) { return false; }
	Shot->InitializeFromDefinition(Bomb, Player);
	Shot->SetActorLocation(FVector(0,0,100));
	TestTrue(TEXT("Turret bombs pass through before parry"), Shot->CanBeReflected() && First->IsArmed());
	TestTrue(TEXT("Parry inside the sensor"), Shot->Reflect(Player, Player, FVector::ForwardVector, {}));
	TestTrue(TEXT("Only one ignition per cell"), !First->IsArmed() && !First->Prime() && Second->IsArmed());
	Advance(6);
	TestTrue(TEXT("Wave travels one link at a time"), !Nearby->IsShieldEmitterActive() &&
		!Second->IsArmed() && Last->IsArmed() && Downstream->IsShieldEmitterActive());
	Advance(15);
	TestFalse(TEXT("Chain reaches the downstream barrier"), Downstream->IsShieldEmitterActive());
	TestEqual(TEXT("Chain inflicts no health damage"), HP->GetCurrentHealth(), InitialHealth);
	TestTrue(TEXT("Both ranges are bounded"), Isolated->IsArmed() && Outside->IsShieldEmitterActive());

	First->SetEncounterActive(true);
	Nearby->SetShieldEmitter(true);
	Shot = Pool->AcquireProjectile(ARLProjectile::StaticClass(), Origin, Nearby, Nearby);
	if (!Shot) { return false; }
	Shot->InitializeFromDefinition(Bomb, Player);
	TestTrue(TEXT("Return a second bomb"), Shot->Reflect(Player, Player, FVector::ForwardVector, {}));
	Shot->GetSpecialComponent()->Explode();
	TestFalse(TEXT("Nearby explosions also ignite"), First->IsArmed());
	First->SetEncounterActive(false);
	TestTrue(TEXT("Room exit hides and disarms"), First->IsHidden() && !First->Prime());
	First->SetEncounterActive(true);
	Advance(8);
	TestTrue(TEXT("Reset cancels the old fuse"), First->IsArmed() && !First->IsHidden() && Nearby->IsShieldEmitterActive());
	First->Tags.Add(TEXT("RL.Supply"));
	First->SetEncounterActive(true);
	TestFalse(TEXT("Supply starts stable"), First->CanReflectIntoSupply());
	TestTrue(TEXT("A beam exposes without detonating"), First->ReceiveBeam() &&
		First->CanReflectIntoSupply() && First->IsArmed());
	Advance(115);
	TestTrue(TEXT("Still exposed before six seconds"), First->CanReflectIntoSupply());
	Advance(10);
	TestTrue(TEXT("Missed window restores the cell"), !First->CanReflectIntoSupply() && First->IsArmed());
	TestTrue(TEXT("Two distinct beams detonate once"), First->ReceiveBeam() &&
		First->ReceiveBeam() && !First->IsArmed() && !First->ReceiveBeam());
	First->SetEncounterActive(false);
	auto* Armor = Nearby->FindComponentByClass<URLEnemyShieldComponent>();
	Armor->InitRobotArmor();
	Armor->HitRobotArmor(3, FVector::ForwardVector);
	Advance(57);
	Armor->ReceiveSupply();
	TestEqual(TEXT("Repair delay"), Armor->RobotLayers(), 3);
	Advance(5);
	Armor->ReceiveSupply();
	Armor->ReceiveSupply();
	TestEqual(TEXT("Overlapping cells repair just one layer"), Armor->RobotLayers(), 4);
	Advance(21);
	Armor->SetCooling(true);
	Armor->ReceiveSupply();
	TestEqual(TEXT("No repair during cooling"), Armor->RobotLayers(), 4);
	Armor->SetCooling(false);
	Armor->HitRobotArmor(4, FVector::ForwardVector);
	Advance(114);
	Armor->EmergencyBoost();
	Armor->ReceiveSupply();
	TestFalse(TEXT("Six second lock survives emergency"), Armor->IsEmitterActive());
	Advance(8);
	Armor->ReceiveSupply();
	TestTrue(TEXT("Starts with a single layer"), Armor->IsEmitterActive() && Armor->RobotLayers() == 1);
	return true;
}

#endif
