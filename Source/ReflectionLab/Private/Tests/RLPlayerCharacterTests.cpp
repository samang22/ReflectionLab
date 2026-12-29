#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLParryProgressionComponent.h"
#include "Data/RLPlayerStatsDataAsset.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Components/BoxComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLPlayerRollTest, "ReflectionLab.Player.Roll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLPlayerHealthTest, "ReflectionLab.Player.HealthIntegration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLRapidParryTest, "ReflectionLab.Player.RapidParry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLRapidParryTest::RunTest(const FString& Parameters)
{
	const auto Settings = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Parry world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	auto* Class = LoadClass<ARLPlayerCharacter>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Player/BP_RLPlayerCharacter.BP_RLPlayerCharacter_C"));
	auto* Player = Class ? World->SpawnActor<ARLPlayerCharacter>(Class) : nullptr;
	if (TestNotNull(TEXT("Player with configured montages"), Player))
	{
		Player->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		auto* Parry = Player->GetParryComponent();
		auto* Anim = Player->GetMesh()->GetAnimInstance();
		auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
		auto Tick = [World](int32 Frames)
		{
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, .01f);
			}
		};
		auto Incoming = [&]()
		{
			const FVector Forward = Player->GetActorForwardVector();
			const FVector Location = Player->GetActorLocation() + Forward * (Parry->GetReflectionRange() * .7f);
			auto* Shot = Pool->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(Location), nullptr, nullptr);
			if (Shot) { Shot->SetProjectileSpeed(50.f, -Forward); }
			return Shot;
		};
		auto CheckWindup = [&](float Expected)
		{
			const auto* Montage = Anim->GetCurrentActiveMontage();
			if (!TestNotNull(TEXT("Playing montage"), Montage) || Montage->Notifies.IsEmpty()) { return; }
			TestEqual(TEXT("Seconds to parry window"), Montage->Notifies[0].GetTriggerTime() -
				Anim->Montage_GetPosition(Montage), Expected, .012f);
		};
		TestEqual(TEXT("Successful cooldown"), Parry->GetViewState().Stats.SuccessfulParryCooldown, 0.f);
		TestEqual(TEXT("Miss cooldown"), Parry->GetViewState().Stats.ReflectionCooldown, .5f);
		auto* First = Incoming();
		TestTrue(TEXT("Start normal swing"), Parry->TryStartParry());
		CheckWindup(.083f);
		Tick(6);
		TestFalse(TEXT("First swing still winding up"), Parry->IsActive());
		TestFalse(TEXT("Early press cannot interrupt the first swing"), Parry->TryStartParry());
		for (int32 Frame = 0; Frame < 10 && First && !First->IsReflected(); ++Frame) { Tick(1); }
		TestTrue(TEXT("First shot returned by the montage notify"), First && First->IsReflected());
		TestFalse(TEXT("No cooldown after returning a shot"), Parry->IsOnCooldown());
		TestTrue(TEXT("Queued swing consumed once"), Parry->IsAttemptInProgress());
		CheckWindup(.03f);
		auto* Second = Incoming();
		for (int32 Frame = 0; Frame < 16 && Second && !Second->IsReflected(); ++Frame) { Tick(1); }
		TestTrue(TEXT("Mirrored follow-up reflects second shot"), Second && Second->IsReflected());
		TestFalse(TEXT("No automatic third swing"), Parry->IsAttemptInProgress());
		TestTrue(TEXT("Fresh click accepted immediately"), Parry->TryStartParry());
		CheckWindup(.03f);
		Tick(10);
		Parry->TryStartParry();
		for (int32 Frame = 0; Frame < 24 && !Parry->IsOnCooldown(); ++Frame) { Tick(1); }
		TestTrue(TEXT("Whiff starts lockout"), Parry->IsOnCooldown());
		TestFalse(TEXT("Whiff rejects immediate retry"), Parry->TryStartParry());
		Tick(44);
		TestTrue(TEXT("Whiff still locked after 440 ms"), Parry->IsOnCooldown());
		TestFalse(TEXT("Late click waits for cooldown"), Parry->TryStartParry());
		Tick(8);
		TestTrue(TEXT("Late click starts after the lockout"), Parry->IsAttemptInProgress());
		Parry->TryStartParry();
		Parry->ResetForRetry();
		Tick(60);
		TestFalse(TEXT("Retry clears pending inputs and cooldown"), Parry->IsAttemptInProgress() || Parry->IsOnCooldown());
		TestTrue(TEXT("First hit"), Player->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr) > 0.f);
		Tick(10);
		Player->StartParry();
		Tick(22);
		TestFalse(TEXT("Early swing discarded"), Parry->IsAttemptInProgress());
		TestTrue(TEXT("Still protected after stun"), Player->IsInHitRecovery());
		TestEqual(TEXT("Second hit blocked"), Player->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr), 0.f);
		Tick(31);
		TestTrue(TEXT("Next hit after grace"), Player->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr) > 0.f);
		Tick(18);
		Player->StartRoll(FVector::RightVector);
		Player->PressParryInput(true);
		Player->ReleaseParryInput();
		Tick(8);
		TestFalse(TEXT("Tap waits for stun to end"), Parry->IsAttemptInProgress());
		Tick(6);
		TestTrue(TEXT("Latest tap swings once on recovery"), Parry->IsAttemptInProgress() && !Player->IsRolling());
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

