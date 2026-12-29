#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Data/RLRunDefinitionDataAsset.h"
#include "Data/RLRunRewardDataAsset.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/RLPlayerCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLExplosionCoreTest, "ReflectionLab.Run.ExplosionCores",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLExplosionCoreTest::RunTest(const FString& Parameters)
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
	if (!TestEqual(TEXT("Player is possessed"), UGameplayStatics::GetPlayerPawn(World, 0),
		static_cast<APawn*>(Player))) { return false; }
	const auto* Run = LoadObject<URLRunDefinitionDataAsset>(nullptr,
		TEXT("/Game/ReflectionLab/Data/Difficulty/DA_LinearRun.DA_LinearRun"));
	if (!Run || Run->Rounds.Num() < 3 || !TestEqual(TEXT("R01 fixed offer"), Run->Rounds[0].FixedRewards.Num(), 3)) { return false; }
	const auto& Cards = Run->Rounds[0].FixedRewards;
	TestTrue(TEXT("R01 offers rewards"), Run->Rounds[0].bOfferChamberReward);
	TestTrue(TEXT("Overload offers the regular pool"), Run->Rounds[1].ChamberEncounter == ERLChamberEncounter::OverloadRally &&
		Run->Rounds[1].bOfferChamberReward && Run->Rounds[1].FixedRewards.IsEmpty());
	for (const auto& Card : Cards)
	{
		if (!TestTrue(TEXT("Card is ready"), Card && Card->bEnabled && Card->HasValidEffect() &&
			!Card->Title.IsEmpty() && !Card->Description.IsEmpty() && Card->Illustration && Card->BlastFeedback &&
			Card->BlastFeedback->ExplosionSound && Card->BlastFeedback->ExplosionVFX)) { return false; }
		TestFalse(TEXT("Fixed cards cannot appear in the random pool"), Run->RewardPool.Contains(Card));
	}

	auto* Rewards = Player->GetRunRewardComponent();
	TestTrue(TEXT("Choose return"), Rewards->TryApplyReward(Cards[0]));
	TestFalse(TEXT("One core per run"), Rewards->TryApplyReward(Cards[1]));
	auto* Target = EnemyPool->AcquireEnemy(ARLEnemyCharacter::StaticClass(), FTransform(FVector(0,0,100)));
	auto* Nearby = EnemyPool->AcquireEnemy(ARLEnemyCharacter::StaticClass(), FTransform(FVector(0,190,100)));
	auto* Guard = EnemyPool->AcquireEnemy(ARLEnemyCharacter::StaticClass(), FTransform(FVector(0,-190,100)));
	if (!Target || !Nearby || !Guard) { return false; }
	for (auto* Enemy : {Target, Nearby, Guard})
	{
		Enemy->GetCharacterMovement()->DisableMovement();
		Enemy->SetShieldEmitter(Enemy == Guard);
		Enemy->FindComponentByClass<URLHealthComponent>()->InitializeHealth(100.f);
	}
	const FTransform Origin(FVector(-500,0,100));
	auto* Shot = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(), Origin, Target, Target);
	if (!Shot) { return false; }
	auto* Normal = NewObject<URLProjectileDefinitionDataAsset>();
	Normal->FadeOutDuration = 0.f;
	Shot->InitializeFromDefinition(Normal, Player);
	if (!TestTrue(TEXT("Reflect normal shot"), Shot->Reflect(Player, Player, FVector::ForwardVector, {}))) { return false; }
	const float Damage = Shot->GetDamageAmount();
	for (int32 I=0; I<3; ++I) { Rewards->OnParrySwing(Shot); }
	TestFalse(TEXT("First three parries charge only"), Shot->HasCoreBlast());
	Rewards->OnParrySwing(nullptr);
	TestEqual(TEXT("No eligible normal shot keeps charge"), Rewards->GetCoreCharge(), 3);
	Rewards->OnParrySwing(Shot);
	TestEqual(TEXT("Direct damage doubled"), Shot->GetDamageAmount(), 2.f * Damage);
	TestEqual(TEXT("Consumes charge"), Rewards->GetCoreCharge(), 0);
	Shot->SetActorLocation(FVector(-105,0,100));
	Shot->GetContactComponent()->ResolveProjectileContact(Target);
	auto HP = [](ARLEnemyCharacter* Enemy) { return Enemy->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(); };
	TestEqual(TEXT("Direct hit does not double dip splash"), HP(Target), 100.f - 2.f * Damage);
	TestEqual(TEXT("Nearby exposed target takes splash"), HP(Nearby), 100.f - Damage);
	TestTrue(TEXT("Splash cannot bypass or break a shield"), Guard->IsShieldEmitterActive() && HP(Guard) == 100.f);
	TestFalse(TEXT("Pooled shot no longer armed"), Shot->HasCoreBlast());

	Rewards->ResetRunRewards();
	TestTrue(TEXT("Choose hammer"), Rewards->TryApplyReward(Cards[1]));
	for (int32 I=1; I<=6; ++I)
	{
		TestEqual(TEXT("Third bat hit is triple"), Rewards->GetBatMultiplier(), I%3 == 0 ? 3.f : 1.f);
		TestEqual(TEXT("Burst on third hit only"), Rewards->OnBatStrike(Target->GetActorLocation()), I%3 == 0);
	}
	Rewards->OnBatStrike(FVector::ZeroVector);
	Rewards->ResetCoreCharges();
	TestEqual(TEXT("Retry clears counters"), Rewards->GetCoreCharge(), 0);
	TestEqual(TEXT("Retry keeps selection"), Rewards->GetAcquiredRewards().Num(), 1);
	Rewards->ResetRunRewards();
	TestTrue(TEXT("Choose propulsion"), Rewards->TryApplyReward(Cards[2]));
	TestTrue(TEXT("Propulsion unlocks second charge"), Rewards->HasBlastPropulsion());
	Rewards->ResetRunRewards();
	TestFalse(TEXT("Fresh run loses propulsion"), Rewards->HasBlastPropulsion());
	return true;
}
#endif
