#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/TextRenderComponent.h"
#include "Data/RLEnemyCombatRow.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/RLPlayerCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLChamberPracticeTest, "ReflectionLab.Campaign.ChamberPractice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLChamberPracticeTest::RunTest(const FString& Parameters)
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
	const auto AcquireEnemy = [&EnemyPool](const FVector& Location)
	{
		auto* Enemy = EnemyPool->AcquireEnemy(ARLEnemyCharacter::StaticClass(), FTransform(FRotator::ZeroRotator, Location));
		if (Enemy)
		{
			FRLEnemyCombatRow Config;
			Config.ProjectilePoolPrewarmCount = 0;
			Enemy->FindComponentByClass<URLEnemyAttackComponent>()->Configure(Config, ARLProjectile::StaticClass(),
				Enemy->GetRootComponent(), false);
		}
		return Enemy;
	};
	const auto Advance = [World](int32 Steps)
	{
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			// Unreal only queues each component tick once per engine frame.
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 0.05f);
		}
	};
	const auto FindRallyShot = [World]() -> ARLProjectile*
	{
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->IsBossRallyShot() && It->CanBeReflected()) { return *It; }
		}
		return nullptr;
	};
	auto* NormalDefinition = NewObject<URLProjectileDefinitionDataAsset>();
	NormalDefinition->FadeOutDuration = 0.0f;
	auto* Rally = AcquireEnemy(FVector(100, 0, 100));
	if (!TestNotNull(TEXT("Pooled rally enemy"), Rally) ||
		!TestTrue(TEXT("Rally practice configures on a regular enemy"), URLChamberPracticeComponent::StartRally(*Rally, NormalDefinition)))
	{
		return false;
	}
	const auto* Practice = Rally->FindComponentByClass<URLChamberPracticeComponent>();
	if (!TestTrue(TEXT("Practice component tick is registered and enabled"), Practice &&
		Practice->PrimaryComponentTick.IsTickFunctionRegistered() && Practice->IsComponentTickEnabled())) { return false; }
	TestEqual(TEXT("Rally barrier stops a bat strike"), Rally->TakeBatHit(1.0f, Player), 0.0f);
	TestNull(TEXT("Rally relies on projectile and shield feedback without an enemy text marker"),
		Rally->FindComponentByClass<UTextRenderComponent>());
	Advance(23);
	auto* MissedShot = FindRallyShot();
	if (!TestNotNull(TEXT("Opening shot fires"), MissedShot)) { return false; }
	const uint64 MissedSerial = MissedShot->GetLaunchSerial();
	MissedShot->ReturnToPool();
	Advance(22);
	auto* RallyShot = FindRallyShot();
	if (!TestNotNull(TEXT("A missed practice shot is replaced"), RallyShot)) { return false; }
	TestTrue(TEXT("The retry is a new launch"), RallyShot != MissedShot || RallyShot->GetLaunchSerial() != MissedSerial);
	FRLProjectileReflectionParams FirstReturn;
	FirstReturn.ParryAttemptId = FGuid::NewGuid();
	const float Speed = RallyShot->GetTravelSpeed();
	TestTrue(TEXT("Opening shot can be parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, FirstReturn));
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	TestTrue(TEXT("The first return keeps the barrier intact"), Rally->IsShieldEmitterActive());
	Advance(6);
	TestEqual(TEXT("Second shot is hostile again"), RallyShot->GetOwner(), static_cast<AActor*>(Rally));
	TestFalse(TEXT("Boss counter is no longer player-owned"), RallyShot->IsReflected());
	TestTrue(TEXT("Same swing cannot parry the counter"), RallyShot->IsExcludedFromParryAttempt(FirstReturn.ParryAttemptId));
	TestEqual(TEXT("Training rally holds a constant speed"), RallyShot->GetTravelSpeed(), Speed);
	TestTrue(TEXT("Counter can be parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	TestFalse(TEXT("The second return opens the barrier"), Rally->IsShieldEmitterActive());
	Player->SetActorLocation(Rally->GetActorLocation() - FVector(130, 0, 0));
	Player->SetActorRotation(FRotator::ZeroRotator);
	Player->StartParry();
	TestTrue(TEXT("The normal swing starts"), Player->GetParryComponent()->IsAttemptInProgress());
	Player->BeginParryWindow();
	Player->GetParryComponent()->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Rally enemy returns to the existing enemy pool"), Rally->IsPoolActive());
	TestNull(TEXT("Pooling removes the practice rule"), Rally->FindComponentByClass<URLChamberPracticeComponent>());

	auto* Receiver = AcquireEnemy(FVector(200, 500, 100));
	auto* Source = AcquireEnemy(FVector(200, -500, 100));
	if (!TestNotNull(TEXT("Cross receiver"), Receiver) || !TestNotNull(TEXT("Cross source"), Source) ||
		!TestTrue(TEXT("Cross practice configures"), URLChamberPracticeComponent::StartCrossReturn(*Receiver, *Source)))
	{
		return false;
	}
	const auto FireReflectedFrom = [&](ARLEnemyCharacter& Origin)
	{
		const FTransform Spawn(FRotator::ZeroRotator, FVector(-400, 0, 100));
		auto* Shot = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(), Spawn, &Origin, &Origin);
		if (Shot)
		{
			Shot->InitializeFromDefinition(NormalDefinition, Player);
			Shot->Reflect(Player, Player, FVector::ForwardVector, {});
		}
		return Shot;
	};
	auto* WrongShot = FireReflectedFrom(*Receiver);
	if (!TestNotNull(TEXT("Reflected receiver shot"), WrongShot)) { return false; }
	WrongShot->GetContactComponent()->ResolveProjectileContact(Receiver);
	TestTrue(TEXT("Receiver's own shot does not open its shield"), Receiver->IsShieldEmitterActive());
	TestTrue(TEXT("Wrong or guard contact cannot bypass the receiver shield"), Receiver->TryAbsorbReflectedProjectile());
	TestTrue(TEXT("Barrier is still locked after the guard damage route"), Receiver->IsShieldEmitterActive());
	TestFalse(TEXT("Source cannot lose its shield before cross-return"), Source->TryAbsorbReflectedProjectile());
	auto* CorrectShot = FireReflectedFrom(*Source);
	if (!TestNotNull(TEXT("Reflected source shot"), CorrectShot)) { return false; }
	FLinearColor Tint;
	FText Icon;
	TestTrue(TEXT("Cross source identity has visible presentation"), CorrectShot->GetLaunchOriginPresentation(Tint, Icon));
	TestEqual(TEXT("Source icon persists through player reflection"), Icon.ToString(), FString(TEXT("+")));
	CorrectShot->GetContactComponent()->ResolveProjectileContact(Receiver);
	TestFalse(TEXT("The correct source shot opens the receiver"), Receiver->IsShieldEmitterActive());
	TestTrue(TEXT("The source becomes vulnerable after cross-return"), Source->TryAbsorbReflectedProjectile());
	TestTrue(TEXT("The reused enemy no longer requires a bat hit"), !Receiver->RequiresBatHit());
	return true;
}

#endif