bool FRLPlayerHealthTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Settings = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr,
		true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL TestURL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(TestURL);
	World->InitializeActorsForPlay(TestURL);
	World->BeginPlay();
	ARLPlayerCharacter* Character = World->SpawnActor<ARLPlayerCharacter>();
	if (TestNotNull(TEXT("Player"), Character))
	{
		TestEqual(TEXT("BeginPlay initializes HP"), Character->GetCurrentHealth(), Character->GetMaxHealth());
		TestFalse(TEXT("Invincibility starts disabled"), Character->IsInvincibilityEnabled());
		Character->ToggleInvincibility();
		TestEqual(TEXT("Toggle invincibility blocks incoming damage"), Character->TakeDamage(2.0f, FDamageEvent(), nullptr, nullptr), 0.0f);
		TestEqual(TEXT("Invincibility preserves HP"), Character->GetCurrentHealth(), Character->GetMaxHealth());
		TestFalse(TEXT("Invincibility does not start hit recovery"), Character->IsInHitRecovery());
		Character->ToggleInvincibility();
		TestFalse(TEXT("Second toggle disables invincibility"), Character->IsInvincibilityEnabled());
		Character->TakeDamage(2.0f, FDamageEvent(), nullptr, nullptr);
		TestEqual(TEXT("Damage forwarded"), Character->GetCurrentHealth(), Character->GetMaxHealth() - 2.0f);
		TestTrue(TEXT("Damage starts hit recovery component"), Character->IsInHitRecovery());
		TestEqual(TEXT("Hit recovery blocks damage"), Character->TakeDamage(1.0f, FDamageEvent(), nullptr, nullptr), 0.0f);
		Character->RestoreHealth(1.0f);
		TestEqual(TEXT("Recovery forwarded"), Character->GetCurrentHealth(), Character->GetMaxHealth() - 1.0f);
		Character->GetHealthComponent()->ApplyDamage(Character->GetMaxHealth());
		TestFalse(TEXT("Death ends hit recovery"), Character->IsInHitRecovery());
		TestTrue(TEXT("Death disables collision through event"), !Character->GetActorEnableCollision());
		TestTrue(TEXT("Death disables movement through event"), Character->GetCharacterMovement()->MovementMode == MOVE_None);
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

bool FRLPlayerRollTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Settings = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr,
		true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL TestURL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(TestURL);
	World->InitializeActorsForPlay(TestURL);
	World->BeginPlay();
	UClass* Class = LoadClass<ARLPlayerCharacter>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Player/BP_RLPlayerCharacter.BP_RLPlayerCharacter_C"));
	ARLPlayerCharacter* Character = Class ? World->SpawnActor<ARLPlayerCharacter>(Class) : nullptr;
	if (TestNotNull(TEXT("Player blueprint"), Character))
	{
		APlayerController* Controller = World->SpawnActor<APlayerController>();
		if (!TestNotNull(TEXT("Roll player controller"), Controller))
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			return false;
		}
		Controller->Possess(Character);
		// A commandlet has no LocalPlayer. Detach its remote-style controller so
		// CharacterMovement can simulate this pawn using the no-controller path.
		Controller->UnPossess();
		Character->GetCharacterMovement()->bRunPhysicsWithNoController = true;
		TestTrue(TEXT("Player collision enabled"), Character->GetActorEnableCollision());
		TestTrue(TEXT("Capsule query collision enabled"), Character->GetCapsuleComponent()->IsQueryCollisionEnabled());
		// A real floor is required: the player intentionally cannot walk off ledges.
		AActor* Floor = World->SpawnActor<AActor>();
		UBoxComponent* FloorCollision = NewObject<UBoxComponent>(Floor);
		Floor->SetRootComponent(FloorCollision);
		FloorCollision->SetBoxExtent(FVector(10000.0f, 10000.0f, 50.0f));
		FloorCollision->SetCollisionProfileName(TEXT("BlockAll"));
		FloorCollision->SetWorldLocation(FVector(0.0f, 0.0f,
			-Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 50.0f));
		FloorCollision->RegisterComponent();
		auto AdvanceWorld = [World](int32 FrameCount)
		{
			for (int32 Frame = 0; Frame < FrameCount; ++Frame)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.05f);
			}
		};
		Character->GetHealthComponent()->InitializeHealth(Character->GetMaxHealth());
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		URLDodgeRollComponent* RollComponent = Character->GetDodgeRollComponent();
		URLPlayerStatsDataAsset* ConfiguredTuning = Character->GetPlayerStatsData();
		TestNotNull(TEXT("Player blueprint assigns player stats asset"), ConfiguredTuning);
		TestTrue(TEXT("Roll component uses the same player stats"), RollComponent->PlayerStatsData == ConfiguredTuning);
		// Use an isolated configuration so balancing edits do not affect test timing.
		URLPlayerStatsDataAsset* TestTuning = NewObject<URLPlayerStatsDataAsset>(Character);
		UAnimMontage* ConfiguredMontage = RollComponent->RollMontage;
		RollComponent->SetPlayerStats(nullptr);
		Character->StartRoll(FVector::RightVector);
		TestFalse(TEXT("Missing roll tuning rejected"), Character->IsRolling());
		RollComponent->SetPlayerStats(TestTuning);
		TestTuning->RollPlayRate = 0.0f;
		Character->StartRoll(FVector::RightVector);
		TestFalse(TEXT("Invalid roll play rate rejected"), Character->IsRolling());
		TestTuning->RollPlayRate = 1.0f;
		TestTuning->RollCooldown = -1.0f;
		Character->StartRoll(FVector::RightVector);
		TestFalse(TEXT("Negative roll cooldown rejected"), Character->IsRolling());
		TestTuning->RollCooldown = 1.0f;
		Character->StartRoll(FVector::ZeroVector);
		TestFalse(TEXT("Zero direction rejected"), Character->IsRolling());
		Character->StartParry();
		TestTrue(TEXT("Parry attempt starts"), Character->GetParryComponent()->IsAttemptInProgress());
		Character->StartRoll(FVector::RightVector);
		TestFalse(TEXT("Parry blocks roll"), Character->IsRolling());
		Character->EndParryWindow();
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		Character->StartRoll(FVector::RightVector);
		TestFalse(TEXT("Airborne roll rejected"), Character->IsRolling());
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		const FVector Start = Character->GetActorLocation();
		Character->StartRoll(FVector::RightVector);
		TestTrue(TEXT("Roll started"), Character->IsRolling());
		TestEqual(TEXT("Rolling blocks damage"), Character->TakeDamage(1.0f, FDamageEvent(), nullptr, nullptr), 0.0f);
		Character->StartParry();
		TestFalse(TEXT("Rolling blocks parry"), Character->GetParryComponent()->IsAttemptInProgress());
		// A running roll must keep its own montage and cooldown if tuning is edited.
		RollComponent->RollMontage = nullptr;
		TestTuning->RollCooldown = 0.0f;
		AdvanceWorld(3);
		AddInfo(FString::Printf(TEXT("Root-motion roll delta: %s, mesh rotation: %s, actor rotation: %s"),
			*(Character->GetActorLocation() - Start).ToString(),
			*Character->GetMesh()->GetRelativeRotation().ToString(), *Character->GetActorRotation().ToString()));
		TestTrue(TEXT("Roll moves in requested direction"),
			Character->GetActorLocation().Y > Start.Y && FMath::IsNearlyEqual(Character->GetActorLocation().X, Start.X, 0.1f));
		const UAnimMontage* ActiveMontage = Character->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage();
		TestTrue(TEXT("Roll montage extracts root motion"), ActiveMontage && ActiveMontage->HasRootMotion());
		AdvanceWorld(30);
		TestFalse(TEXT("Roll ends"), Character->IsRolling());
		TestTrue(TEXT("Movement restored"), Character->GetCharacterMovement()->MovementMode != MOVE_None);
		RollComponent->RollMontage = ConfiguredMontage;
		TestTuning->RollCooldown = 1.0f;
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Character->StartRoll(FVector::ForwardVector);
		TestFalse(TEXT("Cooldown blocks another roll"), Character->IsRolling());
		AdvanceWorld(22);
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		const FVector WallStart = Character->GetActorLocation();
		AActor* Wall = World->SpawnActor<AActor>();
		UBoxComponent* WallCollision = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(WallCollision);
		WallCollision->SetBoxExtent(FVector(1000.0f, 20.0f, 300.0f));
		WallCollision->SetCollisionProfileName(TEXT("BlockAll"));
		WallCollision->SetWorldLocation(WallStart + FVector(0.0f, 150.0f, 0.0f));
		WallCollision->RegisterComponent();
		Character->StartRoll(FVector::RightVector);
		TestTrue(TEXT("Roll available after cooldown"), Character->IsRolling());
		AdvanceWorld(4);
		TestTrue(TEXT("Roll still grants invulnerability after 0.2 seconds"), Character->IsRolling());
		TestTrue(TEXT("Late contact during roll invulnerability earns perfect dodge"), Character->TryRewardPerfectDodge(1.0f));
		TestEqual(TEXT("Dodge alone cannot start a chain"), Character->GetParryComboCount(), 0);
		AdvanceWorld(30);
		TestTrue(TEXT("Root motion respects wall collision"),
			Character->GetActorLocation().Y > WallStart.Y &&
			Character->GetActorLocation().Y <= WallStart.Y + 130.0f - Character->GetCapsuleComponent()->GetScaledCapsuleRadius() + 1.0f);
		TestFalse(TEXT("Blocked roll still ends"), Character->IsRolling());
		Wall->Destroy();
		TestTrue(TEXT("Perfect dodge has no post-roll cooldown"), RollComponent->NextRollTime <= World->GetTimeSeconds());
		auto* Progression = Character->FindComponentByClass<URLParryProgressionComponent>();
		Progression->RegisterSuccess(FRLParryResult{});
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Character->StartRoll(FVector::ForwardVector);
		TestFalse(TEXT("Zero damage does not consume the reward"), Character->TryRewardPerfectDodge(0.0f));
		ARLProjectile* Incoming = World->GetSubsystem<URLProjectilePoolSubsystem>()->AcquireProjectile(
			ARLProjectile::StaticClass(), FTransform(Character->GetActorLocation() + FVector(500, 0, 0)), nullptr, nullptr);
		if (TestNotNull(TEXT("Hostile projectile"), Incoming))
		{
			const float Health = Character->GetCurrentHealth();
			Incoming->GetContactComponent()->ResolveProjectileContact(Character);
			TestEqual(TEXT("Dodged projectile dealt no damage"), Character->GetCurrentHealth(), Health);
		}
		TestFalse(TEXT("Second hit during the same roll cannot award again"), Character->TryRewardPerfectDodge(1.0f));
		TestEqual(TEXT("One added combo"), Character->GetParryComboCount(), 2);
		Progression->ResetParryChain();
		RollComponent->StopRoll();
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Character->StartRoll(FVector::ForwardVector);
		TestTrue(TEXT("Next roll can begin immediately"), Character->IsRolling());
		TestTrue(TEXT("New roll can earn another reward at the start"), Character->TryRewardPerfectDodge(1.0f));
		RollComponent->StopRoll();
		AdvanceWorld(22);
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Character->StartRoll(FVector::RightVector);
		TestTrue(TEXT("Roll before interruption"), Character->IsRolling());
		Character->StopAnimMontage();
		AdvanceWorld(1);
		TestFalse(TEXT("Montage interruption ends roll"), Character->IsRolling());
		TestFalse(TEXT("Contact after interruption cannot earn perfect dodge"), Character->TryRewardPerfectDodge(1.0f));
		TestTrue(TEXT("Interruption restores movement"), Character->GetCharacterMovement()->MovementMode != MOVE_None);
		AdvanceWorld(30);
		Character->SetPlayerState(World->SpawnActor<APlayerState>());
		Character->SetActorRotation(FRotator::ZeroRotator);
		const FVector PracticePosition = Character->GetActorLocation() + FVector(130, 0, 0);
		auto* PracticeEnemy = World->GetSubsystem<URLEnemyPoolSubsystem>()->AcquireEnemy(
			ARLEnemyCharacter::StaticClass(), FTransform(PracticePosition));
		if (TestNotNull(TEXT("Tutorial bat practice target"), PracticeEnemy))
		{
			PracticeEnemy->SetTutorialShieldPractice(true);
			PracticeEnemy->SetShieldEmitter(false);
			PracticeEnemy->SetRequiresBatHit(true);
			auto* PracticeHealth = PracticeEnemy->FindComponentByClass<URLHealthComponent>();
			PracticeHealth->InitializeHealth(20.0f);
			Character->StartParry();
			TestTrue(TEXT("The normal swing starts during direct attack practice"), Character->GetParryComponent()->IsAttemptInProgress());
			Character->GetParryComponent()->BeginParryWindow();
			Character->GetParryComponent()->TickComponent(0.016f, LEVELTICK_All, nullptr);
			TestTrue(TEXT("The normal swing overlap damages the tutorial bat target"), PracticeHealth->GetCurrentHealth() < 20.0f);
			TestFalse(TEXT("A real bat hit completes the practice"), PracticeEnemy->RequiresBatHit());
			auto* BatParry = Character->GetParryComponent();
			TestTrue(TEXT("Non-boss bat hit enables a fast swing"), BatParry->CanUseBatFollowUp());
			TestFalse(TEXT("Bat hit skips cooldown"), BatParry->IsOnCooldown());
			const float AfterFirstSwing = PracticeHealth->GetCurrentHealth();
			Character->StartParry();
			// The hit-stop timer finishes after the input tick. Sample the reserved swing at 60 Hz.
			for (int32 Frame = 0; Frame < 8 && !BatParry->bBatFollowUpInProgress; ++Frame)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 60.f);
			}
			TestTrue(TEXT("Immediate or buffered swing uses faster montage"), BatParry->bBatFollowUpInProgress);
			BatParry->BeginParryWindow();
			BatParry->TickComponent(0.016f, LEVELTICK_All, nullptr);
			TestTrue(TEXT("Second bat strike deals damage"), PracticeHealth->GetCurrentHealth() < AfterFirstSwing);
			TestTrue(TEXT("Second contact renews follow-up"), BatParry->CanUseBatFollowUp());
			AdvanceWorld(14);
			TestFalse(TEXT("Idle follow-up expires"), BatParry->CanUseBatFollowUp());
			PracticeEnemy->ReturnToPool();
		}
		RollComponent->SetBlastPropulsion(true);
		const auto UseCharge = [&]()
		{
			Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			return RollComponent->TryStartRoll(FVector::ForwardVector);
		};
		TestEqual(TEXT("Two propulsion charges"), RollComponent->GetRollCharges(), 2);
		TestTrue(TEXT("Primary roll"), UseCharge());
		RollComponent->StopRoll();
		TestEqual(TEXT("Reserve available"), RollComponent->GetRollCharges(), 1);
		TestTrue(TEXT("Immediate reserve roll"), UseCharge());
		TestTrue(TEXT("Perfect reserve roll"), Character->TryRewardPerfectDodge(1.f));
		RollComponent->StopRoll();
		TestEqual(TEXT("Perfect restores only spent reserve"), RollComponent->GetRollCharges(), 1);
		TestTrue(TEXT("Re-use reserve"), UseCharge());
		RollComponent->StopRoll();
		TestFalse(TEXT("No third unearned roll"), UseCharge());
		AdvanceWorld(22);
		TestEqual(TEXT("One charge per cooldown"), RollComponent->GetRollCharges(), 1);
		AdvanceWorld(22);
		TestEqual(TEXT("Both charges restored"), RollComponent->GetRollCharges(), 2);
		RollComponent->SetBlastPropulsion(false);
		TestEqual(TEXT("Original limit restored"), RollComponent->GetRollCharges(), 1);
		Character->SetPlayerState(nullptr);
		// Start with a ticking world, so recovery timers are active from the hit frame.
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		TestTrue(TEXT("Hit starts the stun"), Character->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr) > 0.f);
		AdvanceWorld(4);
		Character->StartParry();
		Character->StartRoll(FVector::RightVector);
		TestFalse(TEXT("Buffered roll waits"), Character->IsRolling());
		AdvanceWorld(3);
		TestTrue(TEXT("Roll replaces swing on recovery"), Character->IsRolling() && !Character->GetParryComponent()->IsAttemptInProgress());
		RollComponent->StopRoll();
		AdvanceWorld(7);
		TestTrue(TEXT("Hit starts the stun"), Character->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr) > 0.f);
		AdvanceWorld(4);
		Character->StartRoll(FVector::RightVector);
		AdvanceWorld(3);
		TestFalse(TEXT("Recovery cannot bypass roll cooldown"), Character->IsRolling());
		AdvanceWorld(10);
		RollComponent->ResetCooldown();
		Character->GetHealthComponent()->InitializeHealth(Character->GetMaxHealth());
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Character->StartRoll(FVector::RightVector);
		TestTrue(TEXT("Roll before death"), Character->IsRolling());
		Character->GetHealthComponent()->ApplyDamage(Character->GetMaxHealth());
		TestFalse(TEXT("Death cancels roll"), Character->IsRolling());
		TestTrue(TEXT("Death keeps movement disabled"), Character->GetCharacterMovement()->MovementMode == MOVE_None);
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
