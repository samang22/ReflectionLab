#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/TextRenderComponent.h"
#include "Components/SpotLightComponent.h"
#include "Data/RLEnemyCombatRow.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Enemies/Components/RLProjectileEvasionComponent.h"
#include "Enemies/RLOverloadRallyBoss.h"
#include "Components/SkeletalMeshComponent.h"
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
#include "Player/Components/RLHealthComponent.h"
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
	const auto CountLights = [Player]()
	{
		TInlineComponentArray<USpotLightComponent*> Lights(Player);
		return Lights.Num();
	};
	const int32 BaseLights = CountLights();
	// The boss sequence advances the world through multiple GC intervals before practice uses this asset.
	TStrongObjectPtr<URLProjectileDefinitionDataAsset> TestDefinition(NewObject<URLProjectileDefinitionDataAsset>());
	auto* NormalDefinition = TestDefinition.Get();
	NormalDefinition->FadeOutDuration = 0.0f;
	const auto CheckAim = [this, Player](const ARLProjectile& Ball)
	{
		const FVector Target = (Player->GetActorLocation() - Ball.GetActorLocation()).GetSafeNormal2D();
		TestTrue(TEXT("Rally shot aims at current player center"),
			FVector::DotProduct(Target, Ball.GetVelocity().GetSafeNormal2D()) > 0.999999);
	};
	// A reflected normal shot should only start a roll in a permitted phase.
	{
		const FVector Start(3000, 0, 100);
		auto* Boss = World->SpawnActor<ARLOverloadRallyBoss>(Start, FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Rally boss"), Boss)) { return false; }
		auto* Dodge = Boss->FindComponentByClass<URLProjectileEvasionComponent>();
		if (!TestNotNull(TEXT("Rally boss evasion"), Dodge)) { return false; }
		const auto Rest = Boss->GetMesh()->GetRelativeTransform();
		auto* Incoming = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(),
			FTransform(Start - FVector(180, 0, 0)), Boss, Boss);
		if (!TestNotNull(TEXT("Evasion shot"), Incoming)) { return false; }
		Incoming->InitializeFromDefinition(NormalDefinition, Boss);
		Incoming->Reflect(Player, Player, FVector::ForwardVector, {});
		Incoming->SetProjectileSpeed(1000.f, FVector::ForwardVector);
		Dodge->UpdateDodge(*Boss, 0.04f, 1.f, false, 190.f, 0.28f);
		TestFalse(TEXT("Charging phase suppresses a new dodge"), Dodge->IsDodging());
		Dodge->UpdateDodge(*Boss, 0.04f, 1.05f, true, 190.f, 0.28f);
		TestTrue(TEXT("Evasion moves perpendicular to incoming shot"),
			Dodge->IsDodging() && FMath::Abs(Boss->GetActorLocation().Y) > 1.f);
		Dodge->Reset(*Boss);
		TestTrue(TEXT("Encounter reset restores mesh and clears evasion"),
			!Dodge->IsDodging() && Rest.Equals(Boss->GetMesh()->GetRelativeTransform()));
		Incoming->ReturnToPool();
		Boss->Destroy();
	}

	{
		auto* BossClass = LoadClass<ARLOverloadRallyBoss>(nullptr,
			TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLOverloadRallyBoss.BP_RLOverloadRallyBoss_C"));
		if (!TestNotNull(TEXT("R03 boss blueprint"), BossClass)) { return false; }
		auto* Boss = Cast<ARLOverloadRallyBoss>(EnemyPool->AcquireEnemy(BossClass, FTransform(FVector(500, 0, 100))));
		if (!TestNotNull(TEXT("Pooled rally boss"), Boss)) { return false; }
		auto* Health = Boss->FindComponentByClass<URLHealthComponent>();
		Health->InitializeHealth(16.f);
		Player->ToggleInvincibility();
		auto* BossShot = LoadObject<URLProjectileDefinitionDataAsset>(nullptr,
			TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_Normal.DA_Projectile_Normal"));
		if (!TestNotNull(TEXT("Rally projectile definition"), BossShot)) { return false; }
		Boss->StartRallyEncounter(BossShot);
		bool bTestedMiss = false;
		for (int32 Goal : {5, 6, 7, 8})
		{
			// Recenter each phase in this wall-less test world. Repeated advances otherwise
			// carry the next rally outside the projectile play area.
			Boss->SetActorLocation(FVector(500, 0, 100));
			Player->SetActorLocation(Boss->GetActorLocation() - FVector(1700, 0, 0));
			for (int32 Step = 0; Step < 240 && !FindRallyShot(); ++Step) { Advance(1); }
			auto* Shot = FindRallyShot();
			if (!TestNotNull(TEXT("Boss opens rally after two attacks"), Shot)) { return false; }
			CheckAim(*Shot);
			TestEqual(TEXT("Phase goal"), Boss->GetRequiredReturns(), Goal);
			for (int32 Hit = 1; Hit <= Goal; ++Hit)
			{
				const FVector Before = Boss->GetActorLocation();
				if (!TestTrue(TEXT("Rally ball can be returned"), Shot->Reflect(Player, Player,
					(Before - Player->GetActorLocation()).GetSafeNormal2D(), {}))) { return false; }
				TestEqual(TEXT("Opening parry lights both actors, counters never stack"), CountLights(), BaseLights + 2);
				Shot->GetContactComponent()->ResolveProjectileContact(Boss);
				TestEqual(TEXT("One overload per contact"), Boss->GetOverloadCount(), Hit);
				if (Hit == Goal) { break; }
				int32 Steps = 0;
				while (Steps < 30 && !Shot->CanBeReflected())
				{
					Player->AddActorWorldOffset(FVector(0, Hit % 2 ? 18.f : -18.f, 0));
					Advance(1);
					++Steps;
				}
				CheckAim(*Shot);
				AddInfo(FString::Printf(TEXT("Goal %d return %d steps %d speed %.1f distance %.1f"), Goal, Hit, Steps, Shot->GetTravelSpeed(), FVector::Dist2D(Player->GetActorLocation(), Boss->GetActorLocation())));
				if (!TestTrue(TEXT("Counter released"), Shot->IsPoolActive() && Shot->CanBeReflected())) { return false; }
				if (!bTestedMiss && Hit == 2)
				{
					Shot->ReturnToPool();
					Advance(2);
					TestEqual(TEXT("Miss loses only one return"), Boss->GetOverloadCount(), 1);
					Advance(5);
					TestEqual(TEXT("Miss clears duel lighting"), CountLights(), BaseLights);
					for (int32 Step = 0; Step < 160 && !FindRallyShot(); ++Step) { Advance(1); }
					Shot = FindRallyShot();
					if (!TestNotNull(TEXT("Retry after one attack"), Shot)) { return false; }
					bTestedMiss = true;
					--Hit;
					continue;
				}
				if (Hit == Goal - 1) { TestTrue(TEXT("Final charge"), Steps >= 17 && Steps <= 28); }
				if (Hit == 3)
				{
					TestTrue(TEXT("Heavy charge"), Steps >= 12 && Steps <= 21);
					const float Caps[] = {1600.f, 1750.f, 1900.f, 2000.f};
					TestTrue(TEXT("Phase speed cap"), FMath::IsNearlyEqual(Shot->GetTravelSpeed(), Caps[Goal - 5], .1f));
				}
				if (Hit == 2 && Goal > 5) { TestTrue(TEXT("Lateral return"), FVector::Dist2D(Before, Boss->GetActorLocation()) > 300.f); }
			}
			if (!TestTrue(TEXT("Last return staggers"), Boss->IsExposed())) { return false; }
			if (Goal == 8)
			{
				Advance(118);
				TestTrue(TEXT("Still exposed before six seconds"), Boss->IsExposed());
				Advance(4);
			}
			else
			{
				const float Before = Health->GetCurrentHealth();
				Boss->TakeBatHit(100.f, Player);
				TestEqual(TEXT("Stagger damage cap"), Health->GetCurrentHealth(), Before - 4.f);
			}
			TestTrue(TEXT("Recovery starts"), Boss->IsRecovering());
			TestEqual(TEXT("Immune during recovery"), Boss->TakeBatHit(4.f, Player), 0.f);
			Advance(17);
			TestEqual(TEXT("Victory clears duel lighting"), CountLights(), BaseLights);
			TestTrue(TEXT("Barrier restored"), Boss->IsShieldEmitterActive() && !Boss->IsRecovering());
		}
		Boss->StopRallyEncounter();
		EnemyPool->ReleaseEnemy(Boss);
		Player->ToggleInvincibility();
		Player->SetActorLocation(FVector(-1100, 0, 100));
	}

	auto* Rally = AcquireEnemy(FVector(100, 0, 100));
	auto* Escort = AcquireEnemy(FVector(100, 900, 100));
	if (!Rally || !Escort) { return false; }
	const FVector NormalScale = Rally->GetMesh()->GetRelativeScale3D();
	const float NormalHP = Rally->FindComponentByClass<URLHealthComponent>()->GetMaxHealth();
	TArray<ARLEnemyCharacter*> Pair{Rally, Escort};
	if (!TestNotNull(TEXT("Pooled rally enemy"), Rally) ||
		!TestTrue(TEXT("Rally practice configures on a regular enemy"), URLChamberPracticeComponent::StartRallyGroup(Pair, NormalDefinition, false)))
	{
		return false;
	}
	TestTrue(TEXT("Rally leader enlarged"), Rally->GetMesh()->GetRelativeScale3D().Equals(NormalScale * 1.3f));
	TestNull(TEXT("First room escort is not a rally shooter"), Escort->FindComponentByClass<URLChamberPracticeComponent>());
	TestEqual(TEXT("First room mini-boss HP"), Rally->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), 8.f);
	const auto* Practice = Rally->FindComponentByClass<URLChamberPracticeComponent>();
	if (!TestTrue(TEXT("Practice component tick is registered and enabled"), Practice &&
		Practice->PrimaryComponentTick.IsTickFunctionRegistered() && Practice->IsComponentTickEnabled())) { return false; }
	TestEqual(TEXT("Rally barrier stops a bat strike"), Rally->TakeBatHit(1.0f, Player), 0.0f);
	TestNull(TEXT("Rally relies on projectile and shield feedback without an enemy text marker"),
		Rally->FindComponentByClass<UTextRenderComponent>());
	Advance(23);
	auto* MissedShot = FindRallyShot();
	if (!TestNotNull(TEXT("Opening shot fires"), MissedShot)) { return false; }
	TestNull(TEXT("Launch alone does not stun"), Player->FindComponentByClass<URLRallyFocusComponent>());
	CheckAim(*MissedShot);
	TestTrue(TEXT("Begin a failed duel"), MissedShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	TestNotNull(TEXT("Opening parry begins duel before impact"), Player->FindComponentByClass<URLRallyFocusComponent>());
	const uint64 MissedSerial = MissedShot->GetLaunchSerial();
	const FVector EscortStart = Escort->GetActorLocation();
	Advance(4);
	TestTrue(TEXT("Opening pulse pushes the escort away"), FVector::Dist2D(EscortStart, Escort->GetActorLocation()) > 100.f);
	const FVector LockedTarget = Player->GetActorLocation();
	MissedShot->ReturnToPool();
	Advance(14);
	const auto FindVolley = [World, Escort]() -> ARLProjectile*
	{
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->GetOwner() == Escort && !It->IsBossRallyShot()) { return *It; }
		}
		return nullptr;
	};
	TestNull(TEXT("No shot before the warning ends"), FindVolley());
	Player->SetActorLocation(LockedTarget + FVector(0, 550, 0));
	TestNotNull(TEXT("Failure grants brief recovery"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(8);
	TestEqual(TEXT("Practice failure clears lights"), CountLights(), BaseLights);
	TestNull(TEXT("Failure releases escorts after 0.8s"), Player->FindComponentByClass<URLRallyFocusComponent>());
	auto* Volley = FindVolley();
	if (!TestNotNull(TEXT("Failure fires an escort shot"), Volley)) { return false; }
	TestTrue(TEXT("Failed rally volley travels at triple base speed"),
		FMath::IsNearlyEqual(Volley->GetTravelSpeed(), Volley->GetBaseSpeed() * 3.f, 0.1f));
	TestTrue(TEXT("Volley keeps original aim"), FVector::DotProduct(Volley->GetVelocity().GetSafeNormal2D(),
		(LockedTarget - Escort->GetActorLocation()).GetSafeNormal2D()) > 0.999);
	Volley->ReturnToPool();
	Player->SetActorLocation(LockedTarget);
	TestNull(TEXT("Volley is isolated from the next rally"), FindRallyShot());
	for (int32 Step = 0; Step < 28 && !FindRallyShot(); ++Step) { Advance(1); }
	auto* RallyShot = FindRallyShot();
	if (!TestNotNull(TEXT("A missed practice shot is replaced"), RallyShot)) { return false; }
	TestTrue(TEXT("The retry is a new launch"), RallyShot != MissedShot || RallyShot->GetLaunchSerial() != MissedSerial);
	auto* Hostile = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(),
		FTransform(FRotator::ZeroRotator, FVector(-300, 500, 100)), Escort, Escort);
	if (!Hostile) { return false; }
	Hostile->InitializeFromDefinition(NormalDefinition, Player);
	TestTrue(TEXT("Escort launches ring before parry"), Escort->FindComponentByClass<URLEnemyAttackComponent>()->FireStandaloneRing());
	FRLProjectileReflectionParams FirstReturn;
	FirstReturn.ParryAttemptId = FGuid::NewGuid();
	const float Speed = RallyShot->GetTravelSpeed();
	TestTrue(TEXT("Opening shot can be parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, FirstReturn));
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	auto* Focus = Player->FindComponentByClass<URLRallyFocusComponent>();
	if (!TestNotNull(TEXT("Parry stuns escorts"), Focus)) { return false; }
	TestFalse(TEXT("Hostile projectile cleared"), Hostile->IsPoolActive());
	for (TActorIterator<ARLExpandingRingAttack> It(World); It; ++It)
	{
		TestFalse(TEXT("Escort ring cleared"), It->IsPoolActive() && It->GetOwner() == Escort);
	}
	TestTrue(TEXT("Movement suspended"), Escort->GetCharacterMovement()->MovementMode == MOVE_None);
	TestTrue(TEXT("The first return keeps the barrier intact"), Rally->IsShieldEmitterActive());
	Player->AddActorWorldOffset(FVector(0, 100, 0));
	Advance(6);
	CheckAim(*RallyShot);
	TestEqual(TEXT("Second shot is hostile again"), RallyShot->GetOwner(), static_cast<AActor*>(Rally));
	TestFalse(TEXT("Boss counter is no longer player-owned"), RallyShot->IsReflected());
	TestTrue(TEXT("Same swing cannot parry the counter"), RallyShot->IsExcludedFromParryAttempt(FirstReturn.ParryAttemptId));
	TestEqual(TEXT("Training rally starts at 750"), Speed, 750.f);
	TestEqual(TEXT("First counter accelerates"), RallyShot->GetTravelSpeed(), 1050.f);
	TestTrue(TEXT("Counter can be parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	TestEqual(TEXT("Practice duel has one pair of lights"), CountLights(), BaseLights + 2);
	TestTrue(TEXT("Counter parry does not restart the pulse"), Player->FindComponentByClass<URLRallyFocusComponent>() == Focus);
	TestTrue(TEXT("Second return keeps the barrier intact"), Rally->IsShieldEmitterActive());
	Advance(6);
	CheckAim(*RallyShot);
	TestEqual(TEXT("Second counter accelerates"), RallyShot->GetTravelSpeed(), 1470.f);
	TestTrue(TEXT("Final counter can be parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	TestFalse(TEXT("Third return opens the barrier"), Rally->IsShieldEmitterActive());
	const auto FindRing = [&](ARLEnemyCharacter* Owner) -> ARLExpandingRingAttack*
	{
		for (TActorIterator<ARLExpandingRingAttack> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->GetOwner() == Owner) { return *It; }
		}
		return nullptr;
	};
	auto* Ring = FindRing(Rally);
	if (!TestNotNull(TEXT("Barrier break prepares ring"), Ring)) { return false; }
	Advance(8);
	TestFalse(TEXT("Warning does not attack"), Ring->IsActorTickEnabled());
	Advance(4);
	TestTrue(TEXT("Ring fires after warning"), Ring->IsActorTickEnabled());
	Ring->ReturnToPool();
	Player->SetActorLocation(Rally->GetActorLocation() - FVector(130, 0, 0));
	Player->SetActorRotation(FRotator::ZeroRotator);
	Player->StartParry();
	TestTrue(TEXT("The normal swing starts"), Player->GetParryComponent()->IsAttemptInProgress());
	Player->BeginParryWindow();
	Player->GetParryComponent()->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("First swing leaves the exposed mini-boss alive"), Rally->IsPoolActive());
	TestEqual(TEXT("Second swing finishes the mini-boss"), Rally->TakeBatHit(4.f, Player), 4.f);
	TestTrue(TEXT("Pool restores rally mesh"), Rally->GetMesh()->GetRelativeScale3D().Equals(NormalScale));
	TestEqual(TEXT("Pool restores original maximum"), Rally->FindComponentByClass<URLHealthComponent>()->GetMaxHealth(), NormalHP);
	Advance(25);
	TestNotNull(TEXT("Defeat still protects player"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(7);
	TestNull(TEXT("Defeat releases escorts after 1.5s"), Player->FindComponentByClass<URLRallyFocusComponent>());
	auto* EscortAttack = Escort->FindComponentByClass<URLEnemyAttackComponent>();
	TestTrue(TEXT("First wave charges surviving escort"), EscortAttack->IsOvercharged());
	FRLWaveDefinition ChargedWave;
	ChargedWave.DefaultProjectileDefinition = NormalDefinition;
	EscortAttack->ApplyWaveDefinition(ChargedWave);
	EscortAttack->StartFiring();
	Advance(8);
	TestNull(TEXT("Charge gives warning before firing"), FindVolley());
	Advance(6);
	auto* ChargedShot = FindVolley();
	if (!TestNotNull(TEXT("Charged escort fires"), ChargedShot)) { return false; }
	TestTrue(TEXT("Charged projectile is faster"), FMath::IsNearlyEqual(ChargedShot->GetTravelSpeed(), ChargedShot->GetBaseSpeed() * 1.35f, 0.1f));
	FLinearColor ChargeColor;
	FText ChargeIcon;
	TestTrue(TEXT("Hostile charge is magenta"), ChargedShot->GetLaunchOriginPresentation(ChargeColor, ChargeIcon) &&
		ChargeColor == URLChamberPracticeComponent::OverchargeMagenta);
	const float IncomingDamage = ChargedShot->GetDamageAmount();
	TestTrue(TEXT("Charged shot parries normally"), ChargedShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	TestFalse(TEXT("Parry clears hostile tint"), ChargedShot->GetLaunchOriginPresentation(ChargeColor, ChargeIcon));
	TestEqual(TEXT("Charge doubles return damage"), ChargedShot->GetDamageAmount(), IncomingDamage * 2.f);
	ChargedShot->ReturnToPool();
	TestNull(TEXT("First wave never promotes"), Escort->FindComponentByClass<URLChamberPracticeComponent>());
	EnemyPool->ReleaseEnemy(Escort);
	TestFalse(TEXT("Pooling clears charge"), EscortAttack->IsOvercharged());
	TestFalse(TEXT("Rally enemy returns to the existing enemy pool"), Rally->IsPoolActive());
	TestNull(TEXT("Pooling removes the practice rule"), Rally->FindComponentByClass<URLChamberPracticeComponent>());

	Player->SetActorLocation(FVector(-1100, 0, 100));
	TArray<ARLEnemyCharacter*> Squad;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		auto* Soldier = AcquireEnemy(FVector(100, 300 * Index, 100));
		if (!Soldier) { return false; }
		Squad.Add(Soldier);
	}
	auto* Advanced = Squad[0];
	const FVector Anchor = Advanced->GetActorLocation();
	if (!TestTrue(TEXT("Advanced room configures"), URLChamberPracticeComponent::StartRallyGroup(Squad, NormalDefinition, true))) { return false; }
	for (int32 Index = 1; Index < Squad.Num(); ++Index)
	{
		TestNull(TEXT("Only one rally shooter"), Squad[Index]->FindComponentByClass<URLChamberPracticeComponent>());
	}
	Squad[1]->SetShieldEmitter(true);
	Squad[2]->SetShieldEmitter(false);
	Squad[2]->FindComponentByClass<URLHealthComponent>()->InitializeHealth(5.f);
	const float ProtectedHealth = Squad[1]->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth();
	TestEqual(TEXT("Advanced HP"), Advanced->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), 12.f);
	Advance(23);
	auto* Fast = FindRallyShot();
	if (!TestNotNull(TEXT("Advanced opening"), Fast)) { return false; }
	CheckAim(*Fast);
	const float Speeds[] = {1050.f, 1470.f, 1680.f, 1470.f};
	for (int32 Beat = 0; Beat < 4; ++Beat)
	{
		TestTrue(TEXT("Rally return accepted"), Fast->Reflect(Player, Player, FVector::ForwardVector, {}));
		Fast->GetContactComponent()->ResolveProjectileContact(Advanced);
		TestTrue(TEXT("Barrier holds through fourth hit"), Advanced->IsShieldEmitterActive());
		if (Beat == 2)
		{
			Advance(10);
			TestTrue(TEXT("Heavy return has a delayed release"), Fast->IsReflected());
		}
		// Move after the heavy warning brightens, before the projectile is released.
		Player->AddActorWorldOffset(FVector(0, Beat % 2 ? -120.f : 120.f, 0));
		Advance(Beat == 3 ? 9 : 6);
		CheckAim(*Fast);
		TestTrue(TEXT("Same stationary opponent returns the ball"), Fast->GetOwner() == Advanced && !Fast->IsReflected() &&
			FVector::Dist2D(Advanced->GetActorLocation(), Anchor) < 1.);
		TestEqual(TEXT("Mini-boss beat speed"), Fast->GetTravelSpeed(), Speeds[Beat]);
		int32 Sides = 0;
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->GetOwner() == Advanced && !It->IsBossRallyShot())
			{
				++Sides;
				It->ReturnToPool();
			}
		}
		TestEqual(TEXT("Split on final counter only"), Sides, Beat == 3 ? 2 : 0);
	}
	Fast->Reflect(Player, Player, FVector::ForwardVector, {});
	Fast->GetContactComponent()->ResolveProjectileContact(Advanced);
	TestFalse(TEXT("Fifth hit exposes the mini-boss"), Advanced->IsShieldEmitterActive());
	TestTrue(TEXT("Winning preserves escort shield"), Squad[1]->IsShieldEmitterActive());
	TestEqual(TEXT("Transfer does not pierce shield"), Squad[1]->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), ProtectedHealth);
	TestEqual(TEXT("Exposed escort takes no damage"), Squad[2]->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), 5.f);
	auto* Pending = FindRing(Advanced);
	if (!TestNotNull(TEXT("Break warning starts"), Pending)) { return false; }
	Advance(55);
	TestNotNull(TEXT("Rally victory protects approach"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(7);
	TestNull(TEXT("Victory releases escorts after 3s"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Pending->ReturnToPool();
	for (int32 Hit = 0; Hit < 3; ++Hit)
	{
		TestEqual(TEXT("Exposed mini-boss takes bat damage"), Advanced->TakeBatHit(4.f, Player), 4.f);
	}
	TestFalse(TEXT("Three swings defeat the advanced mini-boss"), Advanced->IsPoolActive());
	TestTrue(TEXT("Successor enlarged"), Squad[1]->GetMesh()->GetRelativeScale3D().Equals(NormalScale * 1.3f));
	TestTrue(TEXT("Charged escort retains size"), Squad[2]->GetMesh()->GetRelativeScale3D().Equals(NormalScale));
	TestNotNull(TEXT("Shielded survivor inherits rally"), Squad[1]->FindComponentByClass<URLChamberPracticeComponent>());
	TestFalse(TEXT("Exposed survivor stays exposed"), Squad[2]->IsShieldEmitterActive());
	for (int32 Index = 2; Index < Squad.Num(); ++Index)
	{
		TestNull(TEXT("Only one successor"), Squad[Index]->FindComponentByClass<URLChamberPracticeComponent>());
		TestTrue(TEXT("Other escorts charge"), Squad[Index]->FindComponentByClass<URLEnemyAttackComponent>()->IsOvercharged());
	}
	Advance(12);
	TestNotNull(TEXT("Late defeat grants recovery"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(20);
	TestNull(TEXT("Transfer releases escorts"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(20);
	auto* InheritedShot = FindRallyShot();
	if (!TestNotNull(TEXT("Successor opens a new rally"), InheritedShot)) { return false; }
	for (int32 Hit = 1; Hit <= 6; ++Hit)
	{
		TestTrue(TEXT("Successor shot reflected"), InheritedShot->Reflect(Player, Player, FVector::ForwardVector, {}));
		InheritedShot->GetContactComponent()->ResolveProjectileContact(Squad[1]);
		TestEqual(TEXT("Only sixth hit opens successor"), Squad[1]->IsShieldEmitterActive(), Hit < 6);
		if (Hit < 6) { Advance(Hit == 3 ? 15 : 9); }
	}
	for (int32 Hit = 0; Hit < 3; ++Hit) { Squad[1]->TakeBatHit(4.f, Player); }
	TestFalse(TEXT("Successor defeated"), Squad[1]->IsPoolActive());
	Advance(33);
	for (int32 Index = 2; Index < Squad.Num(); ++Index)
	{
		TestNull(TEXT("No chain promotion"), Squad[Index]->FindComponentByClass<URLChamberPracticeComponent>());
	}
	for (int32 Index = 2; Index < Squad.Num(); ++Index) { EnemyPool->ReleaseEnemy(Squad[Index]); }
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
