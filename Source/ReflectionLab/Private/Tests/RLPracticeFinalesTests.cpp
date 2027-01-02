#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLDifficultyScheduleDataAsset.h"
#include "Data/RLEnemyCombatRow.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Player/RLPlayerCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLPracticeFinalesTest, "ReflectionLab.Campaign.PracticeFinales",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLPracticeFinalesTest::RunTest(const FString& Parameters)
{
	using FPractice = URLChamberPracticeComponent;
	using EGroup = FPractice::ECrossGroup;
	const auto Settings = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Practice world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL Url(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(Url);
	World->InitializeActorsForPlay(Url);
	World->BeginPlay();
	auto* Controller = World->SpawnActor<APlayerController>();
	auto* PlayerClass = LoadClass<ARLPlayerCharacter>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Player/BP_RLPlayerCharacter.BP_RLPlayerCharacter_C"));
	auto* Player = PlayerClass ? World->SpawnActor<ARLPlayerCharacter>(PlayerClass, FVector(-1100, 0, 100), FRotator::ZeroRotator) : nullptr;
	auto* Enemies = World->GetSubsystem<URLEnemyPoolSubsystem>();
	auto* Projectiles = World->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Controller || !Player || !Enemies || !Projectiles) { return false; }
	Controller->Possess(Player);
	Player->GetCharacterMovement()->DisableMovement();
	TStrongObjectPtr<URLProjectileDefinitionDataAsset> Definition(NewObject<URLProjectileDefinitionDataAsset>());
	Definition->FadeOutDuration = 0.f;
	FRLWaveDefinition Wave;
	Wave.DefaultProjectileDefinition = Definition.Get();
	const auto Spawn = [&](FVector Offset)
	{
		auto* Unit = Enemies->AcquireEnemy(ARLEnemyCharacter::StaticClass(), FTransform(Player->GetActorLocation() + Offset));
		if (Unit)
		{
			Unit->GetCharacterMovement()->GravityScale = 0.f;
			FRLEnemyCombatRow Config;
			Config.ProjectilePoolPrewarmCount = 0;
			auto* Attack = Unit->FindComponentByClass<URLEnemyAttackComponent>();
			Attack->Configure(Config, ARLProjectile::StaticClass(), Unit->GetRootComponent(), false);
			Attack->ApplyWaveDefinition(Wave);
			Unit->SetShieldEmitter(true);
		}
		return Unit;
	};
	const auto Advance = [World](int32 Steps)
	{
		for (int32 I = 0; I < Steps; ++I)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, .05f);
		}
	};
	TArray<ARLEnemyCharacter*> Squad{Spawn({1100,0,0}), Spawn({1450,350,0}), Spawn({1100,2200,0}), Spawn({1100,-2200,0})};
	if (Squad.Contains(nullptr) || !FPractice::StartRallyGroup(Squad, Definition.Get(), true, false, true)) { return false; }
	auto* Leader = Squad[0];
	ARLProjectile* Rally = nullptr;
	for (int32 Step = 0; Step < 50 && !Rally; ++Step)
	{
		Advance(1);
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->IsBossRallyShot() && It->CanBeReflected()) { Rally = *It; break; }
		}
	}
	if (!TestNotNull(TEXT("Discharge leader serves"), Rally)) { return false; }
	for (int32 Hit = 1; Hit <= 7; ++Hit)
	{
		if (!TestTrue(TEXT("Advanced rally return"), Rally->Reflect(Player, Player, FVector::ForwardVector, {}))) { return false; }
		Rally->GetContactComponent()->ResolveProjectileContact(Leader);
		if (Hit == 7) { break; }
		if (Hit == 2)
		{
			Advance(18);
			auto* Roll = Player->GetDodgeRollComponent();
			Roll->ResetCooldown();
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			TestTrue(TEXT("Dodge the rally pulse"), Roll->TryStartRoll(FVector::RightVector));
			Player->GetCharacterMovement()->DisableMovement();
		}
		for (int32 Step = 0; Step < 45 && !Rally->CanBeReflected(); ++Step) { Advance(1); }
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && *It != Rally) { It->ReturnToPool(); }
		}
	}
	for (int32 Step = 0; Step < 12 && Leader->IsPoolActive(); ++Step) { Advance(1); }
	if (!TestFalse(TEXT("Seven hits defeat the single leader"), Leader->IsPoolActive())) { return false; }
	Enemies->ReleaseEnemy(Squad[3]);
	auto* Reused = Spawn({0, -1900, 0});
	if (!Reused) { return false; }
	Advance(9);
	TestFalse(TEXT("Nearby shooter loses barrier first"), Squad[1]->IsShieldEmitterActive());
	TestTrue(TEXT("Far shooter still waiting for the front"), Squad[2]->IsShieldEmitterActive());
	Advance(9);
	TestFalse(TEXT("Far shooter also loses barrier"), Squad[2]->IsShieldEmitterActive());
	for (int32 Index : {1, 2})
	{
		auto* Escort = Squad[Index];
		TestNull(TEXT("No successor"), Escort->FindComponentByClass<FPractice>());
		TestFalse(TEXT("No overcharge"), Escort->FindComponentByClass<URLEnemyAttackComponent>()->IsOvercharged());
		TestTrue(TEXT("Discharge holds shooter"), Escort->GetCharacterMovement()->MovementMode == MOVE_None);
	}
	Advance(41);
	TestTrue(TEXT("Discharge does not touch recycled actors"), Reused->IsShieldEmitterActive());
	TestNull(TEXT("Pulse releases its own locks"), Player->FindComponentByClass<URLRallyFocusComponent>());
	for (auto* Unit : {Squad[1], Squad[2], Reused}) { Enemies->ReleaseEnemy(Unit); }

	Player->ToggleInvincibility();
	const auto Cross = [&](ARLEnemyCharacter* From, ARLEnemyCharacter* To, bool bSplit = false)
	{
		auto* Shot = Projectiles->AcquireProjectile(ARLProjectile::StaticClass(),
			FTransform(Player->GetActorLocation() + FVector(400,0,0)), From, From);
		if (!TestNotNull(TEXT("Cross shot"), Shot)) { return; }
		Shot->InitializeFromDefinition(Definition.Get(), Player);
		TestTrue(TEXT("Cross return"), Shot->Reflect(Player, Player, FVector::ForwardVector, {}));
		ARLProjectile* Fragment = nullptr;
		if (bSplit)
		{
			Fragment = Projectiles->AcquireProjectile(ARLProjectile::StaticClass(),
				FTransform(Shot->GetActorLocation()), From, From);
			if (!TestNotNull(TEXT("Cross fragment"), Fragment)) { return; }
			Fragment->InitializeFromDefinition(Definition.Get(), Player);
			Fragment->CopyLaunchOrigin(*Shot);
			TestTrue(TEXT("Fragment return"), Fragment->Reflect(Player, Player, FVector::ForwardVector, {}));
		}
		Shot->GetContactComponent()->ResolveProjectileContact(To);
		if (Fragment) { Fragment->GetContactComponent()->ResolveProjectileContact(To); }
	};
	const auto CountShots = [&](ARLEnemyCharacter* From, float Speed)
	{
		int32 Count = 0;
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->WasLaunchedBy(From) && !It->IsReflected() &&
				FMath::IsNearlyEqual(It->GetTravelSpeed(), Speed, 1.f)) { ++Count; }
		}
		return Count;
	};
	for (auto Group : {EGroup::Asymmetric, EGroup::Synchronized})
	{
		for (bool bInterrupt : {true, false})
		{
			auto* Runner = Spawn({0, 950, 0});
			auto* Gun = Spawn({0, -950, 0});
			auto* Escort = Spawn({1400, 0, 0});
			TArray<ARLEnemyCharacter*> Pair{Runner, Gun, Escort};
			if (Pair.Contains(nullptr) || !FPractice::StartCrossReturn(*Runner, *Gun, true, nullptr, Pair, Group)) { return false; }
			const bool bSync = Group == EGroup::Synchronized;
			auto* Attack = Escort->FindComponentByClass<URLEnemyAttackComponent>();
			for (int32 Step = 0; Step < 50 && !CountShots(Gun, 945.f); ++Step) { Advance(1); }
			TestEqual(TEXT("Gunner starts with one orange shot"), CountShots(Gun, 945.f), 1);
			TestEqual(TEXT("Only synchronized lead fires both colours"), CountShots(Runner, 855.f), bSync ? 1 : 0);
			TestFalse(TEXT("Escort holds during tell"), Attack->IsExperimentAttackAllowed());
			if (bInterrupt)
			{
				Cross(Gun, Gun);
				TestFalse(TEXT("Wrong return preserves combo"), Attack->IsExperimentAttackAllowed());
				Cross(Gun, Runner, bSync);
				TestEqual(TEXT("Only support loses barrier to first return"), Runner->IsShieldEmitterActive(), bSync);
				TestTrue(TEXT("Interrupt releases escort"), Attack->IsExperimentAttackAllowed());
				if (bSync)
				{
					Cross(Runner, Gun);
					TestTrue(TEXT("Second return exposes only its target"), Runner->IsShieldEmitterActive() && !Gun->IsShieldEmitterActive());
					Cross(Gun, Runner);
					TestTrue(TEXT("Separate cross finishes the synchronized pair"), !Runner->IsShieldEmitterActive() && !Gun->IsShieldEmitterActive());
				}
				Advance(18);
				TestEqual(TEXT("No queued burst"), CountShots(Gun, 1035.f), 0);
			}
			else
			{
				for (int32 Step = 0; Step < 120 && !CountShots(Gun, 1035.f); ++Step) { Advance(1); }
				TestEqual(TEXT("First burst is a fan only while supplied"), CountShots(Gun,1035.f), bSync ? 1 : 3);
				TestEqual(TEXT("Only synchronized runner joins burst"), CountShots(Runner,900.f), bSync ? 1 : 0);
				Advance(16);
				TestTrue(TEXT("Uninterrupted combo releases escort"), Attack->IsExperimentAttackAllowed());
			}
			for (TActorIterator<ARLProjectile> It(World); It; ++It) { if (It->IsPoolActive()) { It->ReturnToPool(); } }
			for (auto* Unit : Pair) { Enemies->ReleaseEnemy(Unit); }
		}
	}
	return true;
}
#endif
