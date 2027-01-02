#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLProjectile.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Player/Components/RLParryComponent.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/TextRenderComponent.h"
#include "Components/SphereComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Data/RLEnemyCombatRow.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Enemies/Components/RLProjectileEvasionComponent.h"
#include "Enemies/RLOverloadRallyBoss.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLAssaultEnemyComponent.h"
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
#include "Player/Components/RLParryFeedbackComponent.h"
#include "Player/Components/RLHealthComponent.h"
#include "Components/StaticMeshComponent.h"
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
			// Keep scripted rings at player height in this floorless world.
			Enemy->GetCharacterMovement()->GravityScale = 0.f;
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
	const auto RollThroughPulse = [&]()
	{
		// The isolated test world has no floor. Allow the montage to start, then pin movement.
		auto* Roll = Player->GetDodgeRollComponent();
		Roll->ResetCooldown();
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		TestTrue(TEXT("Roll starts during rally pulse"), Roll->TryStartRoll(FVector::RightVector));
		Player->GetCharacterMovement()->DisableMovement();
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
	const auto CountDuels = [Player]()
	{
		TInlineComponentArray<URLRallyFocusComponent*> Effects(Player);
		int32 Active = 0;
		for (auto* Effect : Effects) { Active += Effect->IsDueling() ? 1 : 0; }
		return Active;
	};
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
		const auto HitBarrier = [&](float Multiplier)
		{
			auto* Ball = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(),
				FTransform(Boss->GetActorLocation() - FVector(330, 0, 0)), Boss, Boss);
			if (!Ball) { return false; }
			Ball->InitializeFromDefinition(BossShot, Player);
			FRLProjectileReflectionParams Params;
			Params.DamageMultiplier = Multiplier;
			if (!Ball->Reflect(Player, Player, FVector::ForwardVector, Params)) { return false; }
			Ball->GetContactComponent()->ResolveProjectileContact(Boss);
			return !Ball->IsPoolActive() || Ball->IsFadingOut();
		};
		for (int32 Step = 0; Step < 160; ++Step)
		{
			Advance(1);
			if (!TestFalse(TEXT("Time alone cannot open a rally"), Boss->IsRallyInProgress() || FindRallyShot())) { return false; }
		}
		bool bTestedMiss = false;
		bool bTestedFinalMiss = false;
		for (int32 Stage = 1; Stage <= 4; ++Stage)
		{
			const int32 Goal = 4 + Stage * 2;
			// Recenter each phase in this wall-less test world. Repeated advances otherwise
			// carry the next rally outside the projectile play area.
			Boss->SetActorLocation(FVector(500, 0, 100));
			Player->SetActorLocation(Boss->GetActorLocation() - FVector(1700, 0, 0));
			TestEqual(TEXT("Fresh barrier starts empty"), Boss->GetRallyDamage(), 0.f);
			const float ShieldedHealth = Health->GetCurrentHealth();
			if (!TestTrue(TEXT("Barrier absorbs reflected shot"), HitBarrier(1.f))) { return false; }
			Advance(2);
			TestEqual(TEXT("Ordinary reflection charges barrier"), Boss->GetRallyDamage(), 1.f);
			TestFalse(TEXT("Below threshold"), Boss->IsRallyInProgress());
			TestTrue(TEXT("Strong reflection adds four damage"), HitBarrier(4.f));
			Advance(2);
			TestEqual(TEXT("Five damage still requires another hit"), Boss->GetRallyDamage(), 5.f);
			TestTrue(TEXT("Strong reflection fills remaining charge"), HitBarrier(Boss->GetRallyDamageThreshold() - 5.f));
			TestEqual(TEXT("Phase charge target"), Boss->GetRallyDamage(), 12.f + 2.f * (Stage - 1));
			TestFalse(TEXT("Filling charge does not interrupt an attack"), Boss->IsRallyOpportunity());
			TestEqual(TEXT("Barrier protects health"), Health->GetCurrentHealth(), ShieldedHealth);
			for (int32 Step = 0; Step < 600 && !FindRallyShot(); ++Step) { Advance(1); }
			auto* Shot = FindRallyShot();
			if (!TestNotNull(TEXT("Boss opens rally"), Shot)) { return false; }
			TestTrue(TEXT("Boss opening speed"), FMath::IsNearlyEqual(Shot->GetTravelSpeed(), 1105.f, .1f));
			TestEqual(TEXT("Only the final duel dims before the first parry"), CountDuels(), Stage == 4 ? 1 : 0);
			CheckAim(*Shot);
			TestEqual(TEXT("Phase goal"), Boss->GetRequiredReturns(), Goal);
			bool bTestedRingMiss = false;
			for (int32 Hit = 1; Hit <= Goal; ++Hit)
			{
				const FVector Before = Boss->GetActorLocation();
				const FVector PlayerBefore = Player->GetActorLocation();
				FRLProjectileReflectionParams ReturnParams;
				ReturnParams.bPerfectParry = Stage == 4 && (Hit == 9 || Hit == 10);
				if (!TestTrue(TEXT("Rally ball can be returned"), Shot->Reflect(Player, Player,
					(Before - Player->GetActorLocation()).GetSafeNormal2D(), ReturnParams))) { return false; }
				TestEqual(TEXT("One focus through all counters"), CountDuels(), 1);
				TestEqual(TEXT("No duel spotlights"), CountLights(), BaseLights);
				Shot->GetContactComponent()->ResolveProjectileContact(Boss);
				TestEqual(TEXT("One overload per contact"), Boss->GetOverloadCount(), Hit);
				if (Hit == Goal) { break; }
				const bool bPulse = Hit == 2 || (Stage == 4 && (Hit == 5 || Hit == 10 || Hit == 11));
				const bool bCourse = Stage == 1 ? Hit == 4 : Stage == 4 ? Hit == 5 || Hit == 9 || Hit == 10 : Hit == 2 || Hit == 5;
				if (!bTestedRingMiss && ((Stage == 2 && Hit == 2) || (Stage == 4 && Hit == 5)))
				{
					// Debug invulnerability must not count as a successful roll.
					Advance(37);
					TestFalse(TEXT("Undodged boss ring interrupts rally"), Boss->IsRallyInProgress());
					TestEqual(TEXT("Ring miss loses three returns at most"), Boss->GetOverloadCount(), FMath::Max(0, Hit - 3));
					TestEqual(TEXT("Ring miss retains half charge"), Boss->GetRallyDamage(), Boss->GetRallyDamageThreshold() * .5f);
					TestTrue(TEXT("Ring miss retires held shot"), !Shot->IsPoolActive() || Shot->IsFadingOut() || !Shot->IsBossRallyShot());
					Boss->SetActorLocation(FVector(500, 0, 100));
					Player->SetActorLocation(FVector(-1200, 0, 100));
					if (!TestTrue(TEXT("Recharge after ring miss"), HitBarrier(Boss->GetRallyDamageThreshold() + 8.f))) { return false; }
					for (int32 Step = 0; Step < 600 && !FindRallyShot(); ++Step) { Advance(1); }
					Shot = FindRallyShot();
					if (!TestNotNull(TEXT("Boss retries ring beat"), Shot)) { return false; }
					bTestedRingMiss = true;
					Hit = FMath::Max(0, Hit - 3);
					continue;
				}
				int32 Steps = 0;
				int32 MarkStep = -1;
				int32 FirstReadyStep = -1;
				int32 RollStep = 17;
				FVector LockedAim = FVector::ZeroVector;
				while (Steps < 70 && !Shot->CanBeReflected())
				{
					if (bCourse && MarkStep < 0)
					{
						for (auto* Marker : TInlineComponentArray<UInstancedStaticMeshComponent*>(Boss))
						{
							if (!Marker->IsVisible() || Marker->GetInstanceCount() != 17) { continue; }
							FTransform Line;
							Marker->GetInstanceTransform(0, Line, true);
							LockedAim = Line.GetRotation().GetForwardVector();
							MarkStep = Steps;
							// A close pulse reaches the capsule before the old fixed 0.85s input.
							const double Gap = FVector::Dist2D(Player->GetActorLocation(), Boss->GetActorLocation());
							RollStep = Steps + FMath::Clamp(FMath::FloorToInt(4. + Gap / 55.), 10, 17);
							TestTrue(TEXT("Lane misses a stationary bat"), FMath::Abs(FVector::CrossProduct(
								Player->GetActorLocation() - Boss->GetActorLocation(), LockedAim).Z) > Player->GetParryComponent()->GetReflectionRange());
							break;
						}
					}
					if (bPulse && (!bCourse || MarkStep >= 0) && Steps == RollStep) { RollThroughPulse(); }
					if (bPulse && Steps > RollStep && FirstReadyStep < 0 && !Player->IsRolling()) { FirstReadyStep = Steps; }
					if (!bPulse && (!bCourse || MarkStep >= 0))
					{
						const FVector Side = FVector::CrossProduct(FVector::UpVector, (Before - PlayerBefore).GetSafeNormal2D());
						Player->AddActorWorldOffset(Side * (Hit % 2 ? 18.f : -18.f));
					}
					Advance(1);
					++Steps;
				}
				if (bCourse)
				{
					TestTrue(TEXT("Course marked before release"), MarkStep > 0 && Steps - MarkStep >= 10);
					TestTrue(TEXT("Course follows its locked guide"), Shot->GetVelocity().GetSafeNormal2D().Dot(LockedAim) > .999);
				}
				else { CheckAim(*Shot); }
				if (bPulse) { TestTrue(TEXT("Roll ends before parry preparation"), FirstReadyStep > 0 && Steps - FirstReadyStep >= 7); }
				AddInfo(FString::Printf(TEXT("Goal %d return %d steps %d speed %.1f distance %.1f"), Goal, Hit, Steps, Shot->GetTravelSpeed(), FVector::Dist2D(Player->GetActorLocation(), Boss->GetActorLocation())));
				if (!TestTrue(TEXT("Counter released"), Shot->IsPoolActive() && Shot->CanBeReflected())) { return false; }
				if ((!bTestedMiss && Hit == 2) || (Stage == 4 && Hit == 5 && !bTestedFinalMiss))
				{
					const FVector Origin = Player->GetActorLocation();
					const FVector Offset = Boss->GetActorLocation() - Origin;
					const FVector Wide(-Offset.Y, Offset.X, 0.);
					if (!TestTrue(TEXT("Parry wide of boss"), Shot->Reflect(Player, Player, Wide.GetSafeNormal2D(), {}))) { return false; }
					Shot->SetActorLocation(Origin + Wide * .95);
					Boss->Tick(0.f);
					TestEqual(TEXT("Boss focus stays within range"), CountDuels(), 1);
					Shot->SetActorLocation(Origin + Wide * 1.01);
					Boss->Tick(0.f);
					TestEqual(TEXT("Boss focus ends immediately beyond range"), CountDuels(), 0);
					TestTrue(TEXT("Wide return retires"), !Shot->IsPoolActive() || Shot->IsFadingOut());
					TestEqual(TEXT("Miss loses three returns at most"), Boss->GetOverloadCount(), FMath::Max(0, Hit - 3));
					Advance(5);
					TestEqual(TEXT("Miss clears focus"), CountDuels(), 0);
					TestFalse(TEXT("Backlash telegraphs before firing"), Boss->IsOvercharged());
					Advance(10);
					TestTrue(TEXT("Volley starts overcharge"), Boss->IsOvercharged());
					TestEqual(TEXT("Retry needs half charge"), Boss->GetRallyDamage(), Boss->GetRallyDamageThreshold() * .5f);
					Boss->SetActorLocation(FVector(500, 0, 100));
					Player->SetActorLocation(FVector(-1200, 0, 100));
					TestTrue(TEXT("Earn retry by reflection"), HitBarrier(Boss->GetRallyDamageThreshold() + 8.f));
					const auto CountPursuit = [&]()
					{
						int32 Count = 0;
						for (TActorIterator<ARLProjectile> It(World); It; ++It)
						{
							if (It->IsPoolActive() && It->GetOwner() == Boss && FMath::IsNearlyEqual(It->GetTravelSpeed(), 1250.f, 1.f))
							{
								TestTrue(TEXT("Follow-up holds the marked lane"), It->GetVelocity().GetSafeNormal2D().X < -.97);
								++Count;
							}
						}
						return Count;
					};
					Advance(9);
					TestEqual(TEXT("Escape shot gives a second warning"), CountPursuit(), 0);
					Player->SetActorLocation(FVector(500, 1400, 100));
					Advance(9);
					TestEqual(TEXT("One three-way pursuit on an ordinary and a final miss"), CountPursuit(), 3);
					Player->SetActorLocation(FVector(-1200, 0, 100));
					Advance(127);
					TestTrue(TEXT("Charged barrier still has to survive overcharge"), Boss->IsOvercharged() && !Boss->IsRallyOpportunity());
					Advance(20);
					TestFalse(TEXT("Overcharge expires"), Boss->IsOvercharged());
					for (int32 Step = 0; Step < 600 && !FindRallyShot(); ++Step) { Advance(1); }
					Shot = FindRallyShot();
					if (!TestNotNull(TEXT("Rally retries"), Shot)) { return false; }
					TestEqual(TEXT("Retry cannot buy back lost beats"), Boss->GetOverloadCount(), FMath::Max(0, Hit - 3));
					if (Stage == 4) { bTestedFinalMiss = true; }
					bTestedMiss = true;
					Hit = FMath::Max(0, Hit - 3);
					continue;
				}
				if (Hit == 1)
				{
					const FVector Axis = (PlayerBefore - Before).GetSafeNormal2D();
					TestTrue(TEXT("Ordinary parry pushes player back"), (Player->GetActorLocation() - PlayerBefore).Dot(Axis) > 50.);
					const float Advances[] = {240.f, 300.f, 350.f, 400.f};
					TestTrue(TEXT("Phase advance distance"), FMath::IsNearlyEqual((Boss->GetActorLocation() - Before).Dot(Axis), double(Advances[Stage - 1]), 2.));
				}
				if (Hit == Goal - 1)
				{
					TestTrue(TEXT("Only the last duel extends final charge"), Stage == 4
						? Steps >= 37 && Steps <= 40 : Steps >= 17 && Steps <= 28);
				}
				if (Stage == 4 && Hit == 5) { TestTrue(TEXT("Second dodge beat"), Steps - MarkStep >= 37); }
				if (Stage == 4 && Hit == 6) { TestTrue(TEXT("Second heavy"), Steps >= 12 && Steps <= 29); }
				if (Hit == 3)
				{
					TestTrue(TEXT("Heavy charge"), Steps >= 12 && Steps <= 29);
					const float Caps[] = {2080.f, 2275.f, 2470.f, 2600.f};
					const float Flight = FVector::Dist2D(Shot->GetActorLocation(), Player->GetActorLocation()) -
						Player->GetParryComponent()->GetReflectionRange();
					const float Expected = FMath::Clamp(Flight / .26f, 552.5f, Caps[Stage - 1]);
					TestTrue(TEXT("Heavy respects flight time and phase cap"), FMath::IsNearlyEqual(Shot->GetTravelSpeed(), Expected, 1.f));
				}
				if (Hit == 2) { TestTrue(TEXT("Dodge beat precedes return"), Steps >= 37); }
				if (Hit == 4 && Stage >= 3) { TestTrue(TEXT("Lateral return"), FVector::Dist2D(Before, Boss->GetActorLocation()) > 300.f); }
			}
			if (!TestTrue(TEXT("Last return staggers"), Boss->IsExposed())) { return false; }
			if (Stage == 4)
			{
				TestTrue(TEXT("Final rally resumes after a miss"), bTestedFinalMiss);
				TestFalse(TEXT("Last parry shatters the shield"), Boss->IsShieldEmitterActive());
				TestTrue(TEXT("Final stagger accepts bat damage"), Boss->TakeBatHit(1.f, Player) > 0.f);
				const FRotator Frozen = Boss->GetActorRotation();
				Player->SetActorLocation(Boss->GetActorLocation() + Frozen.RotateVector(FVector(0, 700, 0)));
				Advance(118);
				TestTrue(TEXT("Stagger holds facing while player flanks"), Frozen.Equals(Boss->GetActorRotation(), .1f));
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
			TestEqual(TEXT("Victory clears focus"), CountDuels(), 0);
			TestTrue(TEXT("Barrier restored"), Boss->IsShieldEmitterActive() && !Boss->IsRecovering());
		}
		// A perfect opening crosses the pulse. The next perfect reaches the mandatory heavy and reduces its speed.
		Health->InitializeHealth(16.f);
		Boss->SetActorLocation(FVector(500, 0, 100));
		Player->SetActorLocation(FVector(-1100, 0, 100));
		Boss->StartRallyEncounter(BossShot);
		if (!TestTrue(TEXT("Open pressure duel"), HitBarrier(Boss->GetRallyDamageThreshold()))) { return false; }
		for (int32 Step = 0; Step < 400 && !FindRallyShot(); ++Step) { Advance(1); }
		auto* DuelBall = FindRallyShot();
		if (!TestNotNull(TEXT("Pressure ball"), DuelBall)) { return false; }
		FRLProjectileReflectionParams Perfect;
		Perfect.bPerfectParry = true;
		for (int32 Hit = 1; Hit <= 2; ++Hit)
		{
			const FVector Before = Boss->GetActorLocation();
			const FVector PlayerBefore = Player->GetActorLocation();
			if (!TestTrue(TEXT("Perfect contact"), DuelBall->Reflect(Player, Player, FVector::ForwardVector, Perfect))) { return false; }
			DuelBall->GetContactComponent()->ResolveProjectileContact(Boss);
			TestEqual(TEXT("Perfect stops at mandatory heavy"), Boss->GetOverloadCount(), Hit + 1);
			int32 Steps = 0;
			while (Steps < 45 && !DuelBall->CanBeReflected())
			{
				if (Hit == 1 && Steps == 17) { RollThroughPulse(); }
				Advance(1);
				++Steps;
			}
			TestTrue(TEXT("Perfect knocks boss away"), Boss->GetActorLocation().X > Before.X + 250.);
			TestTrue(TEXT("Perfect avoids recoil"), FVector::Dist2D(PlayerBefore, Player->GetActorLocation()) < 1.);
			TestTrue(TEXT("Perfect keeps duel live"), DuelBall->CanBeReflected() && Boss->IsRallyInProgress());
			if (Hit == 1) { TestTrue(TEXT("Perfect still requires pulse"), Steps >= 37); }
			else { TestTrue(TEXT("Double perfect weakens heavy"), Steps >= 12 && Steps <= 21 && FMath::IsNearlyEqual(DuelBall->GetTravelSpeed(), 1664.f, 1.f)); }
		}
		// Pin the boss against a static wall. The visual bounce must not move the capsule.
		DuelBall->ReturnToPool();
		Boss->StopRallyEncounter();
		Boss->SetActorLocation(FVector(500, 0, 100));
		Boss->StartRallyEncounter(BossShot);
		if (!TestTrue(TEXT("Open wall duel"), HitBarrier(Boss->GetRallyDamageThreshold()))) { return false; }
		for (int32 Step = 0; Step < 400 && !FindRallyShot(); ++Step) { Advance(1); }
		DuelBall = FindRallyShot();
		if (!TestNotNull(TEXT("Wall duel ball"), DuelBall)) { return false; }
		auto* Wall = World->SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(Box);
		Box->InitBoxExtent(FVector(20, 500, 300));
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		const FVector Pinned = Boss->GetActorLocation();
		Box->SetWorldLocation(Pinned + FVector(Boss->GetSimpleCollisionRadius() + 30., 0, 0));
		Box->RegisterComponent();
		if (!TestTrue(TEXT("Pinned perfect"), DuelBall->Reflect(Player, Player, FVector::ForwardVector, Perfect))) { return false; }
		DuelBall->GetContactComponent()->ResolveProjectileContact(Boss);
		Advance(2);
		auto* Burst = FindObject<UInstancedStaticMeshComponent>(Boss, TEXT("RallyWallBurst"));
		TestTrue(TEXT("Impact visible when pinned"), Burst && Burst->IsVisible());
		TestEqual(TEXT("Wall grants no extra charge"), Boss->GetOverloadCount(), 2);
		TestTrue(TEXT("No capsule rebound"), FVector::Dist2D(Pinned, Boss->GetActorLocation()) < 1.);
		Advance(15);
		TestTrue(TEXT("First wall impact stays pinned"), FVector::Dist2D(Pinned, Boss->GetActorLocation()) < 1.);
		RollThroughPulse();
		for (int32 Step = 0; Step < 30 && !DuelBall->CanBeReflected(); ++Step) { Advance(1); }
		if (!TestTrue(TEXT("Second pinned perfect"), DuelBall->Reflect(Player, Player, FVector::ForwardVector, Perfect))) { return false; }
		DuelBall->GetContactComponent()->ResolveProjectileContact(Boss);
		TestEqual(TEXT("Escape respects mandatory heavy"), Boss->GetOverloadCount(), 3);
		Advance(3);
		TestTrue(TEXT("Wall impact before escape"), FVector::Dist2D(Pinned, Boss->GetActorLocation()) < 1.);
		Advance(12);
		const FVector Escaped = Boss->GetActorLocation();
		TestTrue(TEXT("Escapes along the wall"), FMath::Abs(Escaped.X-Pinned.X) < 1. && FMath::Abs(Escaped.Y-Pinned.Y) >= 599.);
		TestFalse(TEXT("Holds ball to re-aim"), DuelBall->CanBeReflected());
		Player->SetActorLocation(Player->GetActorLocation() + FVector(0, 200, 0));
		for (int32 Step = 0; Step < 16 && !DuelBall->CanBeReflected(); ++Step) { Advance(1); }
		TestTrue(TEXT("Counter after escape"), DuelBall->CanBeReflected() && Boss->IsRallyInProgress());
		CheckAim(*DuelBall);
		Wall->Destroy();
		Boss->SetActorLocation(Pinned);
		Player->SetActorLocation(Boss->GetActorLocation() - FVector(720, 0, 0));
		DuelBall->ReturnToPool();
		Boss->StopRallyEncounter();
		TestTrue(TEXT("Stopping clears wall impact"), Burst && !Burst->IsVisible());
		Boss->StartRallyEncounter(BossShot);
		TestTrue(TEXT("Fresh duel charge"), HitBarrier(Boss->GetRallyDamageThreshold()));
		for (int32 Step = 0; Step < 400 && !FindRallyShot(); ++Step) { Advance(1); }
		DuelBall = FindRallyShot();
		if (!TestNotNull(TEXT("Close range ball"), DuelBall)) { return false; }
		Player->SetActorLocation(Boss->GetActorLocation() - FVector(690, 0, 0));
		DuelBall->Reflect(Player, Player, FVector::ForwardVector, {});
		DuelBall->GetContactComponent()->ResolveProjectileContact(Boss);
		Advance(3);
		// Close the gap just before release to exercise the flight limiter at the actual muzzle.
		Player->SetActorLocation(Boss->GetActorLocation() - FVector(510, 0, 0));
		for (int32 Step = 0; Step < 7 && !DuelBall->CanBeReflected(); ++Step) { Advance(1); }
		const float Runway = FVector::Dist2D(Boss->GetActorLocation(), Player->GetActorLocation()) -
			Boss->GetSimpleCollisionRadius() - 28.f - Player->GetParryComponent()->GetReflectionRange();
		TestTrue(TEXT("Close counter respects reaction time"), DuelBall->CanBeReflected() &&
			DuelBall->GetTravelSpeed() < 1547.f && FMath::IsNearlyEqual(DuelBall->GetTravelSpeed() * .26f, Runway, 1.f));
		Boss->StopRallyEncounter();
		Boss->SetActorLocation(FVector(500, 0, 100));
		Player->SetActorLocation(FVector(-1100, 0, 100));
		Boss->StartRallyEncounter(BossShot);
		Advance(16);
		auto* Orbit = FindObject<UInstancedStaticMeshComponent>(Boss, TEXT("RallyOrbit"));
		if (!TestTrue(TEXT("Opening forms eight visible orbs"), Orbit && Orbit->IsVisible() && Orbit->GetInstanceCount() == 8)) { return false; }
		FTransform Orb;
		Orbit->GetInstanceTransform(0, Orb, true);
		auto* Intercept = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(), Orb, Boss, Boss);
		if (!TestNotNull(TEXT("Intercept ball"), Intercept)) { return false; }
		Intercept->InitializeFromDefinition(BossShot, Player);
		Intercept->Reflect(Player, Player, FVector::ForwardVector, {});
		Boss->Tick(0.f);
		TestTrue(TEXT("Orb intercept charges and consumes the return"), Boss->GetRallyDamage() >= 2.f &&
			(!Intercept->IsPoolActive() || Intercept->IsFadingOut()));
		HitBarrier(30.f);
		TestEqual(TEXT("Overflow capped at one bonus return"), Boss->GetRallyDamage(), 16.f);
		Advance(18);
		ARLProjectile* Guided = nullptr;
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->GetOwner() == Boss && It->GetSpecialComponent()->IsHoming()) { Guided = *It; break; }
		}
		if (!TestNotNull(TEXT("Orbit release tracks player"), Guided)) { return false; }
		const FVector Initial = Guided->GetVelocity();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Initial.GetSafeNormal2D());
		Player->AddActorWorldOffset(Side * 600.);
		Advance(1);
		TestTrue(TEXT("Orbit shot turns at constant speed"), Guided->GetVelocity().Dot(Side) > 0. &&
			FMath::IsNearlyEqual(Initial.Size(), Guided->GetVelocity().Size(), .1));
		Guided->SetActorLocation(Player->GetActorLocation() - Initial.GetSafeNormal2D() * 215.);
		Guided->GetSpecialComponent()->UpdateHoming(.01f);
		TestFalse(TEXT("Close approach commits"), Guided->GetSpecialComponent()->IsHoming());
		TestTrue(TEXT("Homing shot can be parried"), Guided->Reflect(Player, Player, Side, {}));
		TestTrue(TEXT("Parry restores guidance"), Guided->GetSpecialComponent()->IsHoming());
		const FVector ReturnDir = Guided->GetVelocity().GetSafeNormal2D();
		TestTrue(TEXT("Return targets original boss"), ReturnDir.Dot((Boss->GetActorLocation() - Guided->GetActorLocation()).GetSafeNormal2D()) > .999);
		const FVector BossSide = FVector::CrossProduct(FVector::UpVector, ReturnDir);
		Boss->AddActorWorldOffset(BossSide * 250.);
		Advance(1);
		TestTrue(TEXT("Return tracks moving boss"), Guided->GetVelocity().Dot(BossSide) > 0.);
		Boss->AddActorWorldOffset(-BossSide * 250.);
		Guided->ReturnToPool();
		Player->AddActorWorldOffset(-Side * 600.);
		Advance(30);
		TestFalse(TEXT("Full charge waits for two complete patterns"), Boss->IsRallyOpportunity());
		for (int32 Step = 0; Step < 320 && !Boss->IsRallyOpportunity(); ++Step) { Advance(1); }
		TestTrue(TEXT("Overflow opens with one return"), Boss->IsRallyOpportunity() && Boss->GetOverloadCount() == 1);
		TestFalse(TEXT("Orbit hidden at rally start"), Orbit->IsVisible());
		Boss->StopRallyEncounter();
		Boss->StartRallyEncounter(BossShot);
		UStaticMeshComponent* Sweep = nullptr;
		for (int32 Step = 0; Step < 150 && (!Sweep || !Sweep->IsVisible()); ++Step)
		{
			Player->SetActorLocation(Boss->GetActorLocation() + FVector(250, 0, 0));
			Advance(1);
			Sweep = FindObject<UStaticMeshComponent>(Boss, TEXT("RallySweep"));
		}
		if (!TestNotNull(TEXT("Close approach creates sweep preview"), Sweep)) { return false; }
		TestTrue(TEXT("Sweep is visual only"), Sweep->IsVisible() && Sweep->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
		Advance(14);
		TestTrue(TEXT("First follow-through remains visible"), Sweep->IsVisible());
		Advance(8);
		TestTrue(TEXT("Second windup remains visible"), Sweep->IsVisible());
		Boss->StopRallyEncounter();
		TestFalse(TEXT("Interrupted sweep is hidden"), Sweep->IsVisible());

		// Phase three opens with a 1150 cm dash. Probe both sides of the new reach.
		const auto DashToGap = [&](float Gap)
		{
			Health->InitializeHealth(16.f, 8.f);
			Boss->SetActorLocation(FVector(-800, 0, 100));
			Player->SetActorLocation(FVector(350 + Gap, 0, 100));
			Boss->StartRallyEncounter(BossShot);
			Advance(46);
			TestTrue(TEXT("Dash reaches the requested gap"), FMath::IsNearlyEqual(
				FVector::Dist2D(Player->GetActorLocation(), Boss->GetActorLocation()), double(Gap), 2.));
		};
		DashToGap(470.f);
		TestTrue(TEXT("Close dash opens a sweep beyond the old radius"), Sweep->IsVisible());
		Player->SetActorLocation(Boss->GetActorLocation() + FVector(600, 0, 0));
		Advance(17);
		TestFalse(TEXT("Leaving reach cancels second windup"), Sweep->IsVisible());
		Boss->StopRallyEncounter();
		DashToGap(490.f);
		TestFalse(TEXT("Distant dash skips the sweep"), Sweep->IsVisible());
		Boss->StopRallyEncounter();
		EnemyPool->ReleaseEnemy(Boss);
		Player->ToggleInvincibility();
		Player->SetActorLocation(FVector(-1100, 0, 100));
	}

	{
		auto* Archer = AcquireEnemy(Player->GetActorLocation() + FVector(200, 0, 0));
		if (!Archer) { return false; }
		Archer->SetTutorialMovementLocked(true);
		Advance(24);
		Archer->SetShieldEmitter(true);
		auto* Attack = Archer->FindComponentByClass<URLEnemyAttackComponent>();
		FRLWaveDefinition Wave;
		Wave.DefaultProjectileDefinition = NormalDefinition;
		Attack->ApplyWaveDefinition(Wave);
		Attack->StartFiring();
		Player->SetActorRotation(FRotator::ZeroRotator);
		FHitResult Hit;
		TestFalse(TEXT("No counter outside approach rooms"), Archer->TryGetBatHit(*Player, Hit, true));
		Attack->EnableBatCounter();
		TestTrue(TEXT("Ordinary archer without assault role can counter"), Attack->CanProvokeBatCounter());
		auto* Role = NewObject<URLAssaultEnemyComponent>(Archer);
		Role->RegisterComponent();
		auto* Marker = World->SpawnActor<AActor>();
		Marker->Tags.Add(TEXT("RL.Opening"));
		Role->Configure(nullptr, Marker, 0, NormalDefinition, nullptr);
		TestTrue(TEXT("R01 opening shooter can counter"), Attack->CanProvokeBatCounter());
		TestFalse(TEXT("Barrier still blocks normal bat damage"), Archer->TryGetBatHit(*Player, Hit));
		if (!TestTrue(TEXT("Swing can provoke an ordinary barrier"), Archer->TryGetBatHit(*Player, Hit, true) &&
			Archer->ProvokeBatCounter())) { return false; }
		TestFalse(TEXT("No stacked counter"), Archer->ProvokeBatCounter());
		auto FindCounter = [World, Archer]() -> ARLProjectile*
		{
			for (TActorIterator<ARLProjectile> It(World); It; ++It)
			{
				if (It->IsPoolActive() && It->GetOwner() == Archer) { return *It; }
			}
			return nullptr;
		};
		Attack->SetCleanupPressure(4.f, false, .1f, .1f);
		Advance(5);
		TestNull(TEXT("Cleanup cannot cut short the warning"), FindCounter());
		Advance(3);
		auto* Ball = FindCounter();
		if (!TestNotNull(TEXT("Counter launched"), Ball)) { return false; }
		CheckAim(*Ball);
		TestFalse(TEXT("Per-enemy counter cooldown"), Archer->ProvokeBatCounter());
		// Isolate a second bat contact from the projectile currently crossing the melee trace.
		const FVector ShotLocation = Ball->GetActorLocation();
		Ball->SetActorLocation(ShotLocation + FVector(0, 500, 0));
		bool bBlocked = false;
		TestFalse(TEXT("Cooldown remains ineligible for a counter"), Archer->TryGetBatHit(*Player, Hit, true));
		TestTrue(TEXT("Cooldown reports contact only for block feedback"),
			Archer->TryGetBatHit(*Player, Hit, true, &bBlocked) && bBlocked);
		Ball->SetActorLocation(ShotLocation);
		TestTrue(TEXT("Counter can be parried"), Ball->Reflect(Player, Player, FVector::ForwardVector, {}));
		Advance(6);
		TestFalse(TEXT("Returning the counter breaks the barrier"), Archer->IsShieldEmitterActive());
		if (Ball->IsPoolActive()) { Ball->ReturnToPool(); }
		Marker->Tags[0] = TEXT("RL.Bomber");
		auto* Bomb = NewObject<URLProjectileDefinitionDataAsset>();
		Bomb->Behavior = ERLProjectileBehavior::Explosive;
		Bomb->ProjectileSpeed = 400.f;
		Bomb->ExplosiveSpeedMultiplier = .5f;
		TStrongObjectPtr<URLLinearChamberComponent> Room(NewObject<URLLinearChamberComponent>(Archer));
		Role->Configure(Room.Get(), Marker, 0, Bomb, nullptr);
		TestFalse(TEXT("Bomber has a dedicated attack"), Role->IsRegularShooter());
		for (int32 Step = 0; Step < 50 && !FindCounter(); ++Step) { Advance(1); }
		auto* Shot = FindCounter();
		if (!TestNotNull(TEXT("Bomber fires"), Shot)) { return false; }
		TestTrue(TEXT("Bomber uses full explosive speed"), Shot->IsExplosive() &&
			FMath::IsNearlyEqual(Shot->GetTravelSpeed(), 400.f, .1f));
		Shot->ReturnToPool();
		Marker->Destroy();
		EnemyPool->ReleaseEnemy(Archer);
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
	auto* Practice = Rally->FindComponentByClass<URLChamberPracticeComponent>();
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
	// Missing the first return must not trigger focus or the failure volley.
	MissedShot->SetActorLocation(Player->GetActorLocation() + FVector(150, 0, 0));
	TestTrue(TEXT("Opening parry can miss"), MissedShot->Reflect(Player, Player, FVector::RightVector, {}));
	TestEqual(TEXT("Parry alone leaves escorts active"), CountDuels(), 0);
	MissedShot->ReturnToPool();
	Advance(2);
	TestNull(TEXT("No volley on opening miss"), Player->FindComponentByClass<URLRallyFocusComponent>());
	for (int32 Step = 0; Step < 32 && !FindRallyShot(); ++Step) { Advance(1); }
	MissedShot = FindRallyShot();
	if (!TestNotNull(TEXT("Opening miss retries"), MissedShot)) { return false; }
	TestTrue(TEXT("Return the next shot"), MissedShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	TestEqual(TEXT("No focus during return flight"), CountDuels(), 0);
	const uint64 MissedSerial = MissedShot->GetLaunchSerial();
	const FVector EscortStart = Escort->GetActorLocation();
	MissedShot->GetContactComponent()->ResolveProjectileContact(Rally);
	TestEqual(TEXT("Contact starts focus"), CountDuels(), 1);
	Advance(4);
	TestTrue(TEXT("Opening pulse pushes the escort away"), FVector::Dist2D(EscortStart, Escort->GetActorLocation()) > 100.f);
	for (int32 Step = 0; Step < 8 && !MissedShot->CanBeReflected(); ++Step) { Advance(1); }
	const FVector LockedTarget = Player->GetActorLocation();
	TestTrue(TEXT("Return the counter away from the shooter"), MissedShot->Reflect(Player, Player, FVector::RightVector, {}));
	const FVector ToEnemy = Rally->GetActorLocation() - LockedTarget;
	const FVector MissOffset(-ToEnemy.Y, ToEnemy.X, 0.);
	// Tick only the practice rule so projectile movement cannot skip the exact boundary.
	UActorComponent* PracticeTick = Practice;
	MissedShot->SetActorLocation(LockedTarget + MissOffset);
	PracticeTick->TickComponent(0.f, LEVELTICK_All, &PracticeTick->PrimaryComponentTick);
	TestEqual(TEXT("Equal range keeps focus"), CountDuels(), 1);
	MissedShot->SetActorLocation(LockedTarget + MissOffset * 1.01);
	PracticeTick->TickComponent(0.f, LEVELTICK_All, &PracticeTick->PrimaryComponentTick);
	TestEqual(TEXT("Passing the opponent range ends focus immediately"), CountDuels(), 0);
	TestTrue(TEXT("Missed return retires without hitting a wall"), !MissedShot->IsPoolActive() || MissedShot->IsFadingOut());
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
	TestEqual(TEXT("Practice stays unlit"), CountLights(), BaseLights);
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
	TestTrue(TEXT("Escort fire persists until impact"), Hostile->IsPoolActive());
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	auto* Focus = Player->FindComponentByClass<URLRallyFocusComponent>();
	if (!TestNotNull(TEXT("First hit stuns escorts"), Focus)) { return false; }
	TestFalse(TEXT("Hostile projectile cleared"), Hostile->IsPoolActive());
	for (TActorIterator<ARLExpandingRingAttack> It(World); It; ++It)
	{
		TestFalse(TEXT("Escort ring cleared"), It->IsPoolActive() && It->GetOwner() == Escort);
	}
	TestTrue(TEXT("Movement suspended"), Escort->GetCharacterMovement()->MovementMode == MOVE_None);
	TestTrue(TEXT("The first return keeps the barrier intact"), Rally->IsShieldEmitterActive());
	Player->AddActorWorldOffset(FVector(0, 100, 0));
	Advance(4);
	TestFalse(TEXT("First counter keeps its minimum hold"), RallyShot->CanBeReflected());
	for (int32 Step = 0; Step < 5 && !RallyShot->CanBeReflected(); ++Step) { Advance(1); }
	CheckAim(*RallyShot);
	TestEqual(TEXT("Second shot is hostile again"), RallyShot->GetOwner(), static_cast<AActor*>(Rally));
	TestFalse(TEXT("Boss counter is no longer player-owned"), RallyShot->IsReflected());
	TestTrue(TEXT("Same swing cannot parry the counter"), RallyShot->IsExcludedFromParryAttempt(FirstReturn.ParryAttemptId));
	TestEqual(TEXT("Training rally starts at 975"), Speed, 975.f);
	TestEqual(TEXT("First counter accelerates"), RallyShot->GetTravelSpeed(), 1365.f);
	TestTrue(TEXT("Counter can be parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	TestEqual(TEXT("Practice duel advances on counter"), Focus->GetBeat(), 2);
	TestTrue(TEXT("Counter parry does not restart the pulse"), Player->FindComponentByClass<URLRallyFocusComponent>() == Focus);
	TestTrue(TEXT("Second return keeps the barrier intact"), Rally->IsShieldEmitterActive());
	const float BeforePulse = Player->GetCurrentHealth();
	Advance(6);
	TestEqual(TEXT("Dodge warning is harmless"), Player->GetCurrentHealth(), BeforePulse);
	Advance(10);
	RollThroughPulse();
	Advance(12);
	TestEqual(TEXT("Rolling through pulse saves health"), Player->GetCurrentHealth(), BeforePulse);
	TestFalse(TEXT("Ball stays held through pulse"), RallyShot->CanBeReflected());
	for (int32 Step = 0; Step < 13 && !RallyShot->CanBeReflected(); ++Step) { Advance(1); }
	CheckAim(*RallyShot);
	TestEqual(TEXT("Second counter accelerates"), RallyShot->GetTravelSpeed(), 1911.f);
	const auto CheckLane = [this, Player](const ARLProjectile& Ball, FVector LockedAt, FVector Step = FVector::ZeroVector)
	{
		const FVector Origin = Ball.GetActorLocation();
		const FVector Aim = Ball.GetVelocity().GetSafeNormal2D();
		// The receive line is perpendicular to the shooter at lock, not the ball after launch.
		const FVector Forward = (LockedAt - Ball.GetOwner()->GetActorLocation()).GetSafeNormal2D();
		const double Miss = FMath::Abs(FVector::CrossProduct(Aim, LockedAt - Origin).Z);
		TestTrue(TEXT("Stationary parry cannot reach the wide return"),
			Miss > Player->GetParryComponent()->GetReflectionRange());
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
		const double Along = FVector::DotProduct(Forward, Aim);
		if (!TestTrue(TEXT("Lane points towards the receive line"), Along > 0.)) { return; }
		const FVector Landing = Origin + Aim * (FVector::DotProduct(LockedAt - Origin, Forward) / Along);
		TestTrue(TEXT("Landing stays fixed at the announced walking distance"),
			FMath::IsNearlyEqual(FVector::Dist2D(Landing, LockedAt), 320., 1.));
		if (!Step.IsNearlyZero())
		{
			TestTrue(TEXT("Cross shot goes opposite the sidestep"),
				FVector::DotProduct(Step, Side) * FVector::DotProduct(Aim, Side) < 0.);
		}
	};
	for (int32 Return = 3; Return <= 5; ++Return)
	{
		TestTrue(TEXT("Practice counter parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, {}));
		RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
		TestTrue(TEXT("Barrier holds until sixth return"), Rally->IsShieldEmitterActive());
		const double StartSize = RallyShot->GetVisualMesh()->GetRelativeScale3D().X;
		const FVector LockOrigin = Player->GetActorLocation();
		FVector BlockedSide = FVector::ZeroVector;
		if (Return == 4)
		{
			BlockedSide = FVector::CrossProduct(FVector::UpVector, (LockOrigin - Rally->GetActorLocation()).GetSafeNormal2D());
			auto* Wall = World->SpawnActor<AActor>();
			auto* Box = NewObject<UBoxComponent>(Wall);
			Wall->SetRootComponent(Box);
			Box->InitBoxExtent(FVector(45., 45., 160.));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Box->SetWorldLocation(LockOrigin + BlockedSide * 220.);
			Box->RegisterComponent();
			Advance(3);
			TestFalse(TEXT("Wide return warns before launch"), RallyShot->CanBeReflected());
			TInlineComponentArray<UInstancedStaticMeshComponent*> Guides(Rally);
			TestTrue(TEXT("Route and receiving arc are visible before release"), Guides.ContainsByPredicate(
				[](const auto* Guide) { return Guide->IsVisible() && Guide->GetInstanceCount() > 1; }));
			Wall->Destroy();
			Player->AddActorWorldOffset(-BlockedSide * 90.);
		}
		bool bSwelled = false;
		bool bCollapsed = false;
		for (int32 Step = 0; Step < 27 && !RallyShot->CanBeReflected(); ++Step)
		{
			Advance(1);
			const double Size = RallyShot->GetVisualMesh()->GetRelativeScale3D().X;
			bSwelled |= Size > StartSize * 1.3;
			bCollapsed |= bSwelled && Size < StartSize * .65 && !RallyShot->CanBeReflected();
		}
		if (Return == 3) { TestTrue(TEXT("Heavy feint contracts before release"), bCollapsed); }
		if (Return == 4)
		{
			CheckLane(*RallyShot, LockOrigin);
			TestTrue(TEXT("Blocked lane is never chosen"), FVector::DotProduct(RallyShot->GetVelocity(), BlockedSide) < 0.);
			Player->SetActorLocation(LockOrigin);
		}
		else { CheckAim(*RallyShot); }
	}
	TestTrue(TEXT("Final counter can be parried"), RallyShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	RallyShot->GetContactComponent()->ResolveProjectileContact(Rally);
	const auto CheckBurst = [&](ARLEnemyCharacter* Target)
	{
		const float HP = Player->GetCurrentHealth();
		TestTrue(TEXT("Final contact starts hit stop"), Player->FindComponentByClass<URLParryFeedbackComponent>()->IsHitStopActive());
		for (int32 Step = 0; Step < 10 && Target->IsPoolActive(); ++Step) { Advance(1); }
		TestFalse(TEXT("Rally victory alone defeats the mini-boss"), Target->IsPoolActive());
		TestEqual(TEXT("Burst is harmless"), Player->GetCurrentHealth(), HP);
		for (TActorIterator<ARLExpandingRingAttack> It(World); It; ++It)
		{
			TestFalse(TEXT("Victory creates no damaging ring"), It->IsPoolActive() && It->GetOwner() == Target);
		}
	};
	CheckBurst(Rally);
	TestTrue(TEXT("Pool restores rally mesh"), Rally->GetMesh()->GetRelativeScale3D().Equals(NormalScale));
	TestEqual(TEXT("Pool restores original maximum"), Rally->FindComponentByClass<URLHealthComponent>()->GetMaxHealth(), NormalHP);
	Advance(7);
	TestNull(TEXT("Transfer marker waits for the wavefront"), Escort->FindComponentByClass<UTextRenderComponent>());
	Advance(10);
	TestNotNull(TEXT("Transfer marker appears on arrival"), Escort->FindComponentByClass<UTextRenderComponent>());
	TestNotNull(TEXT("Defeat still protects player"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(7);
	TestNull(TEXT("Defeat releases escorts after 1s"), Player->FindComponentByClass<URLRallyFocusComponent>());
	auto* EscortAttack = Escort->FindComponentByClass<URLEnemyAttackComponent>();
	TestTrue(TEXT("First wave charges surviving escort"), EscortAttack->IsOvercharged());
	FRLWaveDefinition ChargedWave;
	ChargedWave.DefaultProjectileDefinition = NormalDefinition;
	EscortAttack->ApplyWaveDefinition(ChargedWave);
	EscortAttack->StartFiring();
	Advance(2);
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
	TestEqual(TEXT("No transfer damage bonus"), ChargedShot->GetDamageAmount(), IncomingDamage);
	Escort->SetShieldEmitter(true);
	const float CounterSpeed = ChargedShot->GetTravelSpeed() * 1.5f;
	ChargedShot->GetContactComponent()->ResolveProjectileContact(Escort);
	TInlineComponentArray<UStaticMeshComponent*> EscortMeshes(Escort);
	TestTrue(TEXT("Counter hit shows resonance on the shield"), EscortMeshes.ContainsByPredicate(
		[](const UStaticMeshComponent* Mesh)
		{
			return Mesh->GetAttachParent() && Mesh->GetAttachParent()->GetFName() == TEXT("ShieldVisual") &&
				Mesh->IsVisible() && !Mesh->bHiddenInGame && Mesh->GetMaterial(0);
		}));
	TestFalse(TEXT("Escort telegraphs before counter"), ChargedShot->CanBeReflected());
	Advance(8);
	TestTrue(TEXT("Counter does not start a duel"), ChargedShot->IsEscortCounter() && !ChargedShot->IsBossRallyShot() &&
		!Player->FindComponentByClass<URLRallyFocusComponent>());
	TestTrue(TEXT("Counter returns 50 percent faster"), FMath::IsNearlyEqual(ChargedShot->GetTravelSpeed(), CounterSpeed, .1f));
	TestTrue(TEXT("First contact saves shield"), Escort->IsShieldEmitterActive());
	TestTrue(TEXT("Player can re-parry"), ChargedShot->Reflect(Player, Player, FVector::ForwardVector, {}));
	ChargedShot->GetContactComponent()->ResolveProjectileContact(Escort);
	TestFalse(TEXT("Re-parry opens shield"), Escort->IsShieldEmitterActive());
	if (ChargedShot->IsPoolActive()) { ChargedShot->ReturnToPool(); }
	const FVector Direct = (Player->GetActorLocation() - Escort->GetActorLocation()).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Direct);
	Player->GetCharacterMovement()->Velocity = Side * 500.;
	Advance(15);
	auto* FirstShot = FindVolley();
	if (!TestNotNull(TEXT("Next burst first shot"), FirstShot)) { return false; }
	TestTrue(TEXT("Pair begins with direct shot"), FirstShot->GetVelocity().GetSafeNormal2D().Dot(Direct) > .999);
	FirstShot->ReturnToPool();
	Advance(7);
	auto* SecondShot = FindVolley();
	if (!TestNotNull(TEXT("Next burst follow-up"), SecondShot)) { return false; }
	TestTrue(TEXT("Second shot leads movement"), SecondShot->GetVelocity().GetSafeNormal2D().Dot(Side) > .04);
	Player->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	SecondShot->ReturnToPool();
	TestNull(TEXT("First wave never promotes"), Escort->FindComponentByClass<URLChamberPracticeComponent>());
	EnemyPool->ReleaseEnemy(Escort);
	TestFalse(TEXT("Pooling clears charge"), EscortAttack->IsOvercharged());
	TestFalse(TEXT("Rally enemy returns to the existing enemy pool"), Rally->IsPoolActive());
	TestNull(TEXT("Pooling removes the practice rule"), Rally->FindComponentByClass<URLChamberPracticeComponent>());

	Player->SetActorLocation(FVector(-1100, 0, 100));
	for (int32 Limit : {2, 3})
	{
		auto Group = MakeShared<URLEnemyAttackComponent::FEscortCounters>();
		Group->Limit = Limit;
		TArray<ARLEnemyCharacter*> Guards;
		TArray<ARLProjectile*> Incoming;
		for (int32 I = 0; I <= Limit + 1; ++I)
		{
			auto* Guard = AcquireEnemy(FVector(500, I * 300, 100));
			if (!TestNotNull(TEXT("Counter guard"), Guard)) { return false; }
			Guards.Add(Guard);
			Guard->SetShieldEmitter(true);
			auto* Attack = Guard->FindComponentByClass<URLEnemyAttackComponent>();
			Attack->EnableOvercharge(Group->Shooters++, Group);
			if (I > Limit) { break; }
			auto* Ball = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(),
				FTransform(Guard->GetActorLocation() - FVector(130, 0, 0)), Guard, Guard);
			if (!TestNotNull(TEXT("Counter ball"), Ball)) { return false; }
			Incoming.Add(Ball);
			Ball->InitializeFromDefinition(NormalDefinition, Player);
			if (!TestTrue(TEXT("Return test shot"), Ball->Reflect(Player, Player, FVector::ForwardVector, {}))) { return false; }
			TestEqual(TEXT("Reserve at most the room limit"), Attack->TryCounterShot(*Ball), I < Limit);
		}
		Incoming.Last()->GetContactComponent()->ResolveProjectileContact(Guards[Limit]);
		TestFalse(TEXT("Excess return breaks shield"), Guards[Limit]->IsShieldEmitterActive());
		Advance(8);
		TestTrue(TEXT("Re-parry frees a slot"), Incoming[0]->Reflect(Player, Player, FVector::ForwardVector, {}));
		TestFalse(TEXT("No chain counter"), Guards.Last()->TryHandleReflectedProjectile(*Incoming[0]));
		auto* NextBall = ProjectilePool->AcquireProjectile(ARLProjectile::StaticClass(),
			FTransform(Guards.Last()->GetActorLocation() - FVector(130, 0, 0)), Guards.Last(), Guards.Last());
		if (!TestNotNull(TEXT("Replacement ball"), NextBall)) { return false; }
		NextBall->InitializeFromDefinition(NormalDefinition, Player);
		TestTrue(TEXT("New player return"), NextBall->Reflect(Player, Player, FVector::ForwardVector, {}));
		TestTrue(TEXT("Next shot can use slot"), Guards.Last()->TryHandleReflectedProjectile(*NextBall));
		for (auto* Guard : Guards) { EnemyPool->ReleaseEnemy(Guard); }
		TestFalse(TEXT("Pooling cancels held counter"), NextBall->IsPoolActive());
		for (auto* Ball : Incoming) { if (Ball->IsPoolActive()) { Ball->ReturnToPool(); } }
	}
	TArray<ARLEnemyCharacter*> Squad;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		auto* Soldier = AcquireEnemy(FVector(100, 300 * Index, 100));
		if (!Soldier) { return false; }
		Squad.Add(Soldier);
	}
	// Verify both volleys independently of ordinary AI shots.
	{
		auto* Split = NewObject<URLRallyFocusComponent>(Player);
		Split->RegisterComponent();
		TArray<TWeakObjectPtr<ARLEnemyCharacter>> Guards{Squad[2], Squad[1]};
		Split->Start(*Squad[0], Guards, NormalDefinition);
		TestTrue(TEXT("Two groups reserve time for both warnings"), FMath::IsNearlyEqual(Split->BeginVolley(), 1.4, .001));
		auto CollectShots = [World](ARLEnemyCharacter* Shooter)
		{
			int32 Count = 0;
			for (TActorIterator<ARLProjectile> It(World); It; ++It)
			{
				if (It->IsPoolActive() && It->GetOwner() == Shooter)
				{
					++Count;
					It->ReturnToPool();
				}
			}
			return Count;
		};
		const FVector FirstTarget = Player->GetActorLocation();
		const FVector EscapeTarget = FirstTarget + FVector(0, 650, 0);
		Advance(10);
		Player->SetActorLocation(EscapeTarget);
		Advance(8);
		TestEqual(TEXT("Left fires first"), CollectShots(Squad[1]), 1);
		TestEqual(TEXT("Right holds fire"), CollectShots(Squad[2]), 0);
		Player->SetActorLocation(FirstTarget);
		Advance(8);
		TestEqual(TEXT("No duplicate left shot"), CollectShots(Squad[1]), 0);
		TestEqual(TEXT("Second group shows a full warning"), CollectShots(Squad[2]), 0);
		Advance(4);
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->GetOwner() == Squad[2])
			{
				const FVector Lane = (EscapeTarget - Squad[2]->GetActorLocation()).GetSafeNormal2D();
				TestTrue(TEXT("Second volley locks the escape position"), Lane.Dot(It->GetVelocity().GetSafeNormal2D()) > .999);
			}
		}
		TestEqual(TEXT("Right follows after 0.6 seconds"), CollectShots(Squad[2]), 1);
		TestNull(TEXT("Volley releases both escorts"), Player->FindComponentByClass<URLRallyFocusComponent>());
	}
	auto* Advanced = Squad[0];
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
	const float Speeds[] = {1365.f, 1911.f, 2184.f, 1911.f, 1365.f, 1911.f};
	for (int32 Beat = 0; Beat < 6; ++Beat)
	{
		const FVector Anchor = Advanced->GetActorLocation();
		TestTrue(TEXT("Rally return accepted"), Fast->Reflect(Player, Player, FVector::ForwardVector, {}));
		Fast->GetContactComponent()->ResolveProjectileContact(Advanced);
		TestTrue(TEXT("Barrier holds through sixth hit"), Advanced->IsShieldEmitterActive());
		if (Beat == 2)
		{
			Advance(10);
			TestTrue(TEXT("Heavy return has a delayed release"), Fast->IsReflected());
		}
		// Move after the heavy warning brightens, before the projectile is released.
		Player->AddActorWorldOffset(FVector(0, Beat % 2 ? -120.f : 120.f, 0));
		if (Beat == 1) { Advance(18); RollThroughPulse(); }
		for (int32 Step = 0; Step < 42 && !Fast->CanBeReflected(); ++Step) { Advance(1); }
		if (Beat == 0 || Beat == 4) { CheckLane(*Fast, Player->GetActorLocation()); }
		else { CheckAim(*Fast); }
		TestTrue(TEXT("Same opponent returns the ball"), Fast->GetOwner() == Advanced && !Fast->IsReflected());
		if (Beat % 2 == 1) { TestTrue(TEXT("Advanced return sidesteps"), FVector::Dist2D(Advanced->GetActorLocation(), Anchor) > 300.); }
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
		TestEqual(TEXT("Split on fourth counter"), Sides, Beat == 3 ? 2 : 0);
	}
	Fast->Reflect(Player, Player, FVector::ForwardVector, {});
	Fast->GetContactComponent()->ResolveProjectileContact(Advanced);
	TestEqual(TEXT("Final contact does not pierce escort shield"), Squad[1]->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), ProtectedHealth);
	CheckBurst(Advanced);
	TestTrue(TEXT("Winning preserves escort shield"), Squad[1]->IsShieldEmitterActive());
	TestEqual(TEXT("Successor starts at full advanced health"), Squad[1]->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), 12.f);
	TestEqual(TEXT("Exposed escort takes no damage"), Squad[2]->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), 5.f);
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
	TestNotNull(TEXT("Transfer grants recovery"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(20);
	TestNull(TEXT("Transfer releases escorts"), Player->FindComponentByClass<URLRallyFocusComponent>());
	Advance(20);
	auto* InheritedShot = FindRallyShot();
	if (!TestNotNull(TEXT("Successor opens a new rally"), InheritedShot)) { return false; }
	for (int32 Hit = 1; Hit <= 8; ++Hit)
	{
		TestTrue(TEXT("Successor shot reflected"), InheritedShot->Reflect(Player, Player, FVector::ForwardVector, {}));
		TestTrue(TEXT("Each return bypasses escort shields"), InheritedShot->GetCollisionSphere()->GetMoveIgnoreActors().Contains(Squad[2]));
		InheritedShot->GetContactComponent()->ResolveProjectileContact(Squad[2]);
		TestTrue(TEXT("Escort overlap preserves the live rally"), InheritedShot->IsPoolActive() && !InheritedShot->IsFadingOut());
		InheritedShot->GetContactComponent()->ResolveProjectileContact(Squad[1]);
		if (Hit < 8)
		{
			if (Hit == 2) { Advance(18); RollThroughPulse(); }
			for (int32 Step = 0; Step < 42 && !InheritedShot->CanBeReflected(); ++Step) { Advance(1); }
			if (Hit == 1 || Hit == 5) { CheckLane(*InheritedShot, Player->GetActorLocation()); }
			else { CheckAim(*InheritedShot); }
		}
	}
	CheckBurst(Squad[1]);
	TestFalse(TEXT("Successor defeated"), Squad[1]->IsPoolActive());
	Advance(33);
	for (int32 Index = 2; Index < Squad.Num(); ++Index)
	{
		TestNull(TEXT("No chain promotion"), Squad[Index]->FindComponentByClass<URLChamberPracticeComponent>());
	}
	for (int32 Index = 2; Index < Squad.Num(); ++Index) { EnemyPool->ReleaseEnemy(Squad[Index]); }
	// Run the third room with two surviving heirs, then with every escort removed first.
	for (int32 Count : {4, 1})
	{
		Player->SetActorLocation(FVector(-1100, 0, 100));
		TArray<ARLEnemyCharacter*> Chain;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			auto* Member = AcquireEnemy(FVector(300, Index * 260, 100));
			if (!Member) { return false; }
			Member->SetShieldEmitter(true);
			Chain.Add(Member);
		}
		if (!URLChamberPracticeComponent::StartRallyGroup(Chain, NormalDefinition, true, true)) { return false; }
		for (int32 Index = Count; Index < Chain.Num(); ++Index) { EnemyPool->ReleaseEnemy(Chain[Index]); }
		for (int32 Stage = 0; Stage < FMath::Min(Count, 3); ++Stage)
		{
			auto* Leader = Chain[Stage];
			if (!TestNotNull(TEXT("Next rally leader"), Leader->FindComponentByClass<URLChamberPracticeComponent>())) { return false; }
			TestFalse(TEXT("Promoted escort sheds counter role"), Leader->FindComponentByClass<URLEnemyAttackComponent>()->IsOvercharged());
			for (int32 Step = 0; Step < 90 && !FindRallyShot(); ++Step) { Advance(1); }
			auto* Ball = FindRallyShot();
			if (!TestNotNull(TEXT("Chain opens"), Ball)) { return false; }
			TestTrue(TEXT("Only the active leader serves"), Ball->GetOwner() == Leader);
			for (int32 Hit = 1; Hit <= 6 + Stage; ++Hit)
			{
				if (!TestTrue(TEXT("Chain return"), Ball->Reflect(Player, Player, FVector::ForwardVector, {}))) { return false; }
				Ball->GetContactComponent()->ResolveProjectileContact(Leader);
				if (Hit == 6 + Stage) { break; }
				const FVector BeforeStep = Leader->GetActorLocation();
				int32 Steps = 0;
				while (Steps < 42 && !Ball->CanBeReflected())
				{
					if (Hit == 2 && Stage == 2 && Steps == 18) { RollThroughPulse(); }
					Advance(1);
					++Steps;
				}
				if (!TestTrue(TEXT("Chain continues until goal"), Leader->IsPoolActive() && Ball->CanBeReflected())) { return false; }
				if (Hit == 2) { TestEqual(TEXT("Only final heir sends pulse"), Steps >= 37, Stage == 2); }
				if (Hit == 1 && Stage == 2) { TestTrue(TEXT("Fast final heir"), Ball->GetTravelSpeed() > 1200.f); }
				if (Stage == 0 && Hit == 4) { CheckLane(*Ball, Player->GetActorLocation()); }
				if (Stage > 0 && (Hit == 1 || Hit == 5))
				{
					const FVector Step = Leader->GetActorLocation() - BeforeStep;
					TestTrue(FString::Printf(TEXT("Heir %d moves before cross %d (%.0f cm)"), Stage, Hit, Step.Size2D()), Step.Size2D() > 300.);
					CheckLane(*Ball, Player->GetActorLocation(), Step);
				}
				for (TActorIterator<ARLProjectile> It(World); It; ++It)
				{
					if (It->IsPoolActive() && It->GetOwner() == Leader && !It->IsBossRallyShot()) { It->ReturnToPool(); }
				}
			}
			CheckBurst(Leader);
		}
		Advance(34);
		TestNull(TEXT("No further rally"), FindRallyShot());
		if (Count > 3)
		{
			TestNull(TEXT("Third promotion prohibited"), Chain[3]->FindComponentByClass<URLChamberPracticeComponent>());
			EnemyPool->ReleaseEnemy(Chain[3]);
		}
	}
	auto* Challenger = AcquireEnemy(Player->GetActorLocation() + FVector(1100, 0, 0));
	if (!Challenger || !URLChamberPracticeComponent::StartRally(*Challenger, NormalDefinition)) { return false; }
	for (int32 Hit = 0; Hit < 2; ++Hit)
	{
		for (int32 Step = 0; Step < 400 && !FindRallyShot(); ++Step) { Advance(1); }
		auto* Ball = FindRallyShot();
		if (!TestTrue(TEXT("Miss test receives ball"), Ball && Ball->Reflect(Player, Player, FVector::ForwardVector, {}))) { return false; }
		Ball->GetContactComponent()->ResolveProjectileContact(Challenger);
	}
	const float BeforeMiss = Player->GetCurrentHealth();
	Advance(28);
	TestTrue(TEXT("Standing in the pulse costs health"), Player->GetCurrentHealth() < BeforeMiss);
	TestFalse(TEXT("Missed roll breaks duel before return"), Challenger->FindComponentByClass<URLChamberPracticeComponent>()->IsInRallyDuel());
	EnemyPool->ReleaseEnemy(Challenger);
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
	TestTrue(TEXT("Source shield consumes invalid returns"), Source->TryAbsorbReflectedProjectile());
	TestTrue(TEXT("Source shield stays locked"), Source->IsShieldEmitterActive());
	TestEqual(TEXT("Linked pair health"), Source->FindComponentByClass<URLHealthComponent>()->GetMaxHealth(), 8.f);
	auto* CorrectShot = FireReflectedFrom(*Source);
	if (!TestNotNull(TEXT("Reflected source shot"), CorrectShot)) { return false; }
	FLinearColor Tint;
	FText Icon;
	TestTrue(TEXT("Cross source identity has visible presentation"), CorrectShot->GetLaunchOriginPresentation(Tint, Icon));
	TestEqual(TEXT("Source icon persists through player reflection"), Icon.ToString(), FString(TEXT("+")));
	CorrectShot->GetContactComponent()->ResolveProjectileContact(Receiver);
	TestFalse(TEXT("The correct source shot opens the receiver"), Receiver->IsShieldEmitterActive());
	TestTrue(TEXT("Source still needs its own cross-return"), Source->IsShieldEmitterActive());
	Advance(101);
	TestTrue(TEXT("Partner restores barrier after five seconds"), Receiver->IsShieldEmitterActive());
	auto Cross = [&](ARLEnemyCharacter* From, ARLEnemyCharacter* To)
	{
		auto* Ball = FireReflectedFrom(*From);
		if (!TestNotNull(TEXT("Pair return"), Ball)) { return; }
		Ball->GetContactComponent()->ResolveProjectileContact(To);
	};
	Cross(Receiver, Source);
	TestFalse(TEXT("Reverse return breaks orange shield"), Source->IsShieldEmitterActive());
	Cross(Source, Receiver);
	const FVector Stationary = Receiver->GetActorLocation();
	Advance(55);
	TestTrue(TEXT("Linked stagger stops both"), !Receiver->IsShieldEmitterActive() &&
		!Source->IsShieldEmitterActive() && Stationary.Equals(Receiver->GetActorLocation(), 1.));
	Advance(7);
	TestTrue(TEXT("Both shields restored after stagger"), Receiver->IsShieldEmitterActive() && Source->IsShieldEmitterActive());
	Receiver->FindComponentByClass<URLHealthComponent>()->ApplyDamage(100.f);
	TestFalse(TEXT("Survivor loses shield"), Source->IsShieldEmitterActive());
	Advance(105);
	TestFalse(TEXT("Enraged survivor cannot restore shield"), Source->IsShieldEmitterActive());
	EnemyPool->ReleaseEnemy(Source);
	Receiver = AcquireEnemy(FVector(200, 500, 100));
	Source = AcquireEnemy(FVector(200, -500, 100));
	if (!Receiver || !Source || !URLChamberPracticeComponent::StartCrossReturn(*Receiver, *Source, true)) { return false; }
	TestEqual(TEXT("Advanced health"), Source->FindComponentByClass<URLHealthComponent>()->GetMaxHealth(), 12.f);
	Cross(Source, Receiver);
	TestTrue(TEXT("First advanced hit leaves shield up"), Receiver->IsShieldEmitterActive());
	Cross(Source, Receiver);
	TestFalse(TEXT("Second advanced hit breaks shield"), Receiver->IsShieldEmitterActive());
	Advance(82);
	TestTrue(TEXT("Advanced recovery"), Receiver->IsShieldEmitterActive());
	Cross(Receiver, Source);
	Cross(Receiver, Source);
	Advance(11); // Let the original cross-return stun expire.
	const FVector ExposedGunPosition = Source->GetActorLocation();
	TestEqual(TEXT("Exposed gun still takes melee damage"), Source->TakeBatHit(4.f, Player), 4.f);
	Advance(7);
	TestTrue(TEXT("Bat hit also stops the exposed gun"), ExposedGunPosition.Equals(Source->GetActorLocation(), 1.));
	TestTrue(TEXT("One backflow leaves advanced partner shield"), Receiver->IsShieldEmitterActive());
	TestFalse(TEXT("Interrupted partner cannot counter"), Receiver->ProvokeBatCounter());
	Source->TakeBatHit(4.f, Player);
	TestFalse(TEXT("Second backflow breaks partner shield"), Receiver->IsShieldEmitterActive());
	Advance(62);
	TestTrue(TEXT("Pair recovers after bat opening"), Receiver->IsShieldEmitterActive() && Source->IsShieldEmitterActive());
	TestTrue(TEXT("The reused enemy no longer requires a bat hit"), !Receiver->RequiresBatHit());
	EnemyPool->ReleaseEnemy(Receiver);
	EnemyPool->ReleaseEnemy(Source);
	Player->ToggleInvincibility();
	const FVector Hero = Player->GetActorLocation();
	Receiver = AcquireEnemy(Hero + FVector(600, 450, 0));
	Source = AcquireEnemy(Hero + FVector(800, -450, 0));
	auto* PairEscort = AcquireEnemy(Hero + FVector(1600, 800, 0));
	if (!Receiver || !Source || !PairEscort) { return false; }
	TStrongObjectPtr<URLLinearChamberComponent> PairRoom(NewObject<URLLinearChamberComponent>(Source));
	FRLWaveDefinition PairWave;
	PairWave.DefaultProjectileDefinition = NormalDefinition;
	TArray<ARLEnemyCharacter*> PairGroup{Receiver, Source, PairEscort};
	for (auto* Unit : PairGroup) { Unit->FindComponentByClass<URLEnemyAttackComponent>()->ApplyWaveDefinition(PairWave); }
	if (!TestTrue(TEXT("Linked attack setup"), URLChamberPracticeComponent::StartCrossReturn(
		*Receiver, *Source, false, PairRoom->GetChargeMaterial(), PairGroup))) { return false; }
	auto* Dash = Receiver->FindComponentByClass<URLBossChargeComponent>();
	if (!TestNotNull(TEXT("Runner charge"), Dash)) { return false; }
	auto* EscortAttack4 = PairEscort->FindComponentByClass<URLEnemyAttackComponent>();
	TestTrue(TEXT("Orange can be provoked"), Source->ProvokeBatCounter());
	TestTrue(TEXT("Cyan can be provoked"), Receiver->ProvokeBatCounter());
	Advance(8);
	TSet<AActor*> Origins;
	for (TActorIterator<ARLProjectile> It(World); It; ++It)
	{
		if (!It->IsPoolActive()) { continue; }
		for (auto* Unit : {Receiver, Source})
		{
			if (It->WasLaunchedBy(Unit) && Unit->FindComponentByClass<URLEnemyAttackComponent>()->IsBatCounter(**It))
			{
				TestEqual(TEXT("Linked counter speed at range"), It->GetTravelSpeed(), 810.f);
				Origins.Add(Unit);
			}
		}
	}
	TestEqual(TEXT("Both counters preserve origin"), Origins.Num(), 2);
	for (int32 Step = 0; Step < 160 && !Dash->IsPreparingCharge(); ++Step) { Advance(1); }
	TestTrue(TEXT("Cooperative charge telegraphed"), Dash->IsPreparingCharge());
	TestFalse(TEXT("PairEscort holds fire during charge"), EscortAttack4->IsExperimentAttackAllowed());
	TestTrue(TEXT("Cooperative rush includes tracking and hold"), Dash->GetWarningDuration() >= 2.5f);
	const FVector StartOfRush = Receiver->GetActorLocation();
	Player->SetActorLocation((Source->GetActorLocation() + StartOfRush) * .5);
	for (int32 Step = 0; Step < 75 && !Dash->IsDirectionLocked(); ++Step) { Advance(1); }
	TestTrue(TEXT("Steering during the warning finds the gunner"), Dash->IsDirectionLocked() && Dash->IsPartnerInPath());
	const FRotator FixedAim = Receiver->GetActorRotation();
	Player->SetActorLocation(Hero);
	Advance(15);
	TestTrue(TEXT("The runner holds the same lane after a sidestep"), Dash->IsDirectionLocked() &&
		Receiver->GetActorLocation().Equals(StartOfRush,1.) && Receiver->GetActorRotation().Equals(FixedAim,.1));
	TestFalse(TEXT("Escorts still hold during the fixed warning"), EscortAttack4->IsExperimentAttackAllowed());
	Cross(Source, Receiver);
	TestFalse(TEXT("Cross return interrupts charge"), Dash->IsActive());
	TestTrue(TEXT("PairEscort resumes"), EscortAttack4->IsExperimentAttackAllowed());
	Source->FindComponentByClass<URLHealthComponent>()->ApplyDamage(100.f);
	Advance(15);
	TestTrue(TEXT("Surviving runner charges without barrier"), Dash->IsActive() && !Receiver->IsShieldEmitterActive());
	TestTrue(TEXT("Solo charge still tracks before locking"), Dash->IsPreparingCharge() && !Dash->IsDirectionLocked());
	for (int32 Step = 0; Step < 40 && !Dash->IsDirectionLocked(); ++Step) { Advance(1); }
	TestTrue(TEXT("Solo lock cannot signal a partner impact"), Dash->IsDirectionLocked() && !Dash->IsPartnerInPath());
	Receiver->TakeBatHit(4.f, Player);
	TestFalse(TEXT("Bat interrupts the unshielded survivor's dash"), Dash->IsActive());
	EnemyPool->ReleaseEnemy(Receiver);
	EnemyPool->ReleaseEnemy(PairEscort);
	TestNull(TEXT("Charge removed on pool return"), Receiver->FindComponentByClass<URLBossChargeComponent>());
	Receiver = AcquireEnemy(Hero + FVector(610, 380, 0));
	Source = AcquireEnemy(Hero + FVector(610, -380, 0));
	PairEscort = AcquireEnemy(Hero + FVector(880, 0, 0));
	auto* DistantEscort = AcquireEnemy(Hero + FVector(2400, 0, 0));
	if (!Receiver || !Source || !PairEscort || !DistantEscort) { return false; }
	PairGroup = {Receiver, Source, PairEscort, DistantEscort};
	for (auto* Unit : PairGroup) { Unit->FindComponentByClass<URLEnemyAttackComponent>()->ApplyWaveDefinition(PairWave); }
	auto* NearHP = PairEscort->FindComponentByClass<URLHealthComponent>();
	auto* FarHP = DistantEscort->FindComponentByClass<URLHealthComponent>();
	for (auto* Unit : {PairEscort, DistantEscort})
	{
		Unit->SetShieldEmitter(false);
		Unit->FindComponentByClass<URLHealthComponent>()->InitializeHealth(10.f);
	}
	if (!URLChamberPracticeComponent::StartCrossReturn(*Receiver, *Source, true, PairRoom->GetChargeMaterial(), PairGroup)) { return false; }
	Dash = Receiver->FindComponentByClass<URLBossChargeComponent>();
	EscortAttack4 = PairEscort->FindComponentByClass<URLEnemyAttackComponent>();
	Cross(Receiver, Source);
	TestFalse(TEXT("Partial damage cannot trigger protection"), Dash->IsActive());
	Cross(Receiver, Source);
	TestTrue(TEXT("Exposed gun triggers rescue telegraph"), Dash->IsPreparingCharge());
	TestEqual(TEXT("Rescue uses full twin warning"), Dash->GetWarningDuration(), 2.5f);
	TestFalse(TEXT("Escorts wait for rescue"), EscortAttack4->IsExperimentAttackAllowed());
	Source->TakeBatHit(1.f, Player);
	TestFalse(TEXT("First backflow cancels rescue"), Dash->IsActive());
	TestTrue(TEXT("Partial backflow keeps barrier"), Receiver->IsShieldEmitterActive());
	TestTrue(TEXT("Cancel resumes escorts"), EscortAttack4->IsExperimentAttackAllowed());
	Source->TakeBatHit(1.f, Player);
	TestEqual(TEXT("Overlapping discharges damage escort once"), NearHP->GetCurrentHealth(), 8.f);
	TestEqual(TEXT("Outside discharge radius"), FarHP->GetCurrentHealth(), 10.f);
	Advance(64);
	Cross(Source, Receiver);
	Cross(Source, Receiver);
	TestFalse(TEXT("Cover fire telegraph pauses escorts"), EscortAttack4->IsExperimentAttackAllowed());
	Advance(12);
	TestFalse(TEXT("Gun holds during warning"), EscortAttack4->IsExperimentAttackAllowed());
	Advance(6);
	TestTrue(TEXT("Protection volley fired"), [&]()
	{
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->WasLaunchedBy(Source) && !It->IsReflected() &&
				FMath::IsNearlyEqual(It->GetTravelSpeed(), 1080.f)) { return true; }
		}
		return false;
	}());
	Receiver->TakeBatHit(1.f, Player);
	TestTrue(TEXT("Backflow interrupts remaining volley"), EscortAttack4->IsExperimentAttackAllowed());
	Advance(16);
	Receiver->TakeBatHit(1.f, Player);
	TestFalse(TEXT("Late double break still staggers"), Source->IsShieldEmitterActive());
	TestEqual(TEXT("Late double break has no explosion"), NearHP->GetCurrentHealth(), 8.f);
	Source->SetActorLocation(Hero + FVector(350, 0, 0));
	Receiver->FindComponentByClass<URLHealthComponent>()->ApplyDamage(100.f);
	TestFalse(TEXT("Enraged gun silences escorts immediately"), EscortAttack4->IsExperimentAttackAllowed());
	Advance(18);
	TestFalse(TEXT("The first volley starts inside the escort grace period"), EscortAttack4->IsExperimentAttackAllowed());
	Advance(4);
	TestTrue(TEXT("Escort fire is allowed again after one second"), EscortAttack4->IsExperimentAttackAllowed());
	Advance(14);
	const FVector ReloadLocation = Source->GetActorLocation();
	TestTrue(TEXT("Gun cannot retreat all the way to its preferred range in one burst"),
		FVector::Dist2D(Hero, ReloadLocation) < 505.);
	Advance(20);
	TestTrue(TEXT("The end of the fan leaves time to approach"), ReloadLocation.Equals(Source->GetActorLocation(), 1.));
	Advance(10);
	TestFalse(TEXT("Gun resumes after reloading"), ReloadLocation.Equals(Source->GetActorLocation(), 1.));
	for (auto* Unit : {Source, PairEscort, DistantEscort}) { EnemyPool->ReleaseEnemy(Unit); }

	using ECrossGroup = URLChamberPracticeComponent::ECrossGroup;
	const auto StartRelayGroup = [&](ECrossGroup Group)
	{
		Receiver = AcquireEnemy(Hero + FVector(0, 700, 0));
		Source = AcquireEnemy(Hero + FVector(0, -700, 0));
		PairEscort = AcquireEnemy(Hero + FVector(1150, 0, 0));
		if (!Receiver || !Source || !PairEscort) { return false; }
		PairGroup = {Receiver, Source, PairEscort};
		for (auto* Unit : PairGroup) { Unit->FindComponentByClass<URLEnemyAttackComponent>()->ApplyWaveDefinition(PairWave); }
		EscortAttack4 = PairEscort->FindComponentByClass<URLEnemyAttackComponent>();
		return URLChamberPracticeComponent::StartCrossReturn(*Receiver, *Source, true, PairRoom->GetChargeMaterial(), PairGroup, Group);
	};
	const auto CountPairShots = [&](ARLEnemyCharacter* Shooter, float Speed)
	{
		int32 Count = 0;
		for (TActorIterator<ARLProjectile> It(World); It; ++It)
		{
			if (It->IsPoolActive() && It->WasLaunchedBy(Shooter) && !It->IsReflected() &&
				FMath::IsNearlyEqual(It->GetTravelSpeed(), Speed, 1.f)) { ++Count; }
		}
		return Count;
	};
	// Interrupt a real three-shot burst while the advanced gunner still has one shield hit left.
	Receiver = AcquireEnemy(Hero + FVector(0, 740, 0));
	Source = AcquireEnemy(Hero + FVector(0, -870, 0));
	PairEscort = AcquireEnemy(Hero + FVector(355, -920, 0));
	DistantEscort = AcquireEnemy(Hero + FVector(300, 570, 0));
	if (!Receiver || !Source || !PairEscort || !DistantEscort) { return false; }
	PairGroup = {Receiver, Source, PairEscort, DistantEscort};
	for (auto* Unit : PairGroup) { Unit->FindComponentByClass<URLEnemyAttackComponent>()->ApplyWaveDefinition(PairWave); }
	PairEscort->SetShieldEmitter(true);
	if (!URLChamberPracticeComponent::StartCrossReturn(*Receiver, *Source, true, PairRoom->GetChargeMaterial(), PairGroup))
	{
		return false;
	}
	const auto IsSuppressed = [](ARLEnemyCharacter* Unit) { return Unit->GetCharacterMovement()->MovementMode == MOVE_None; };
	Cross(Source, Source);
	Cross(Source, Receiver);
	TestFalse(TEXT("Same-origin and orange hits do not overload the gunner"), IsSuppressed(PairEscort));
	for (int32 Step = 0; Step < 30 && !CountPairShots(Source, 945.f); ++Step) { Advance(1); }
	TestEqual(TEXT("First shot is in flight"), CountPairShots(Source, 945.f), 1);
	const float EscortHealthBeforePulse = PairEscort->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth();
	Cross(Receiver, Source);
	TestTrue(TEXT("Cyan hit stuns the nearby escort before gunner shield breaks"),
		IsSuppressed(PairEscort) && Source->IsShieldEmitterActive());
	TestFalse(TEXT("The runner is not a second overload center"), IsSuppressed(DistantEscort));
	TestTrue(TEXT("Single overload preserves escort shield and health"), PairEscort->IsShieldEmitterActive() &&
		PairEscort->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth() == EscortHealthBeforePulse);
	Advance(11);
	TestEqual(TEXT("Interrupt cancels both remaining rounds, not the shot in flight"), CountPairShots(Source, 945.f), 1);
	Cross(Receiver, Source);
	TestFalse(TEXT("Second return still breaks the shield"), Source->IsShieldEmitterActive());
	Advance(14);
	TestTrue(TEXT("First pulse cannot release a refreshed stun"), IsSuppressed(PairEscort));
	Advance(12);
	TestFalse(TEXT("Escort recovers after the last pulse"), IsSuppressed(PairEscort));
	Cross(Receiver, Source);
	TestTrue(TEXT("A cyan return to an exposed gunner can also overload"), IsSuppressed(PairEscort));
	EnemyPool->ReleaseEnemy(PairEscort);
	PairEscort = AcquireEnemy(Hero + FVector(640, -870, 0));
	if (!PairEscort) { return false; }
	TestFalse(TEXT("Pooled escort does not inherit stun"), IsSuppressed(PairEscort));
	PairEscort->SetTutorialMovementLocked(true);
	Advance(26);
	TestTrue(TEXT("An expired overload cannot unlock a reused escort"), IsSuppressed(PairEscort));
	for (auto* Unit : {Receiver, Source, PairEscort, DistantEscort}) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartRelayGroup(ECrossGroup::Standard)) { return false; }
	PairEscort->SetActorLocation(Hero + FVector(290, -700, 0));
	Cross(Source, Receiver);
	Cross(Source, Receiver);
	Advance(18);
	TestEqual(TEXT("Cover fire begins with one shot"), CountPairShots(Source, 1080.f), 1);
	Cross(Receiver, Source);
	TestTrue(TEXT("Cyan return stops cover fire and stuns escorts"), IsSuppressed(PairEscort) &&
		EscortAttack4->IsExperimentAttackAllowed() && Source->IsShieldEmitterActive());
	Advance(9);
	TestTrue(TEXT("No additional cover rounds"), CountPairShots(Source, 1080.f) <= 1);
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartRelayGroup(ECrossGroup::RelayOpening)) { return false; }
	TestTrue(TEXT("No reserved shot on the opening pair"), EscortAttack4->IsExperimentAttackAllowed());
	Cross(Source, Receiver);
	Cross(Source, Receiver);
	TestTrue(TEXT("Opening pair still has no cover volley"), EscortAttack4->IsExperimentAttackAllowed());
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartRelayGroup(ECrossGroup::RelayReserve)) { return false; }
	Advance(13);
	TestTrue(TEXT("Cyan aims before the lead"), Receiver->IsPreparingShot());
	TestEqual(TEXT("Lead has not fired during the tell"), CountPairShots(Receiver, 855.f), 0);
	Advance(6);
	TestEqual(TEXT("Cyan fires a single lead shot"), CountPairShots(Receiver, 855.f), 1);
	TestFalse(TEXT("Escorts hold during reserve crossfire"), EscortAttack4->IsExperimentAttackAllowed());
	TestFalse(TEXT("Bat provocation cannot overlap the opening"), Source->ProvokeBatCounter());
	Advance(29);
	TestFalse(TEXT("Wait for both legs of the cross return"), EscortAttack4->IsExperimentAttackAllowed());
	Cross(Receiver, Source);
	TestTrue(TEXT("One cross return interrupts the follow-up without breaking the full shield"),
		EscortAttack4->IsExperimentAttackAllowed() && Source->IsShieldEmitterActive());
	Advance(15);
	TestEqual(TEXT("Interrupted fan is not queued"), CountPairShots(Source, 945.f), 0);
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartRelayGroup(ECrossGroup::RelayReserve)) { return false; }
	for (int32 Step = 0; Step < 90 && !EscortAttack4->IsExperimentAttackAllowed(); ++Step) { Advance(1); }
	TestEqual(TEXT("Unanswered lead produces one three-way fan"), CountPairShots(Source, 945.f), 3);
	TestTrue(TEXT("Reserve releases escort fire after the fan"), EscortAttack4->IsExperimentAttackAllowed());
	Receiver->FindComponentByClass<URLHealthComponent>()->ApplyDamage(100.f);
	EnemyPool->ReleaseEnemy(Source);
	Advance(8);
	TestFalse(TEXT("Killing the gunner early preserves the grace period"), EscortAttack4->IsExperimentAttackAllowed());
	EnemyPool->ReleaseEnemy(PairEscort);
	PairEscort = AcquireEnemy(Hero + FVector(1200, 0, 0));
	if (!PairEscort) { return false; }
	EscortAttack4 = PairEscort->FindComponentByClass<URLEnemyAttackComponent>();
	TestTrue(TEXT("No inherited pause on pool reuse"), EscortAttack4->IsExperimentAttackAllowed());
	EscortAttack4->SetExperimentAttackAllowed(false);
	Advance(16);
	TestFalse(TEXT("Old timer cannot resume a new encounter"), EscortAttack4->IsExperimentAttackAllowed());
	EnemyPool->ReleaseEnemy(PairEscort);

	const auto StartWings = [&](ECrossGroup Group)
	{
		Receiver = AcquireEnemy(Hero + FVector(0, 750, 0));
		Source = AcquireEnemy(Hero + FVector(0, -850, 0));
		PairEscort = AcquireEnemy(Hero + FVector(730, -850, 0));
		DistantEscort = AcquireEnemy(Hero + FVector(-730, -850, 0));
		PairGroup = {Receiver, Source, PairEscort, DistantEscort};
		if (PairGroup.Contains(nullptr)) { return false; }
		for (auto* Unit : PairGroup) { Unit->FindComponentByClass<URLEnemyAttackComponent>()->ApplyWaveDefinition(PairWave); }
		EscortAttack4 = PairEscort->FindComponentByClass<URLEnemyAttackComponent>();
		return URLChamberPracticeComponent::StartCrossReturn(*Receiver, *Source, true, PairRoom->GetChargeMaterial(), PairGroup, Group);
	};
	if (!StartWings(ECrossGroup::Standard)) { return false; }
	Advance(32);
	TestEqual(TEXT("Pressure starts with one cyan lead"), CountPairShots(Receiver, 855.f), 1);
	const FVector GunAnchor = Source->GetActorLocation();
	Advance(10);
	TestTrue(TEXT("Gunner holds the return lane"), GunAnchor.Equals(Source->GetActorLocation(), 1.));
	TestTrue(TEXT("Both wings close within discharge range"),
		FVector::Dist2D(GunAnchor, PairEscort->GetActorLocation()) < 650. &&
		FVector::Dist2D(GunAnchor, DistantEscort->GetActorLocation()) < 650.);
	Cross(Receiver, Source);
	TestTrue(TEXT("A single return suppresses both wings"), IsSuppressed(PairEscort) && IsSuppressed(DistantEscort));
	const FVector StunnedSpot = PairEscort->GetActorLocation();
	Advance(20);
	TestTrue(TEXT("Formation cannot drag a stunned escort"), StunnedSpot.Equals(PairEscort->GetActorLocation(), 1.));
	TestEqual(TEXT("Interrupted barrage never starts"), CountPairShots(Source, 1035.f), 0);
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartWings(ECrossGroup::Standard)) { return false; }
	Advance(32);
	Cross(Source, Receiver);
	Advance(16);
	TestEqual(TEXT("Guards cover the return flight before the burst"), CountPairShots(PairEscort, 900.f), 1);
	TestEqual(TEXT("Second wing covers the exit"), CountPairShots(DistantEscort, 900.f), 1);
	TestEqual(TEXT("The counter window is preserved"), CountPairShots(Source, 1035.f), 0);
	for (int32 Step = 0; Step < 65 && !CountPairShots(Source, 1035.f); ++Step) { Advance(1); }
	TestEqual(TEXT("Chipping the runner cannot stop the gunner's committed burst"), CountPairShots(Source, 1035.f), 1);
	Advance(5);
	TestTrue(TEXT("Barrage follows with live rounds"), CountPairShots(Source, 1035.f) >= 2);
	Cross(Receiver, Source);
	Advance(26);
	TestEqual(TEXT("Interrupted barrage has no escort follow-up"), CountPairShots(PairEscort, 900.f), 0);
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartWings(ECrossGroup::RelayOpening)) { return false; }
	const FVector RunnerStart = Receiver->GetActorLocation();
	for (int32 Step = 0; Step < 45 && !CountPairShots(Source, 945.f); ++Step) { Advance(1); }
	TestTrue(TEXT("Opening runner moves laterally before the orange shot"),
		FMath::Abs(Receiver->GetActorLocation().X - RunnerStart.X) > 350. && CountPairShots(Source, 945.f) == 1);
	TestEqual(TEXT("The two bearings do not fire simultaneously"), CountPairShots(Receiver, 792.f), 0);
	Advance(14);
	TestEqual(TEXT("Cyan follows the sidestep"), CountPairShots(Receiver, 792.f), 1);
	TestEqual(TEXT("Guards warn before firing"), CountPairShots(PairEscort, 900.f), 0);
	Advance(15);
	TestEqual(TEXT("First guard covers one retreat lane"), CountPairShots(PairEscort, 900.f), 1);
	TestEqual(TEXT("Second guard covers the other lane"), CountPairShots(DistantEscort, 900.f), 1);
	TestTrue(TEXT("Normal cadence resumes after formation fire"), EscortAttack4->IsExperimentAttackAllowed());
	Dash = Receiver->FindComponentByClass<URLBossChargeComponent>();
	for (int32 Step = 0; Step < 95 && !Dash->IsPreparingCharge(); ++Step) { Advance(1); }
	TestTrue(TEXT("The original charge follows flanking fire"), Dash->IsPreparingCharge());
	Cross(Source, Receiver);
	TestFalse(TEXT("Orange still stops a charge after the new tactics"), Dash->IsActive());
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartWings(ECrossGroup::RelayOpening)) { return false; }
	for (int32 Step = 0; Step < 60 && !CountPairShots(Receiver, 792.f); ++Step) { Advance(1); }
	TestFalse(TEXT("Wing aim has suspended ordinary fire"), EscortAttack4->IsExperimentAttackAllowed());
	Cross(Receiver, Source);
	Advance(16);
	TestTrue(TEXT("Cyan cancels both telegraphed lanes before launch"),
		IsSuppressed(PairEscort) && IsSuppressed(DistantEscort) &&
		CountPairShots(PairEscort, 900.f) == 0 && CountPairShots(DistantEscort, 900.f) == 0);
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }

	if (!StartWings(ECrossGroup::Standard)) { return false; }
	Dash = Receiver->FindComponentByClass<URLBossChargeComponent>();
	if (!TestNotNull(TEXT("Rescue charge after pool reuse"), Dash)) { return false; }
	Cross(Receiver, Source);
	Cross(Receiver, Source);
	Advance(34);
	TestTrue(TEXT("Rescue locks on the exposed gunner"), Dash->IsDirectionLocked() && Dash->IsPartnerInPath());
	Player->SetActorLocation(Hero + FVector(350, 0, 0));
	Advance(14);
	TestTrue(TEXT("Rescue still holds after sidestep"), Dash->IsDirectionLocked());
	Advance(6);
	TestTrue(TEXT("Rescue launches after the fixed hold"), Dash->IsCharging());
	Advance(14);
	TestTrue(TEXT("Rescue ends on partner contact"), !Dash->IsActive() &&
		FVector::Dist2D(Receiver->GetActorLocation(), Source->GetActorLocation()) < 110.);
	TestTrue(TEXT("Rescue releases the escorts"), EscortAttack4->IsExperimentAttackAllowed());
	for (auto* Unit : PairGroup) { EnemyPool->ReleaseEnemy(Unit); }
	return true;
}

#endif
