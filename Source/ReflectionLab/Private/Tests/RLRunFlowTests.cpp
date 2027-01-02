#if WITH_DEV_AUTOMATION_TESTS
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLRunStatsComponent.h"
#include "Framework/RLWaveComponent.h"
#include "Framework/RLArenaExperimentComponent.h"
#include "Framework/RLWaveDefinitionResolver.h"
#include "Framework/RLChamberExitComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "../Framework/RLApproachCamera.h"
#include "Data/RLArenaExperimentDataAsset.h"

#include "Combat/RLProjectile.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLSubjectDisposalComponent.h"
#include "Player/Components/RLParryFeedbackComponent.h"
#include "Player/Components/RLParryProgressionComponent.h"
#include "UObject/Script.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Enemies/Components/RLMirrorBossPresentationComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Data/RLDifficultyScheduleDataAsset.h"
#include "Data/RLRunDefinitionDataAsset.h"
#include "Data/RLRunRewardDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Combat/RLExplosiveBossStaggerVisual.h"
#include "Engine/StaticMeshActor.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Enemies/Components/RLMirrorEnemyComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Data/RLEnemyCombatRow.h"
#include "Components/DecalComponent.h"
#include "Enemies/Components/RLEnemySpawnVisualComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Combat/RLProjectileFieldResponseComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Combat/RLBreakableWall.h"
#include "Enemies/Components/RLAssaultEnemyComponent.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/RLEnemySpawner.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "Player/Components/RLParryProgressionComponent.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "UI/RLRunStatusWidget.h"
#include "UI/RLRewardSelectionWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Widgets/SWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLApproachCameraTest, "ReflectionLab.Run.ApproachCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLApproachCameraTest::RunTest(const FString&)
{
	const FRotator Rotation(-75, 90, 0);
	const FVector2D Projection(1.732, 3.079);
	const FVector Player(0, 0, 90);
	FVector Center;
	const auto Fit = [&](const TArray<FVector>& Points, const FBox& Bounds = FBox(ForceInit))
	{
		Center = FVector::ZeroVector;
		return RLApproachCamera::Fit(Player, Points, Rotation, Projection, Bounds, 1950.f, Center);
	};
	TestEqual(TEXT("No targets"), Fit({}), 1950.f);
	for (double Side : {-1., 1.})
	{
		const float FixedDistance = Fit({Player + FVector(1400 * Side, 0, 0)}, FBox(Player, Player));
		TestTrue(TEXT("One-sided groups keep the player centered"), Center.Equals(Player));
		TestTrue(TEXT("Only distance changes to fit the far target"),
			FMath::IsNearlyEqual(1400 * Projection.X / FixedDistance, .86, .001));
	}
	{
		TArray<FVector, TInlineAllocator<16>> Group;
		const FVector Near = Player + FVector(180, 120, 0);
		RLApproachCamera::ConsiderNearest(Group, Player, Player + FVector(-3000, 0, 0));
		RLApproachCamera::ConsiderNearest(Group, Player, Near);
		RLApproachCamera::ConsiderNearest(Group, Player, Player + FVector(0, 2800, 0));
		TestTrue(TEXT("Only nearest active enemy affects framing"), Group.Num() == 1 && Group[0].Equals(Near));
		Center = FVector::ZeroVector;
		TestEqual(TEXT("Distant enemies cannot widen centered view"), RLApproachCamera::Fit(Player, Group, Rotation,
			Projection, FBox(Player, Player), 1950.f, Center), 1950.f);
		TestTrue(TEXT("Distant enemies cannot force instant zoom"), RLApproachCamera::PanSafetyLength(
			Player, Group, Rotation, Projection, Player) < 1950.f);
	}
	TestEqual(TEXT("Nearby enemies retain base distance"), Fit({FVector(150, 0, 90)}), 1950.f);
	const TArray<FVector> Spread = {FVector(-1100, 0, 90), FVector(1100, 0, 90)};
	const float Distance = Fit(Spread);
	TestTrue(TEXT("Spread widens the view"), Distance > 1950.f && Distance < 3120.f);
	TestTrue(TEXT("Horizontal fit leaves seven percent per edge"), FMath::IsNearlyEqual(1100 * Projection.X / Distance, .86, .001));
	TestTrue(TEXT("Wide rooms can exceed the old limit"), Fit({FVector(6000, 0, 90)}) > 5900.f);
	TestTrue(TEXT("Pan balances both subjects beyond the old limit"), FMath::IsNearlyEqual(Center.X, 3000., .01));
	Fit({FVector(1400, 0, 90)}, FBox(FVector(-100), FVector(100)));
	TestEqual(TEXT("Camera bounds apply"), Center.X, 100.0);
	const TArray<FVector> OppositeWall = { FVector(0, -900, 90) };
	Center = FVector::ZeroVector;
	const float RallyDistance = RLApproachCamera::Fit(FVector(0, 900, 90), OppositeWall, Rotation,
		Projection, FBox(ForceInit), 1950.f, Center);
	TestTrue(TEXT("Opposite sides fit well below the rally cap"), RallyDistance > 1950.f && RallyDistance < 3300.f);
	for (double Y : {-900., 900.})
	{
		const FVector Local = Rotation.UnrotateVector(FVector(0, Y, 90) - Center);
		const double ScreenY = .5 - .5 * Local.Z * Projection.Y / (RallyDistance + Local.X);
		TestTrue(TEXT("Perspective places each subject at the safe edge"), FMath::IsNearlyEqual(ScreenY, Y > 0 ? .07 : .93, .001));
	}
	Center = FVector::ZeroVector;
	TestEqual(TEXT("Extreme rally spread retains safety cap"), RLApproachCamera::Fit(FVector(0, 4000, 90),
		OppositeWall, Rotation, Projection, FBox(ForceInit), 1950.f, Center), 6240.f);
	const float Safety = RLApproachCamera::PanSafetyLength(FVector(0, 900, 90), OppositeWall,
		Rotation, Projection, FVector(0, 350, 90));
	TestTrue(TEXT("Lagging center requires extra room during a pan"), Safety > RallyDistance && Safety < 6240.f);
	const FVector DuelPlayer(-610, -480, 90);
	const FVector2D WideProjection(1.732, 4.1);
	TArray<FVector, TInlineAllocator<16>> Duel;
	RLApproachCamera::AddDuelBounds(Duel, DuelPlayer, FVector(610, 480, 96));
	Center = FVector::ZeroVector;
	const float DuelDistance = RLApproachCamera::Fit(DuelPlayer, Duel, Rotation, WideProjection, FBox(ForceInit), 1950.f, Center);
	for (const FVector& Point : Duel)
	{
		const FVector Local = Rotation.UnrotateVector(Point - Center);
		const double Limit = .861 * (DuelDistance + Local.X);
		TestTrue(TEXT("Duel silhouettes fit the safe frame"), FMath::Abs(Local.Y) * WideProjection.X <= Limit &&
			FMath::Abs(Local.Z) * WideProjection.Y <= Limit);
	}
	Duel.Reset();
	RLApproachCamera::AddDuelBounds(Duel, DuelPlayer, DuelPlayer + FVector(150, 100, 0));
	Center = FVector::ZeroVector;
	TestEqual(TEXT("Nearby boss keeps base distance"),
		RLApproachCamera::Fit(DuelPlayer, Duel, Rotation, WideProjection, FBox(ForceInit), 1950.f, Center), 1950.f);
	for (int32 FPS : {30, 60, 120})
	{
		const float Dt = 1.f / FPS;
		const float Step = RLApproachCamera::MaxZoomSpeed * Dt;
		float Manual = 1950.f;
		for (int32 Frame = 0; Frame < FMath::CeilToInt(.25f * FPS); ++Frame)
		{
			Manual = RLApproachCamera::StepManualZoom(Manual, 2100.f, Dt);
		}
		TestEqual(TEXT("One manual step settles within a quarter second"), Manual, 2100.f);
		TestEqual(TEXT("Large manual changes respect zoom budget"),
			RLApproachCamera::StepManualZoom(3000.f, 1500.f, Dt), 3000.f - Step);
		TestEqual(TEXT("Urgent safety correction respects zoom budget"),
			RLApproachCamera::StepZoom(2000.f, 2000.f, 5000.f, Dt, 3.f), 2000.f + Step);
		TestEqual(TEXT("Zoom out respects zoom budget"),
			RLApproachCamera::StepZoom(2000.f, 6000.f, 0.f, Dt, 10.f), 2000.f + Step);
		TestEqual(TEXT("Zoom in respects zoom budget"),
			RLApproachCamera::StepZoom(6000.f, 2000.f, 0.f, Dt, 3.f), 6000.f - Step);
	}
	TestEqual(TEXT("Paused safety correction cannot move camera"),
		RLApproachCamera::StepZoom(2000.f, 3000.f, 5000.f, 0.f, 10.f), 2000.f);
	TestEqual(TEXT("Small corrections retain easing"),
		RLApproachCamera::StepZoom(2000.f, 2060.f, 0.f, 1.f / 60.f, 10.f), 2010.f);
	float SmallTarget = 3000.f, SmallDelay = 0.f;
	RLApproachCamera::UpdateZoom(3120.f, .01f, SmallTarget, SmallDelay, 2850.f);
	TestEqual(TEXT("Small changes remain filtered when safe"), SmallTarget, 3000.f);
	RLApproachCamera::UpdateZoom(3120.f, .01f, SmallTarget, SmallDelay, 3030.f);
	TestEqual(TEXT("Edge risk bypasses five percent filter"), SmallTarget, 3120.f);
	float Target = 1950.f, Delay = 0.f;
	RLApproachCamera::UpdateZoom(Distance, 0.01f, Target, Delay);
	TestEqual(TEXT("Immediate zoom out target"), Target, Distance);
	RLApproachCamera::UpdateZoom(Distance * 0.98f, 1.f, Target, Delay);
	TestEqual(TEXT("Ignore jitter"), Target, Distance);
	RLApproachCamera::UpdateZoom(1950.f, 0.7f, Target, Delay);
	TestEqual(TEXT("Hold after a kill"), Target, Distance);
	RLApproachCamera::UpdateZoom(1950.f, 0.11f, Target, Delay);
	TestEqual(TEXT("Release zoom"), Target, 1950.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLTutorialRewardTest, "ReflectionLab.Run.TutorialReward",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLTutorialRewardTest::RunTest(const FString& Parameters)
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
	const FURL TutorialTestURL(nullptr, TEXT("?game=/Script/ReflectionLab.RLGameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(TutorialTestURL);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARLGameModeBase* Mode = World->GetAuthGameMode<ARLGameModeBase>();
	APlayerController* Controller = World->SpawnActor<APlayerController>();
	ARLPlayerCharacter* Player = World->SpawnActor<ARLPlayerCharacter>(
		ARLPlayerCharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	if (TestNotNull(TEXT("Game mode"), Mode) && TestNotNull(TEXT("Player controller"), Controller)
		&& TestNotNull(TEXT("Player"), Player))
	{
		Controller->Possess(Player);
		Player->SetPlayerState(World->SpawnActor<APlayerState>());
		URLRunRewardComponent* TestRewards = Player->GetRunRewardComponent();
		TestRewards->Initialize(Player->GetHealthComponent());
		auto ApplyTestReward = [Mode, TestRewards](ERLRunRewardType Type, float Amount)
		{
			URLRunRewardDataAsset* Reward = NewObject<URLRunRewardDataAsset>(Mode);
			Reward->RewardType = Type;
			Reward->Amount = Amount;
			return TestRewards->TryApplyReward(Reward);
		};
		// This isolated world has not begun play, so register its player explicitly.
		World->AddController(Controller);
		TestTrue(TEXT("Player available to gameplay lookup"),
			UGameplayStatics::GetPlayerCharacter(Mode, 0) == Player);
		auto* Stats = Mode->FindComponentByClass<URLRunStatsComponent>();
		if (!TestNotNull(TEXT("Game mode owns run statistics"), Stats)) { return false; }
		Stats->BindPlayer(Player);
		Stats->BindPlayer(Player);
		Player->OnParryChainChanged.Broadcast(7);
		Player->OnParryChainChanged.Broadcast(2);
		TestEqual(TEXT("Chain reset preserves the run best"), Mode->GetBestParryCombo(), 7);
		Stats->BindPlayer(nullptr);
		Player->OnParryChainChanged.Broadcast(9);
		TestEqual(TEXT("Detached player cannot change statistics"), Mode->GetBestParryCombo(), 7);
		Stats->ResetRun();
		TestEqual(TEXT("New run clears the best"), Mode->GetBestParryCombo(), 0);
		Mode->RunDefinition = NewObject<URLRunDefinitionDataAsset>(Mode);
		for (ERLRunRewardType Type : {ERLRunRewardType::WiderArc,
			ERLRunRewardType::ExtendedRange, ERLRunRewardType::PiercingReturn})
		{
			URLRunRewardDataAsset* Reward = NewObject<URLRunRewardDataAsset>(Mode->RunDefinition);
			Reward->RewardType = Type;
			Reward->Amount = 1.0f;
			Reward->Title = FText::FromString(TEXT("Test reward"));
			Mode->RunDefinition->RewardPool.Add(Reward);
		}
		Mode->RunDefinition->Rounds.AddDefaulted_GetRef().bIsTutorial = true;
		Mode->CurrentRoundIndex = 0;
		Mode->bTutorialOnlyMode = true;
		Mode->RunState = ERLRunState::PlayingRound;
		TestTrue(TEXT("Tutorial supports the aimed return lesson"), Mode->CanAimParry());
		const FTransform EnemyPosition(FVector(600, 0, 100));
		auto* Enemy = World->GetSubsystem<URLEnemyPoolSubsystem>()->AcquireEnemy(ARLEnemyCharacter::StaticClass(), EnemyPosition);
		Mode->TutorialEnemy = Enemy;
		Mode->BeginTutorialShieldPractice();
		auto* Shot = World->GetSubsystem<URLProjectilePoolSubsystem>()->AcquireProjectile(ARLProjectile::StaticClass(),
			FTransform(FVector(300, 0, 100)), Enemy, Enemy);
		if (TestNotNull(TEXT("Tutorial practice enemy"), Enemy) && TestNotNull(TEXT("Tutorial practice shot"), Shot))
		{
			auto* EnemyHealth = Enemy->FindComponentByClass<URLHealthComponent>();
			EnemyHealth->InitializeHealth(4.0f);
			TestTrue(TEXT("The final practice starts with an active barrier"), Mode->IsTutorialEnemyShieldActive());
			TestEqual(TEXT("Bat damage is blocked before breaking the barrier"), Enemy->TakeBatHit(1.0f, Player), 0.0f);
			TestTrue(TEXT("The practice shot can be reflected"), Shot->Reflect(Player, Player, FVector::ForwardVector, {}));
			TestEqual(TEXT("The returned shot breaks the barrier without dealing health damage"),
				Enemy->TakeDamage(1.0f, FDamageEvent(), Controller, Shot), 0.0f);
			TestFalse(TEXT("The shield hit opens the finisher lesson"), Mode->IsTutorialEnemyShieldActive());
			TestEqual(TEXT("Extra shots cannot bypass the finisher prompt"),
				Enemy->TakeDamage(1.0f, FDamageEvent(), Controller, Shot), 0.0f);
			Mode->CompleteTutorialCombatIntroduction();
			TestTrue(TEXT("The HUD prompts for a direct bat attack"),
				Mode->GetArenaExperimentStatus().ToString().Contains(TEXT("LEFT-CLICK")));
			auto* FollowUp = World->GetSubsystem<URLProjectilePoolSubsystem>()->AcquireProjectile(ARLProjectile::StaticClass(),
				FTransform(FVector(300, 0, 100)), Enemy, Enemy);
			if (TestNotNull(TEXT("Follow-up shot"), FollowUp))
			{
				TestTrue(TEXT("Follow-up shot can be reflected"), FollowUp->Reflect(Player, Player, FVector::ForwardVector, {}));
				TestEqual(TEXT("Reflected shots cannot skip the direct attack lesson"),
					Enemy->TakeDamage(1.0f, FDamageEvent(), Controller, FollowUp), 0.0f);
			}
			TestEqual(TEXT("An exposed enemy takes bat damage"), Enemy->TakeBatHit(1.0f, Player), 1.0f);
			TestTrue(TEXT("A successful bat hit clears the prompt"), Mode->GetArenaExperimentStatus().IsEmpty());
			if (FollowUp)
			{
				TestEqual(TEXT("An exposed enemy takes reflected projectile damage"),
					Enemy->TakeDamage(1.0f, FDamageEvent(), Controller, FollowUp), 1.0f);
			}
			TestEqual(TEXT("Both finishers use the normal health component"), EnemyHealth->GetCurrentHealth(), 2.0f);
		}
		Mode->FinishRound();
		TestTrue(TEXT("Tutorial ends in reward selection"), Mode->IsChoosingReward());
		TestEqual(TEXT("Three practice cards"), Mode->GetRewardChoiceCount(), 3);
		TestFalse(TEXT("Invalid reward rejected"), Mode->SelectReward(-1));
		// Drive the real nested widget through Slate ticks. The child only reports
		// selection; the parent retains authority to apply it through the mode.
		ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
		LocalPlayer->PlayerController = Controller;
		Controller->Player = LocalPlayer;
		URLRunStatusWidget* HUD = CreateWidget<URLRunStatusWidget>(Controller);
		if (TestNotNull(TEXT("Run HUD"), HUD))
		{
			HUD->BindToGameMode(Mode);
			URLRewardSelectionWidget* Selection = nullptr;
			HUD->WidgetTree->ForEachWidget([&Selection](UWidget* Widget)
			{
				if (auto* Child = Cast<URLRewardSelectionWidget>(Widget)) { Selection = Child; }
			});
			if (TestNotNull(TEXT("HUD owns a separate reward widget"), Selection))
			{
				UButton* Button = Cast<UButton>(Selection->WidgetTree->FindWidget(TEXT("RewardChoiceButton0")));
				if (TestNotNull(TEXT("Reward button built"), Button))
				{
					const TSharedRef<SWidget> Slate = Selection->TakeWidget();
					Button->OnClicked.Broadcast();
					Slate->Tick(FGeometry(), 0, 0.2f);
					TestTrue(TEXT("Reward waits for selection animation"), Mode->IsChoosingReward());
					Button->OnClicked.Broadcast();
					Slate->Tick(FGeometry(), 0.2, 0.5f);
					TestTrue(TEXT("Animated selection completes tutorial through parent"), Mode->GetRunState() == ERLRunState::TutorialCompleted);
					HUD->BindToGameMode(nullptr);
					Button->OnClicked.Broadcast();
					Slate->Tick(FGeometry(), 0.7, 1.0f);
					TestTrue(TEXT("Unbound reward UI is hidden"), Selection->GetVisibility() == ESlateVisibility::Collapsed);
				}
			}
		}

		TestTrue(TEXT("Selection completes tutorial"), Mode->GetRunState() == ERLRunState::TutorialCompleted);
		TestFalse(TEXT("Duplicate selection rejected"), Mode->SelectReward(0));
		TestRewards->ResetRunRewards();
		const float BaseHealth = Player->GetMaxHealth();
		TestEqual(TEXT("Default max HP"), BaseHealth, 10.0f);
		Player->GetHealthComponent()->InitializeHealth(Player->GetMaxHealth());
		Player->GetHealthComponent()->ApplyDamage(Player->GetMaxHealth() - 5.0f);
		TestTrue(TEXT("Vitality applies through component"), ApplyTestReward(ERLRunRewardType::Vitality, 2.0f));
		TestEqual(TEXT("Vitality increases max HP"), Player->GetMaxHealth(), BaseHealth + 2.0f);
		TestEqual(TEXT("Vitality restores HP"), Player->GetCurrentHealth(), 7.0f);
		auto RegisterSuccessfulParry = [Player](int32 Count, bool bPerfect, bool bClose, bool bOverdrive)
		{
			const FRLParryResult Result{Count, bPerfect, bClose, bOverdrive};
			Player->GetRunRewardComponent()->ApplyPerfectRecovery(Result);
			Player->GetParryProgressionComponent()->RegisterSuccess(Result);
		};
		TestTrue(TEXT("Healing reward applies"), ApplyTestReward(ERLRunRewardType::PerfectRecovery, 1.0f));
		RegisterSuccessfulParry(3, true, false, false);
		TestEqual(TEXT("Multi perfect parry heals once"), Player->GetCurrentHealth(), 8.0f);
		RegisterSuccessfulParry(1, false, false, false);
		TestEqual(TEXT("Normal parry does not heal"), Player->GetCurrentHealth(), 8.0f);
		TestTrue(TEXT("Healing reward stacks"), ApplyTestReward(ERLRunRewardType::PerfectRecovery, 1.0f));
		RegisterSuccessfulParry(1, true, false, false);
		TestEqual(TEXT("Second recovery reward heals two HP"), Player->GetCurrentHealth(), 10.0f);
		TestTrue(TEXT("Healing reward stacks again"), ApplyTestReward(ERLRunRewardType::PerfectRecovery, 1.0f));
		Player->GetHealthComponent()->ApplyDamage(Player->GetCurrentHealth() - 5.0f);
		RegisterSuccessfulParry(1, true, false, false);
		TestEqual(TEXT("Third recovery reward heals three HP"), Player->GetCurrentHealth(), 8.0f);
		Player->RestoreHealth(Player->GetMaxHealth());
		RegisterSuccessfulParry(1, true, false, false);
		TestEqual(TEXT("Healing respects max HP"), Player->GetCurrentHealth(), Player->GetMaxHealth());
		TestRewards->ResetRunRewards();
		TestEqual(TEXT("Reset restores base max HP"), Player->GetMaxHealth(), BaseHealth);
		TestFalse(TEXT("Reset clears recovery reward"), Player->HasPerfectRecoveryReward());

		// Exercise the real reward -> exit -> countdown path, without new test-only access.
		Mode->RunDefinition->Rounds.Reset();
		Mode->RunDefinition->Rounds.AddDefaulted(2);
		Mode->RunDefinition->Rounds[0].IntermissionDurationSeconds = 3; // Legacy asset values must not delay the exit.
		Mode->RoundCountdownDuration = 30;
		Mode->CurrentRoundIndex = 0;
		Mode->bTutorialOnlyMode = false;
		Mode->RunState = ERLRunState::PlayingRound;
		Mode->ChamberExit->OnExitReached.AddUObject(Mode, &ARLGameModeBase::EnterNextChamber);
		Mode->FinishRound();
		TestTrue(TEXT("Combat completion waits for a reward"), Mode->IsChoosingReward());
		TestFalse(TEXT("Exit unavailable before reward selection"), Mode->ChamberExit->IsExitOpen());
		TestTrue(TEXT("Main-game reward selected"), Mode->SelectReward(0));
		TestTrue(TEXT("Reward now waits for walking, not automatic progression"), Mode->RunState == ERLRunState::AwaitingExit);
		TestTrue(TEXT("Entry health reward"), ApplyTestReward(ERLRunRewardType::Vitality, 2.f));
		const float EntryMaxHealth = Player->GetMaxHealth();
		Player->GetHealthComponent()->ApplyDamage(4.f);
		TestEqual(TEXT("Round unchanged while awaiting exit"), Mode->CurrentRoundIndex, 0);
		Mode->ChamberExit->TickComponent(60, LEVELTICK_All, nullptr);
		TestEqual(TEXT("Waiting alone never advances the round"), Mode->CurrentRoundIndex, 0);
		const FVector Gate = Mode->ChamberExit->GetExitLocation();
		const FVector Forward = Gate.GetSafeNormal2D();
		const FVector Side(-Forward.Y, Forward.X, 0);
		auto SampleExit = [&](const FVector& Position)
		{
			Player->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
			Mode->ChamberExit->TickComponent(0.016f, LEVELTICK_All, nullptr);
		};
		SampleExit(Gate + Forward * 150 + Side * 600);
		SampleExit(Gate - Forward * 150);
		TestTrue(TEXT("Reverse crossing cannot advance"), Mode->RunState == ERLRunState::AwaitingExit);
		TestEqual(TEXT("No recovery before crossing"), Player->GetCurrentHealth(), EntryMaxHealth - 4.f);
		SampleExit(Gate - Forward * 150 + Side * 600);
		SampleExit(Gate + Forward * 150 + Side * 600);
		TestTrue(TEXT("Crossing outside gate width cannot advance"), Mode->RunState == ERLRunState::AwaitingExit);
		SampleExit(Gate - Forward * 150);
		SampleExit(Gate + Forward * 150);
		TestTrue(TEXT("Outward crossing starts next-round countdown"), Mode->RunState == ERLRunState::Countdown);
		TestEqual(TEXT("Exit advances exactly one round"), Mode->CurrentRoundIndex, 1);
		TestEqual(TEXT("Countdown restores reward-adjusted max HP"), Player->GetCurrentHealth(), EntryMaxHealth);
		TestFalse(TEXT("Exit consumed after crossing"), Mode->ChamberExit->IsExitOpen());
		const FVector2D Entry = Mode->RunDefinition->ChamberTravel.EntryOffset;
		TestTrue(TEXT("Player arrives at opposite entry"), FVector::Dist2D(Player->GetActorLocation(), FVector(Entry.X, Entry.Y, 0)) < 5);
		Mode->EnterNextChamber();
		TestEqual(TEXT("Duplicate requests cannot skip rounds"), Mode->CurrentRoundIndex, 1);
		Mode->RunState = ERLRunState::PlayingRound;
		Mode->FinishRound();
		TestTrue(TEXT("Final round retains campaign clear choice"), Mode->RunState == ERLRunState::CampaignCleared);
		TestFalse(TEXT("No exit at final campaign clear"), Mode->ChamberExit->IsExitOpen());
		Mode->StopRun();
		TestFalse(TEXT("Stop run cleans exit"), Mode->ChamberExit->IsExitOpen());

		// Retry the final wave of a linear room twice without rebuilding the run.
		auto& Room = Mode->RunDefinition->Rounds[0];
		Room.ChamberEncounter = ERLChamberEncounter::Training;
		Room.ChamberApproach.bEnabled = true;
		Room.EnemyCountOverride = 1;
		Room.EnemyClass = ARLEnemyCharacter::StaticClass();
		Room.DifficultySchedule = NewObject<URLDifficultyScheduleDataAsset>(Mode);
		Room.DifficultySchedule->Waves.AddDefaulted_GetRef().EnemyCount = 1;
		UClass* SpawnerClass = LoadClass<ARLEnemySpawner>(nullptr,
			TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLEnemySpawner.BP_RLEnemySpawner_C"));
		if (!TestNotNull(TEXT("Campaign spawner"), SpawnerClass))
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			return false;
		}
		World->SpawnActor<ARLEnemySpawner>(SpawnerClass);
		Mode->Waves->CacheEnemySpawners();
		Mode->Waves->Schedule(2.f);
		TestFalse(TEXT("A scheduled wave cannot start early"), Mode->Waves->ConsumeIfReady());
		Mode->Waves->ResetWave();
		TestFalse(TEXT("Round reset cancels pending start"), Mode->Waves->IsPending());
		Mode->Waves->Schedule(0.f);
		TestTrue(TEXT("An immediate wave starts once"), Mode->Waves->ConsumeIfReady());
		TestFalse(TEXT("The same wave cannot be consumed twice"), Mode->Waves->ConsumeIfReady());
		Mode->CurrentRoundIndex = 0;
		Mode->RunState = ERLRunState::PlayingRound;
		TestRewards->ResetRunRewards();
		TestTrue(TEXT("Grant checkpoint reward"), ApplyTestReward(ERLRunRewardType::WiderArc, 10.f));
		Player->GetHealthComponent()->InitializeHealth(10.f, 6.f);
		const FVector EntryPosition = Player->GetActorLocation();
		Mode->BeginWave(1);
		TestEqual(TEXT("Boss wave restores full HP"), Player->GetCurrentHealth(), 10.f);
		TestEqual(TEXT("Boss checkpoint captures restored HP"), Mode->BossEntryHealth, 10.f);
		for (int32 Attempt = 0; Attempt < 2; ++Attempt)
		{
			Player->SetActorLocation(EntryPosition + FVector(300, 0, 0));
			Player->GetHealthComponent()->ClearHealth();
			Player->SetActorEnableCollision(false);
			Player->GetCharacterMovement()->DisableMovement();
			Mode->NotifyPlayerDied();
			TestTrue(TEXT("Retry scheduled"), World->GetTimerManager().IsTimerActive(Mode->RoundUpdateTimerHandle));
			TestEqual(TEXT("Retry waits for subject loss presentation"),
				World->GetTimerManager().GetTimerRate(Mode->RoundUpdateTimerHandle), URLSubjectDisposalComponent::LossDuration);
			Mode->RetryBoss();
			TestTrue(TEXT("Still fighting boss"), Mode->GetRunState() == ERLRunState::PlayingRound && Mode->GetCurrentWaveIndex() == 1);
			TestEqual(TEXT("Single boss after retry"), Mode->GetRemainingEnemyCount(), 1);
			TestEqual(TEXT("Reward retained"), TestRewards->GetAcquiredRewards().Num(), 1);
			TestEqual(TEXT("Retry restores full HP"), Player->GetCurrentHealth(), 10.f);
			TestTrue(TEXT("Entry position restored"), Player->GetActorLocation().Equals(EntryPosition, 0.1));
			TestTrue(TEXT("Collision and walking restored"), Player->GetActorEnableCollision() && Player->GetCharacterMovement()->IsWalking());
		}
		Mode->StopRun();

		// Retry from either approach in the actual R02 layout, retaining the previous round's reward.
		auto* Campaign = LoadObject<URLRunDefinitionDataAsset>(nullptr,
			TEXT("/Game/ReflectionLab/Data/Difficulty/DA_LinearRun.DA_LinearRun"));
		if (TestNotNull(TEXT("Campaign for round retry"), Campaign) &&
			TestTrue(TEXT("Reflection has at least two approaches"), Campaign->Rounds.IsValidIndex(3) && Campaign->Rounds[3].GetChamberApproachCount() >= 2))
		{
			Mode->RunDefinition = Campaign;
			auto* Chamber = Mode->LinearChamber.Get();
			auto Loaded = Chamber->LoadRooms(Campaign->Rounds);
			if (Loaded == ERLCampaignRoomLoad::Loading)
			{
				World->BlockTillLevelStreamingCompleted();
				Loaded = Chamber->LoadRooms(Campaign->Rounds);
			}
			if (TestTrue(TEXT("R02 loaded for retry"), Loaded == ERLCampaignRoomLoad::Ready))
			{
				const auto& Explosion = Campaign->Rounds[0];
				Mode->RoundCountdownDuration = 0.f;
				Mode->BeginRoundCountdown(0);
				TestTrue(TEXT("Aim available from the first room"), Mode->CanAimParry());
				{
					auto* Aim = Player->GetParryComponent();
					Aim->Initialize(Player->FindComponentByClass<URLParryProgressionComponent>(), TestRewards,
						Player->FindComponentByClass<URLParryFeedbackComponent>());
					Aim->CanPerformParry.BindLambda([] { return true; });
					auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
					auto* Bomb = Pool->AcquireProjectile(ARLProjectile::StaticClass(), Player->GetActorTransform(), nullptr, nullptr);
					if (!TestNotNull(TEXT("First room bomb"), Bomb)) { return false; }
					Bomb->ConfigureAsExplosive();
					TestTrue(TEXT("Reflect bomb"), Bomb->Reflect(Player, Player, FVector::ForwardVector, {}));
					const float Fuse = Bomb->GetExplosiveFuseRemainingSeconds();
					const float Speed = Bomb->GetTravelSpeed();
					Aim->bParryAttemptInProgress = true;
					Aim->BeginAimInput();
					Aim->HoldReturn(Bomb, FVector::ForwardVector);
					Aim->bParryAttemptInProgress = false;
					Aim->PressedAt -= 0.25;
					Aim->UpdateAim();
					TestTrue(TEXT("Bomb can be aimed"), Aim->bAiming && Aim->GetAimPath().Num() >= 2);
					Bomb->Tick(0.1f);
					TestEqual(TEXT("Hold preserves fuse"), Bomb->GetExplosiveFuseRemainingSeconds(), Fuse);
					Aim->ReleaseAimInput();
					TestEqual(TEXT("Release preserves speed"), Bomb->GetTravelSpeed(), Speed);
					Bomb->Tick(0.05f);
					TestTrue(TEXT("Released bomb resumes fuse"), Bomb->GetExplosiveFuseRemainingSeconds() < Fuse);
					Pool->ReleaseProjectile(Bomb);
				}
				TestEqual(TEXT("Opening group"), Mode->GetRemainingEnemyCount(), 5);
				Player->GetHealthComponent()->ApplyDamage(3.f);
				TestTrue(TEXT("Damaged before next room"), Player->GetCurrentHealth() < Player->GetMaxHealth());
				auto ClearGroup = [&]()
				{
					for (TActorIterator<ARLEnemyCharacter> It(World); It; ++It)
					{
						if (It->IsPoolActive()) { It->ReturnToPool(); }
						TestNull(TEXT("Pool clears assault role"), It->FindComponentByClass<URLAssaultEnemyComponent>());
					}
				};
				auto EnterRoom = [&](int32 Wave)
				{
					Mode->CleanupRoundActors(Explosion, true);
					Chamber->PrepareApproachRoom(Explosion, Wave);
					Mode->BeginWave(Wave);
				};
				auto VerifyReserve = [&](int32 Count)
				{
					Mode->UpdateRound();
					TestTrue(TEXT("Warning before reinforcements"), Chamber->SpawnAt > World->GetTimeSeconds());
					TestFalse(TEXT("Pending reserves hold door"), Mode->bWaitingForChamberEntry);
					Chamber->SpawnAt = World->GetTimeSeconds();
					Mode->UpdateRound();
					TestEqual(TEXT("Spawned reserve count"), Mode->GetRemainingEnemyCount(), Count);
				};
				EnterRoom(1);
				TestEqual(TEXT("Pressure start"), Mode->GetRemainingEnemyCount(), 5);
				TestEqual(TEXT("Next wave restores full HP"), Player->GetCurrentHealth(), Player->GetMaxHealth());
				Player->GetHealthComponent()->ApplyDamage(2.f);
				ClearGroup();
				VerifyReserve(5);
				TestEqual(TEXT("Reinforcements do not heal"), Player->GetCurrentHealth(), Player->GetMaxHealth() - 2.f);
				EnterRoom(1);
				ClearGroup();
				Mode->UpdateRound();
				TestTrue(TEXT("Pressure warning armed"), Chamber->SpawnAt > World->GetTimeSeconds());
				Player->GetHealthComponent()->ClearHealth();
				Player->SetActorEnableCollision(false);
				Player->GetCharacterMovement()->DisableMovement();
				Mode->NotifyPlayerDied();
				Mode->RestartRun();
				TestEqual(TEXT("Pressure retry stays in that room"), Mode->GetCurrentWaveIndex(), 1);
				TestTrue(TEXT("Retry resets warning and queues fresh reserves"), Chamber->SpawnAt < 0 && Chamber->ReserveGroup.Num() == 5);
				TestEqual(TEXT("Retry has only the opening group"), Mode->GetRemainingEnemyCount(), 5);
				EnterRoom(2);
				TestEqual(TEXT("Breach start"), Mode->GetRemainingEnemyCount(), 4);
				ClearGroup();
				Mode->UpdateRound();
				TestTrue(TEXT("Intact wall holds both groups"), Chamber->SpawnAt < 0 && !Mode->bWaitingForChamberEntry);
				auto* Wall = Cast<ARLBreakableWall>(Chamber->FindMutableRoomMarker(TEXT("ApproachRequiredWall")));
				if (TestNotNull(TEXT("Required wall"), Wall))
				{
					Wall->HitByExplosion(Wall->GetActorLocation());
					VerifyReserve(5);
					ClearGroup();
					VerifyReserve(4);
					ClearGroup();
					Mode->UpdateRound();
					TestTrue(TEXT("Breach opens storage route"), Mode->bWaitingForChamberEntry);
				}
				Mode->CleanupRoundActors(Explosion, true);
				const auto& RallyRound = Campaign->Rounds[1];
				if (!TestEqual(TEXT("R03 has four waves before the boss"), RallyRound.GetChamberApproachCount(), 4)) { return false; }
				// This editor world skips BeginPlay. Configure the pooled shooters before
				// deployment, because the rally validates its projectile class immediately.
				auto* SoldierClass = LoadClass<ARLEnemyCharacter>(nullptr,
					TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLEnemyCharacter.BP_RLEnemyCharacter_C"));
				if (!TestNotNull(TEXT("Campaign shooter"), SoldierClass)) { return false; }
				World->GetSubsystem<URLEnemyPoolSubsystem>()->PrewarmPool(SoldierClass, 11);
				for (TActorIterator<ARLEnemyCharacter> It(World, SoldierClass); It; ++It)
				{
					auto* Attack = It->FindComponentByClass<URLEnemyAttackComponent>();
					if (!It->HasActorBegunPlay() && !Attack->GetProjectileClass())
					{
						Attack->Configure(FRLEnemyCombatRow{}, ARLProjectile::StaticClass(), It->GetRootComponent(), false);
					}
				}
				Mode->BeginRoundCountdown(1);
				Mode->CleanupRoundActors(RallyRound, true);
				Chamber->PrepareApproachRoom(RallyRound, 1);
				Mode->BeginWave(1);
				const int32 PressureCount = Mode->GetRemainingEnemyCount();
				const auto* RallyGate = Chamber->FindRoomMarker(RallyRound.GetChamberApproach(1).GetRoomTag(TEXT("ExitDoor")));
				if (!TestNotNull(TEXT("Rally gate"), RallyGate)) { return false; }
				ClearGroup();
				Mode->UpdateRound();
				TestTrue(TEXT("Succession pending behind closed gate"), Mode->Waves->IsPending() &&
					!Mode->bWaitingForChamberEntry && RallyGate->GetActorEnableCollision());
				Player->GetHealthComponent()->ApplyDamage(2.f);
				Mode->Waves->Schedule(0.f);
				Mode->UpdateRound();
				TestEqual(TEXT("Succession wave starts"), Mode->GetCurrentWaveIndex(), 2);
				TestEqual(TEXT("Same spawn points"), Mode->GetRemainingEnemyCount(), PressureCount);
				TestEqual(TEXT("Succession wave heals player"), Player->GetCurrentHealth(), Player->GetMaxHealth());
				ClearGroup();
				Mode->UpdateRound();
				TestTrue(TEXT("Succession clear opens reactor"), Mode->bWaitingForChamberEntry && !RallyGate->GetActorEnableCollision());
				Mode->CleanupRoundActors(RallyRound, true);
				const auto& Twins = Campaign->Rounds[2];
				if (!TestEqual(TEXT("Five twin approaches"), Twins.GetChamberApproachCount(), 5)) { return false; }
				Mode->BeginRoundCountdown(2);
				TestEqual(TEXT("Twin training pair plus four"), Mode->GetRemainingEnemyCount(), 6);
				Mode->CleanupRoundActors(Twins, true);
				Chamber->PrepareApproachRoom(Twins, 1);
				Mode->BeginWave(1);
				TestEqual(TEXT("Twin pressure pair plus six"), Mode->GetRemainingEnemyCount(), 8);
				const auto* TwinGate = Chamber->FindRoomMarker(Twins.GetChamberApproach(1).GetRoomTag(TEXT("ExitDoor")));
				if (!TestNotNull(TEXT("Twin gate"), TwinGate)) { return false; }
				ClearGroup();
				Mode->UpdateRound();
				TestTrue(TEXT("Relay preview behind closed gate"), Mode->Waves->IsPending() && TwinGate->GetActorEnableCollision());
				Mode->Waves->Schedule(0.f);
				Mode->UpdateRound();
				TestEqual(TEXT("Relay opening group"), Mode->GetRemainingEnemyCount(), 4);
				TestEqual(TEXT("Second squad queued"), Chamber->ReserveGroup.Num(), 4);
				auto GetPair = [&]()
				{
					TArray<ARLEnemyCharacter*> Members;
					for (const auto& Entry : Chamber->GetApproachEnemies())
					{
						auto* Unit = Entry.Get();
						if (Unit && Unit->IsPoolActive() && Unit->FindComponentByClass<URLChamberPracticeComponent>()) { Members.Add(Unit); }
					}
					return Members;
				};
				auto OpeningPair = GetPair();
				if (!TestEqual(TEXT("Only one pair in play"), OpeningPair.Num(), 2)) { return false; }
				const FVector Axis = (OpeningPair[0]->GetActorLocation() - OpeningPair[1]->GetActorLocation()).GetSafeNormal2D();
				Player->GetHealthComponent()->ApplyDamage(2.f);
				OpeningPair[0]->ReturnToPool();
				Mode->UpdateRound();
				TestTrue(TEXT("Survivor blocks handoff"), Chamber->SpawnAt < 0.);
				OpeningPair[1]->ReturnToPool();
				VerifyReserve(6);
				TestEqual(TEXT("No healing between squads"), Player->GetCurrentHealth(), Player->GetMaxHealth() - 2.f);
				auto SecondPair = GetPair();
				if (!TestEqual(TEXT("Second squad linked"), SecondPair.Num(), 2)) { return false; }
				const FVector NewAxis = (SecondPair[0]->GetActorLocation() - SecondPair[1]->GetActorLocation()).GetSafeNormal2D();
				TestTrue(TEXT("Attack axis rotates a quarter turn"), FMath::Abs(Axis.Dot(NewAxis)) < .01);
				ClearGroup();
				Mode->UpdateRound();
				TestTrue(TEXT("Relay clear opens synchronized room"), Mode->bWaitingForChamberEntry && !TwinGate->GetActorEnableCollision());
				Mode->CleanupRoundActors(Twins, true);
				// Exercise the actual authored formations, including a death on the last wave.
				struct FFinalRoom { int32 RoundIndex, First, Opening, FollowUp, Reserve; };
				for (const auto& Case : { FFinalRoom{0,3,8,8,4}, FFinalRoom{1,3,11,0,0},
					FFinalRoom{2,3,6,8,0}, FFinalRoom{3,2,8,8,4} })
				{
					const auto& Route = Campaign->Rounds[Case.RoundIndex];
					const auto& TrialRoom = Route.GetChamberApproach(Case.First);
					Mode->BeginRoundCountdown(Case.RoundIndex, Case.First);
					const auto* TrialSpawn = Chamber->FindRoomMarker(TrialRoom.GetRoomTag(TEXT("PlayerSpawn")));
					const auto* TrialGate = Chamber->FindRoomMarker(TrialRoom.GetRoomTag(TEXT("ExitDoor")));
					if (!TestNotNull(TEXT("Trial checkpoint"), TrialSpawn) || !TestNotNull(TEXT("Trial gate"), TrialGate)) { return false; }
					TestEqual(TEXT("Opening formation"), Mode->GetRemainingEnemyCount(), Case.Opening);
					if (Route.ChamberEncounter == ERLChamberEncounter::CrossReturnTwins) { TestEqual(TEXT("One support pair"), GetPair().Num(), 2); }
					if (Case.FollowUp)
					{
						Player->GetHealthComponent()->ApplyDamage(2.f);
						ClearGroup();
						Mode->UpdateRound();
						TestTrue(TEXT("Hold gate for follow-up"), Mode->Waves->IsPending() && TrialGate->GetActorEnableCollision());
						Mode->Waves->Schedule(0.f);
						Mode->UpdateRound();
						TestEqual(TEXT("Follow-up formation"), Mode->GetRemainingEnemyCount(), Case.FollowUp);
						TestEqual(TEXT("Follow-up reserves"), Chamber->ReserveGroup.Num(), Case.Reserve);
						TestEqual(TEXT("New wave restores health"), Player->GetCurrentHealth(), Player->GetMaxHealth());
						if (Route.ChamberEncounter == ERLChamberEncounter::CrossReturnTwins) { TestEqual(TEXT("One synchronized pair"), GetPair().Num(), 2); }
					}
					TestEqual(TEXT("Last normal wave"), Mode->GetCurrentWaveIndex(), Route.GetChamberApproachCount()-1);
					Player->GetHealthComponent()->ClearHealth();
					Player->SetActorEnableCollision(false);
					Player->GetCharacterMovement()->DisableMovement();
					Mode->NotifyPlayerDied();
					Mode->RestartRun();
					TestEqual(TEXT("Room restart wave"), Mode->GetCurrentWaveIndex(), Case.First);
					TestEqual(TEXT("Room restart formation"), Mode->GetRemainingEnemyCount(), Case.Opening);
					TestTrue(TEXT("Room restart position"), FVector::Dist2D(Player->GetActorLocation(), TrialSpawn->GetActorLocation()) < 5);
					TestTrue(TEXT("Restart closes gate"), TrialGate->GetActorEnableCollision());
					Mode->CleanupRoundActors(Route, true);
				}
				const auto& Round = Campaign->Rounds[3];
				Mode->RoundCountdownDuration = 0.f;
				Player->GetHealthComponent()->ApplyDamage(4.f);
				Mode->BeginRoundCountdown(3);
				TestEqual(TEXT("Campaign round restores max HP"), Player->GetCurrentHealth(), Player->GetMaxHealth());
				const FVector RoomSpawn = Chamber->GetSpawnTransform(Round.ChamberApproach.GetRoomTag(TEXT("PlayerSpawn"))).GetLocation();
				const int32 FirstCount = Mode->GetRemainingEnemyCount();
				TestEqual(TEXT("Bank opening group"), FirstCount, 6);
				TestEqual(TEXT("Bank reserves"), Chamber->ReserveGroup.Num(), 4);
				TestEqual(TEXT("Bank final reserves"), Chamber->LastBankGroup.Num(), 2);
				for (int32 Wave : {0, 1})
				{
					if (Wave > 0)
					{
						Mode->CleanupRoundActors(Round, true);
						Chamber->PrepareApproachRoom(Round, Wave);
						Mode->BeginWave(Wave);
					}
					TestEqual(TEXT("Expected R02 wave before death"), Mode->GetCurrentWaveIndex(), Wave);
					int32 MirrorRoles = 0, Chargers = 0, Snipers = 0;
					for (TActorIterator<ARLEnemyCharacter> It(World); It; ++It)
					{
						if (!It->IsPoolActive()) { continue; }
						if (auto* Role = It->FindComponentByClass<URLMirrorEnemyComponent>())
						{
							++MirrorRoles;
							if (auto* SpawnVisual = It->FindComponentByClass<URLEnemySpawnVisualComponent>(); SpawnVisual && SpawnVisual->IsSpawning())
							{
								static_cast<UActorComponent*>(SpawnVisual)->TickComponent(4.f, LEVELTICK_All, nullptr);
							}
							if (Role->IsBankSniper())
							{
								++Snipers;
								FEditorScriptExecutionGuard AllowHitCallbacks;
								Role->Advance();
								TestTrue(TEXT("Sniper warns"), Role->bAiming);
								Role->Advance();
								for (TActorIterator<ARLProjectile> Seed(World); Seed; ++Seed)
								{
									if (Seed->GetOwner() != *It || !Seed->OnMirrorSeed.IsBound()) { continue; }
									auto* Motion = Seed->FindComponentByClass<UProjectileMovementComponent>();
									for (int32 Step = 0; Step < 65 && Seed->IsPoolActive() && !Seed->IsFadingOut(); ++Step)
									{
										Motion->TickComponent(0.02f, LEVELTICK_All, nullptr);
									}
									break;
								}
								// Only the seed moved. No world timer has advanced since impact.
								auto CollectFan = [&]()
								{
									TArray<ARLProjectile*> Fan;
									for (TActorIterator<ARLProjectile> Pellet(World); Pellet; ++Pellet)
									{
										if (Pellet->IsPoolActive() && !Pellet->IsFadingOut() &&
											FVector::Dist2D(Pellet->GetActorLocation(), Role->Bounce) < 60.f) { Fan.Add(*Pellet); }
									}
									return Fan;
								};
								auto Incoming = CollectFan();
								if (!TestEqual(TEXT("Seven shots immediately on mirror impact"), Incoming.Num(), 7)) { continue; }
								FRLProjectileReflectionParams Perfect;
								Perfect.bPerfectParry = true;
								for (int32 i : {0, 1})
								{
									TestTrue(TEXT("Perfect parry"), Incoming[i]->Reflect(Player, Player, FVector::ForwardVector, Perfect));
								}
								auto All = CollectFan();
								TestEqual(TEXT("One counter per fan"), All.Num(), 14);
								for (auto* Pellet : All)
								{
									if (!Incoming.Contains(Pellet))
									{
										TestTrue(TEXT("Player counter"), Pellet->IsReflected() && Pellet->GetOwner() == Player);
									}
									World->GetSubsystem<URLProjectilePoolSubsystem>()->ReleaseProjectile(Pellet);
								}
								if (Wave)
								{
									// Manual timer callbacks run without advancing the test world's clock.
									Chamber->NextCrossfireStart = 0.;
									Role->Advance();
									TestFalse(TEXT("Sniper slot held through flight"), Role->bAiming);
									for (auto& AttackSlot : Chamber->CrossfireAttacks) { AttackSlot.BusyUntil = 0.; }
								}
								Role->Advance();
								Role->Advance();
								auto* Shift = It->FindComponentByClass<URLEnemyMovementComponent>();
								TestTrue(TEXT("Sniper moves after two shots"), Shift->IsShiftingSniper());
								const FVector StartPost = It->GetActorLocation();
								Shift->TickComponent(0.25f, LEVELTICK_All, nullptr);
								TestTrue(TEXT("New firing position"), FVector::Dist2D(StartPost, It->GetActorLocation()) > 5.);
								Role->Advance();
								TestFalse(TEXT("No aiming during relocation"), Role->bAiming);
								continue;
							}
							if (Wave && !Role->Charge) { Role->Advance(); }
							if (!Wave)
							{
								if (!TestEqual(TEXT("Guard panel"), Role->Lines.Num(), 1)) { continue; }
								auto* Panel = Role->Lines[0].Get();
								TestTrue(TEXT("Fixed guard has a shield"), Panel->ComponentHasTag(TEXT("RL.FixedGuard")));
								It->SetActorEnableCollision(true);
								const FVector Facing = It->GetActorForwardVector();
								const FVector From = It->GetActorLocation() + Facing * 350.f;
								FHitResult Front;
								World->SweepSingleByChannel(Front, From, It->GetActorLocation(), FQuat::Identity,
									ECC_WorldDynamic, FCollisionShape::MakeSphere(16.f));
								TestTrue(TEXT("Front intercepted by guard plate"), Front.GetComponent() == Panel);
								FHitResult Back;
								World->SweepSingleByChannel(Back, It->GetActorLocation() - Facing * 350.f, It->GetActorLocation(),
									FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(16.f));
								TestTrue(TEXT("Rear route bypasses plate"), Back.GetComponent() != Panel);
								FEditorScriptExecutionGuard GuardCallbacks;
								auto* GuardPool = World->GetSubsystem<URLProjectilePoolSubsystem>();
								auto* Probe = GuardPool->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(From), nullptr, nullptr);
								if (Probe)
								{
									Probe->Reflect(Player, Player, -Facing, {});
									Probe->SetProjectileSpeed(1000.f, -Facing);
									auto* Flight = Probe->FindComponentByClass<UProjectileMovementComponent>();
									for (int32 Step = 0; Step < 18 && Probe->IsReflected(); ++Step)
									{
										Flight->TickComponent(0.02f, LEVELTICK_All, nullptr);
									}
									TestTrue(TEXT("Plate returns hostile shot"), !Probe->IsReflected() &&
										Probe->GetOwner() == *It && FMath::IsNearlyEqual(Flight->Velocity.Dot(Facing), 1300., 1.));
									if (Probe->IsPoolActive()) { GuardPool->ReleaseProjectile(Probe); }
								}
								auto* Turn = It->FindComponentByClass<URLEnemyMovementComponent>();
								const FVector Anchor = It->GetActorLocation();
								const float TargetYaw = (Player->GetActorLocation() - Anchor).Rotation().Yaw;
								It->SetActorRotation(FRotator(0, TargetYaw - 90.f, 0));
								Turn->HoldGuardFacing();
								Turn->UpdateFacingPlayer(0.25f);
								TestTrue(TEXT("Guard holds aim"), FMath::Abs(FMath::FindDeltaAngleDegrees(
									It->GetActorRotation().Yaw, double(TargetYaw)) - 90.) < 0.1);
								Turn->UpdateFacingPlayer(0.5f);
								TestTrue(TEXT("Guard turns 75 degrees in half a second"), FMath::Abs(FMath::FindDeltaAngleDegrees(
									It->GetActorRotation().Yaw, double(TargetYaw)) - 15.) < 0.1);
								TestTrue(TEXT("Plate follows guard turn"), Anchor.Equals(It->GetActorLocation()) &&
									Panel->GetForwardVector().Dot(It->GetActorForwardVector()) > 0.999);
								Turn->TickComponent(0.1f, LEVELTICK_All, nullptr);
								const FVector Advance = It->GetActorLocation() - Anchor;
								TestTrue(TEXT("Guard advances toward player"), Advance.Size2D() <= 12.1 &&
									Advance.Dot(Player->GetActorLocation() - Anchor) > 0.);
								TestTrue(TEXT("Guard locomotion follows actual travel"), It->GetVelocity().Equals(Advance / 0.1f, 0.01));
								Turn->HoldGuardFacing();
								Turn->TickComponent(0.1f, LEVELTICK_All, nullptr);
								TestTrue(TEXT("Guard stops walking during fire hold"), It->GetVelocity().IsNearlyZero());
								It->SetActorLocationAndRotation(Anchor, Facing.Rotation());
								auto* Pressure = It->FindComponentByClass<URLEnemyAttackComponent>();
								Chamber->UpdateMirrorPressure(4);
								TestEqual(TEXT("Four enemies attack rate"), Pressure->GetCleanupAttackRate(), 1.2f);
								TestEqual(TEXT("Four enemies speed"), Turn->GetMirrorMoveRate(), 1.1f);
								Chamber->UpdateMirrorPressure(2);
								TestEqual(TEXT("Two enemies attack rate"), Pressure->GetCleanupAttackRate(), 1.5f);
								TestEqual(TEXT("Two enemies speed"), Turn->GetMirrorMoveRate(), 1.25f);
								Chamber->UpdateMirrorPressure(6);
								TestEqual(TEXT("Full room base rate"), Pressure->GetCleanupAttackRate(), 1.f);
								if (TestTrue(TEXT("Guard can charge"), Role->Charge && Role->Charge->StartShieldCharge()))
								{
									auto* Dash = static_cast<UActorComponent*>(Role->Charge.Get());
									Dash->TickComponent(0.65f, LEVELTICK_All, nullptr);
									TestTrue(TEXT("Guard telegraphs before moving"), Role->ChargeLine->IsVisible() &&
										It->GetActorLocation().Equals(Anchor));
									Dash->TickComponent(0.06f, LEVELTICK_All, nullptr);
									TestFalse(TEXT("Guard warning ends"), Role->ChargeLine->IsVisible());
									Dash->TickComponent(0.4f, LEVELTICK_All, nullptr);
									TestTrue(TEXT("Guard moved"), FVector::Dist2D(It->GetActorLocation(), Anchor) > 1.);
									Dash->TickComponent(0.11f, LEVELTICK_All, nullptr);
									Dash->TickComponent(0.85f, LEVELTICK_All, nullptr);
									TestTrue(TEXT("Still recovering"), Role->Charge->IsActive());
									Dash->TickComponent(0.06f, LEVELTICK_All, nullptr);
									TestFalse(TEXT("Recovery ends"), Role->Charge->IsActive());
									It->SetActorLocationAndRotation(Anchor, Facing.Rotation());
								}
							}
							else if (Role->Charge)
							{
								TestTrue(TEXT("Crossfire guard has plate"), Role->Charge->IsRegistered());
							}
							else if (auto* Panel = Role->LinkedWall.Get())
							{
								TestTrue(TEXT("Link claims its own panel"), Panel->GetPossessor() == *It);
							}
							else { AddError(TEXT("Missing link panel")); }
						}
						const auto* Charge = It->FindComponentByClass<URLBossChargeComponent>();
						if (Charge && Charge->bMirrorCharge) { ++Chargers; }
					}
					TestEqual(TEXT("Guards and link operators"), MirrorRoles - Snipers, Wave ? 4 : 2);
					TestEqual(TEXT("Opening bank snipers"), Snipers, Wave ? 1 : 2);
					if (!Wave)
					{
						TestEqual(TEXT("Two ordinary shooters"), FirstCount - MirrorRoles, 2);
						for (TActorIterator<ARLEnemyCharacter> Shooter(World); Shooter; ++Shooter)
						{
							if (!Shooter->IsPoolActive() || Shooter->FindComponentByClass<URLMirrorEnemyComponent>()) { continue; }
							if (auto* ShooterSpawn = Shooter->FindComponentByClass<URLEnemySpawnVisualComponent>(); ShooterSpawn && ShooterSpawn->IsSpawning())
							{
								static_cast<UActorComponent*>(ShooterSpawn)->TickComponent(4.f, LEVELTICK_All, nullptr);
							}
							auto* Attack = Shooter->FindComponentByClass<URLEnemyAttackComponent>();
							// The harness loads streamed actors without dispatching BeginPlay.
							if (!Shooter->HasActorBegunPlay())
							{
								Attack->Configure(FRLEnemyCombatRow{}, ARLProjectile::StaticClass(), Shooter->GetRootComponent(), false);
							}
							for (int32 BankShotNumber = 1; BankShotNumber <= 3; ++BankShotNumber)
							{
								Attack->Fire();
								int32 ActiveRings = 0;
								for (TActorIterator<ARLExpandingRingAttack> Ring(World); Ring; ++Ring)
								{
									if (Ring->IsPoolActive() && Ring->GetOwner() == *Shooter) { ++ActiveRings; }
								}
								TestEqual(TEXT("Ring on third shot only"), ActiveRings, BankShotNumber == 3 ? 1 : 0);
							}
							break;
						}
					}
					TestEqual(TEXT("Mirror chargers only in second room"), Chargers, Wave);
					TestTrue(TEXT("Aim enabled in mirror room"), Mode->CanAimParry());
					auto* Aim = Player->GetParryComponent();
					Aim->Initialize(Player->FindComponentByClass<URLParryProgressionComponent>(), TestRewards,
						Player->FindComponentByClass<URLParryFeedbackComponent>());
					Aim->CanPerformParry.BindLambda([] { return true; });
					auto* Shots = World->GetSubsystem<URLProjectilePoolSubsystem>();
					if (!Wave)
					{
						const auto SavedStats = Aim->Stats;
						const FVector FanAxis = Player->GetActorForwardVector();
						for (int32 FanCount : {3, 4})
						{
							Aim->Stats.PerfectSplitProjectileCount = FanCount;
							Aim->Stats.PerfectSplitAngleDegrees = 40.f;
							Aim->Stats.PerfectParryOuterBandWidth = 40.f;
							const FVector Contact = Player->GetActorLocation() + FanAxis * (Aim->Stats.ReflectionRange - 10.f);
							auto* Original = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(Contact), nullptr, nullptr);
							if (!TestNotNull(TEXT("Perfect return source"), Original)) { return false; }
							Aim->PressedAt = World->GetRealTimeSeconds();
							bool bPerfect = false, bClose = false;
							TestTrue(TEXT("Perfect contact reflects"), Aim->TryParryProjectile(Original, 1, bPerfect, bClose) && bPerfect);
							const auto& Fan = Aim->HeldShots;
							TestEqual(TEXT("Keep fan plus missing center"), Fan.Num(), FanCount == 3 ? 3 : 5);
							TestEqual(TEXT("One aimed return"), Fan.FilterByPredicate([](const auto& Shot)
							{
								return FMath::IsNearlyZero(Shot.Offset, 0.01f);
							}).Num(), 1);
							TestTrue(TEXT("Original stays on axis"), Fan.ContainsByPredicate([&](const auto& Shot)
							{
								return Shot.Shot.Get() == Original && Shot.Direction.Equals(FanAxis, 0.001);
							}));
							Aim->FinishAim(true);
						}
						Aim->Stats = SavedStats;
					}
					auto* Ball = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(RoomSpawn), nullptr, nullptr);
					if (!TestNotNull(TEXT("Aim test projectile"), Ball)) { break; }
					TestTrue(TEXT("Reflect before holding"), Ball->Reflect(Player, Player, FVector::ForwardVector, {}));
					const float Dilation = UGameplayStatics::GetGlobalTimeDilation(World);
					Aim->PressedAt = World->GetRealTimeSeconds();
					Aim->HoldReturn(Ball, FVector::ForwardVector);
					TestFalse(TEXT("Quick tap cannot pass the aim lesson"), Aim->ReleaseAimInput());
					TestTrue(TEXT("Quick release flies forward"), Ball->GetVelocity().X > 0 && !Aim->bAiming);
					Aim->PressedAt = World->GetRealTimeSeconds();
					Aim->HoldReturn(Ball, FVector::ForwardVector);
					Aim->PressedAt -= 0.25;
					Controller->SetControlRotation(FRotator(0, 90, 0));
					Aim->UpdateAim();
					TestTrue(TEXT("Slow aim starts"), Aim->bAiming && UGameplayStatics::GetGlobalTimeDilation(World) < Dilation);
					TestTrue(TEXT("Flight suspended"), !Ball->FindComponentByClass<UProjectileMovementComponent>()->IsActive());
					TestTrue(TEXT("Path available"), Aim->GetAimPath().Num() >= 2);
					TestTrue(TEXT("Releasing an aimed shot completes the action"), Aim->ReleaseAimInput());
					TestTrue(TEXT("Release redirects shot"), Ball->GetVelocity().Y > 0);
					TestEqual(TEXT("Time restored"), UGameplayStatics::GetGlobalTimeDilation(World), Dilation);
					if (!Wave)
					{
						auto* Purple = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(RoomSpawn), nullptr, nullptr);
						if (!TestNotNull(TEXT("Overload shot"), Purple)) { return false; }
						Purple->MarkBossRallyShot();
						Purple->ReleaseBossRallyShot(-FVector::ForwardVector, 1050.f);
						Purple->Reflect(Player, Player, FVector::ForwardVector, {});
						Aim->PressedAt = World->GetRealTimeSeconds();
						Aim->HoldReturn(Purple, FVector::ForwardVector, -FVector::ForwardVector);
						TestEqual(TEXT("Purple shot caught"), Aim->HeldShots.Num(), 1);
						Aim->PressedAt -= 0.3;
						Aim->UpdateAim();
						TestFalse(TEXT("Age before contact cannot trigger backlash or aim"), Aim->IsInBacklash() || Aim->bAiming);
						Aim->ReleaseAimInput();
						TestTrue(TEXT("Tap releases purple at original speed"), Purple->IsPoolActive() &&
							FMath::IsNearlyEqual(Purple->GetVelocity().X, 1050., 0.1));
						const FVector Before = Player->GetActorLocation();
						const float HP = Player->GetCurrentHealth();
						Aim->PressedAt = World->GetRealTimeSeconds();
						Aim->HoldReturn(Ball, FVector::RightVector);
						Aim->HoldReturn(Purple, FVector::ForwardVector, -FVector::ForwardVector);
						if (!TestEqual(TEXT("Both shots caught"), Aim->HeldShots.Num(), 2)) { return false; }
						Aim->HeldShots.Last().CaughtAt -= 0.19;
						Aim->UpdateAim();
						TestTrue(TEXT("Only purple is lost"), (!Purple->IsPoolActive() || Purple->IsFadingOut()) && Ball->IsPoolActive() && Ball->GetVelocity().Y > 0);
						TestEqual(TEXT("No overload slow motion"), UGameplayStatics::GetGlobalTimeDilation(World), Dilation);
						Aim->ReleaseAimInput();
						TestTrue(TEXT("Backlash locks input through release"), Aim->IsInBacklash() && Aim->IsComponentTickEnabled());
						Aim->TickComponent(0.25f, LEVELTICK_All, nullptr);
						TestFalse(TEXT("Backlash ends"), Aim->IsInBacklash());
						TestTrue(TEXT("Backlash follows incoming trajectory"), Player->GetActorLocation().X < Before.X);
						TestEqual(TEXT("Backlash has no damage"), Player->GetCurrentHealth(), HP);
						Player->SetActorLocation(Before);
					}
					if (!Wave)
					{
						FEditorScriptExecutionGuard AllowHitCallbacks;
						const FVector Center = RoomSpawn + FVector(0, 0, 3000);
						auto* Mirror = World->SpawnActor<ARLProjectileMirrorWall>(Center + FVector(0, 300, 0), FRotator::ZeroRotator);
						Mirror->Configure(600, nullptr);
						auto* Opposite = World->SpawnActor<ARLProjectileMirrorWall>(Center - FVector(0, 300, 0), FRotator::ZeroRotator);
						Opposite->Configure(600, nullptr);
						Ball->SetActorLocation(Center);
						const FVector Ray = FVector(0.3, 1, 0).GetSafeNormal();
						Ball->SetProjectileSpeed(1000.f, Ray);
						Aim->PressedAt = World->GetRealTimeSeconds();
						Aim->HoldReturn(Ball, Player->GetActorForwardVector());
						Aim->PressedAt -= 0.25;
						Aim->UpdateAim();
						Ball->SetActorLocation(Center);
						Aim->BuildAimPath(Center, Ray, Ball->GetCollisionSphere()->GetScaledSphereRadius());
						if (TestTrue(TEXT("Preview includes both mirrors"), Aim->AimPath.Num() == 4))
						{
							auto* Flight = Ball->FindComponentByClass<UProjectileMovementComponent>();
							const FVector Predicted = (Aim->AimPath[2] - Aim->AimPath[1]).GetSafeNormal();
							TestTrue(TEXT("Release planned bank"), Aim->ReleaseAimInput());
							for (int32 Step = 0; Step < 20; ++Step) { Flight->TickComponent(0.02f, LEVELTICK_All, nullptr); }
							TestFalse(TEXT("Preview alone cannot award a second bounce"), Ball->GetFieldResponse()->HasAimedDoubleBank());
							TestTrue(TEXT("Live bounce matches guide"), Flight->Velocity.GetSafeNormal().Dot(Predicted) > 0.999 && Predicted.Y < 0);
							for (int32 Step = 0; Step < 30; ++Step) { Flight->TickComponent(0.02f, LEVELTICK_All, nullptr); }
							TestTrue(TEXT("Live two-panel return matches guide"), Ball->GetFieldResponse()->HasAimedDoubleBank());
							Ball->Reflect(Player, Player, FVector::RightVector, {});
							TestFalse(TEXT("A new parry clears bonus"), Ball->GetFieldResponse()->HasAimedDoubleBank());
						}
						Opposite->Destroy();
						Mirror->Destroy();
					}
					Aim->PressedAt = World->GetRealTimeSeconds();
					Aim->HoldReturn(Ball, FVector::RightVector);
					Aim->PressedAt -= 0.3;
					Aim->UpdateAim();
					Aim->CancelParry(false);
					TestEqual(TEXT("Interrupt restores time"), UGameplayStatics::GetGlobalTimeDilation(World), Dilation);
					TestTrue(TEXT("Interrupt clears guide and held shots"), Aim->AimPath.IsEmpty() && Aim->HeldShots.IsEmpty());
					if (Ball->IsPoolActive()) { Shots->ReleaseProjectile(Ball); }
					Aim->CanPerformParry.Unbind();
					if (Wave)
					{
						TestEqual(TEXT("Crossfire opening"), Mode->GetRemainingEnemyCount(), 8);
						TArray<URLEnemyAttackComponent*> Shooters;
						for (const auto& AttackSlot : Chamber->CrossfireAttacks)
						{
							if (!AttackSlot.bSniper && AttackSlot.Enemy.IsValid())
							{
								Shooters.Add(AttackSlot.Enemy->FindComponentByClass<URLEnemyAttackComponent>());
							}
						}
						if (TestTrue(TEXT("Registered crossfire attackers"), Shooters.Num() >= 3))
						{
							TestFalse(TEXT("Stagger starts after warning"), Shooters[0]->TryStartCrossfireAttack());
							Chamber->NextCrossfireStart = 0.;
							TestTrue(TEXT("First regular slot"), Shooters[0]->TryStartCrossfireAttack());
							Chamber->NextCrossfireStart = 0.;
							TestTrue(TEXT("Second regular slot"), Shooters[1]->TryStartCrossfireAttack());
							Chamber->NextCrossfireStart = 0.;
							TestFalse(TEXT("Third regular waits"), Shooters[2]->TryStartCrossfireAttack());
						}
						int32 Captures = 0;
						for (TActorIterator<ARLEnemyCharacter> OperatorIt(World); OperatorIt; ++OperatorIt)
						{
							auto* Link = OperatorIt->FindComponentByClass<URLMirrorEnemyComponent>();
							if (!Link || !Link->LinkedWall.IsValid()) { continue; }
							auto* TargetWall = Link->LinkedWall.Get();
							const FVector NearWall = TargetWall->GetActorLocation() + FVector(0, 0, 1000);
							auto* Incoming = Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(NearWall), *OperatorIt, *OperatorIt);
							Incoming->SetProjectileSpeed(500.f, FVector::ForwardVector);
							Link->OnKilled();
							TestNull(TEXT("Kill releases panel"), TargetWall->GetPossessor());
							TestTrue(TEXT("Capture reverses nearby shots"), Incoming->IsReflected() &&
								Incoming->GetOwner() == Player && Incoming->GetVelocity().X < 0);
							Shots->ReleaseProjectile(Incoming);
							OperatorIt->ReturnToPool();
							++Captures;
						}
						TestEqual(TEXT("Two opening captures"), Captures, 2);
					}
					{
						auto ReduceTo = [&](int32 Remaining)
						{
							for (TActorIterator<ARLEnemyCharacter> Enemy(World); Enemy && Mode->GetRemainingEnemyCount() > Remaining; ++Enemy)
							{
								if (Enemy->IsPoolActive()) { Enemy->ReturnToPool(); }
							}
						};
						ReduceTo(5);
						Mode->UpdateRound();
						TestTrue(TEXT("Hold reserves at five"), Chamber->SpawnAt < 0);
						ReduceTo(4);
						VerifyReserve(Wave ? 10 : 8);
						if (Wave)
						{
							TSet<double> Starts;
							for (const auto& AttackSlot : Chamber->CrossfireAttacks)
							{
								if (AttackSlot.AvailableAt > World->GetTimeSeconds()) { Starts.Add(AttackSlot.AvailableAt); }
							}
							TestEqual(TEXT("Six distinct reserve openings"), Starts.Num(), 6);
						}
						ReduceTo(4);
						Mode->UpdateRound();
						TestTrue(TEXT("Hold last reserves at four"), Chamber->SpawnAt < 0);
						ReduceTo(3);
						VerifyReserve(Wave ? 8 : 5);
						ClearGroup();
						Mode->UpdateRound();
						TestTrue(TEXT("Bank route opens after both reserves"), Mode->bWaitingForChamberEntry);
					}
					Player->SetActorLocation(RoomSpawn + FVector(500, 0, 0));
					Player->GetHealthComponent()->ClearHealth();
					Player->SetActorEnableCollision(false);
					Player->GetCharacterMovement()->DisableMovement();
					Mode->NotifyPlayerDied();
					TestTrue(TEXT("Approach death shows retry"), Mode->RunState == ERLRunState::GameOver);
					Mode->RestartRun();
					TestEqual(TEXT("Retry stays in Reflection"), Mode->CurrentRoundIndex, 3);
					TestEqual(TEXT("Retry begins at current room"), Mode->GetCurrentWaveIndex(), Wave);
					TestEqual(TEXT("R02 enemies reset"), Mode->GetRemainingEnemyCount(), Wave ? 8 : FirstCount);
					const auto Checkpoint = Chamber->GetSpawnTransform(Round.GetChamberApproach(Wave).GetRoomTag(TEXT("PlayerSpawn")));
					TestTrue(TEXT("R02 spawn restored"), FVector::Dist2D(Player->GetActorLocation(), Checkpoint.GetLocation()) < 5);
					TestEqual(TEXT("Approach retry restores max HP"), Player->GetCurrentHealth(), Player->GetMaxHealth());
					TestEqual(TEXT("Previous reward retained"), TestRewards->GetAcquiredRewards().Num(), 1);
				}
				Mode->CleanupRoundActors(Round, true);
				Mode->BeginWave(Round.GetChamberApproachCount());
				TestTrue(TEXT("Mirror boss supports aim hold"), Mode->CanAimParry());
				auto* MirrorBoss = Cast<ARLDirectionalShieldBoss>(Chamber->GetBoss());
				if (TestNotNull(TEXT("Directional shield boss"), MirrorBoss) &&
					TestEqual(TEXT("Four arena mirrors"), Chamber->ChamberMirrors.Num(), 4))
				{
					FEditorScriptExecutionGuard AllowBossHits;
					if (auto* Visual = MirrorBoss->FindComponentByClass<URLEnemySpawnVisualComponent>())
					{
						static_cast<UActorComponent*>(Visual)->TickComponent(4.f, LEVELTICK_All, nullptr);
					}
					// This editor world does not dispatch BeginPlay, which binds HandleSpawnFinished.
					MirrorBoss->SetActorEnableCollision(true);
					auto* Hull = FindObjectFast<UStaticMeshComponent>(MirrorBoss, TEXT("HoverHull"));
					auto* Rim = FindObjectFast<UStaticMeshComponent>(MirrorBoss, TEXT("HoverRotor"));
					auto* MirrorFrame = FindObjectFast<UStaticMeshComponent>(MirrorBoss, TEXT("HoverFrame"));
					if (!TestTrue(TEXT("Mirror hover rig assigned"), Hull && Hull->GetStaticMesh() &&
						Rim && Rim->GetStaticMesh() && MirrorFrame && MirrorFrame->GetStaticMesh())) { return false; }
					TestTrue(TEXT("Hover shell is cosmetic"), Hull->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
					auto* Presentation = MirrorBoss->FindComponentByClass<URLMirrorBossPresentationComponent>();
					auto* Iris = FindObjectFast<UStaticMeshComponent>(MirrorBoss, TEXT("HoverIris"));
					auto* Lift = FindObjectFast<UStaticMeshComponent>(MirrorBoss, TEXT("HoverLift"));
					if (!TestTrue(TEXT("Mirror feedback rig assigned"), Presentation && Iris && Lift)) { return false; }
					Presentation->InitializeMaterials(*Hull, *Iris, *Lift);
					const auto OldRim = Rim->GetRelativeRotation();
					MirrorBoss->UpdateHoverPresentation(0.1f, false);
					TestFalse(TEXT("Rotor turns while airborne"), OldRim.Equals(Rim->GetRelativeRotation()));
					// BeginPlay normally wires the body barrier to the BP components.
					auto* Body = FindObjectFast<UStaticMeshComponent>(MirrorBoss, TEXT("ShieldVisual"));
					auto* Sphere = FindObjectFast<USphereComponent>(MirrorBoss, TEXT("ShieldCollision"));
					if (!TestNotNull(TEXT("Body barrier visual"), Body) || !TestNotNull(TEXT("Body barrier collider"), Sphere)) { return false; }
					MirrorBoss->FindComponentByClass<URLEnemyShieldComponent>()->Configure(Body, Sphere, 99.f, FLinearColor::Blue);
					const auto* MirrorHealth = MirrorBoss->FindComponentByClass<URLHealthComponent>();
					TestEqual(TEXT("R02 boss spawns at full health"), MirrorHealth->GetCurrentHealth(), 320.f);
					TestEqual(TEXT("R02 boss max HP"), MirrorHealth->GetMaxHealth(), 320.f);
					auto OccupiedCount = [&]()
					{
						int32 Total = 0;
						for (const auto& PanelInfo : Chamber->ChamberMirrors)
						{
							if (PanelInfo.Wall->GetPossessor() == MirrorBoss) { ++Total; }
						}
						return Total;
					};
					TestTrue(TEXT("Opening wall immediately warns"), Chamber->MirrorControl == URLLinearChamberComponent::EMirrorControl::Warning);
					Chamber->Elapsed = Chamber->MirrorWarningAt + 0.59f;
					Chamber->UpdateMirrorPossession(MirrorBoss);
					TestEqual(TEXT("Full 0.6s warning"), OccupiedCount(), 0);
					Chamber->Elapsed += 0.02f;
					Chamber->UpdateMirrorPossession(MirrorBoss);
					TestEqual(TEXT("First wall live at 0.61s"), OccupiedCount(), 1);
					Chamber->Elapsed = 6.f;
					Chamber->UpdateMirrorPossession(MirrorBoss);
					Chamber->Elapsed = 18.f;
					Chamber->UpdateMirrorPossession(MirrorBoss);
					TestEqual(TEXT("Single possession survives timeout"), OccupiedCount(), 1);
					ARLProjectileMirrorWall* FreePanel = nullptr;
					ARLProjectileMirrorWall* RedPanel = nullptr;
					for (const auto& PanelInfo : Chamber->ChamberMirrors)
					{
						auto* Surface = PanelInfo.Wall.Get();
						Surface->SetActorLocation(PanelInfo.RaisedLocation);
						Surface->SetActorEnableCollision(true);
						if (Surface->GetPossessor()) { RedPanel = Surface; }
						else { FreePanel = Surface; }
					}
					auto* Ram = MirrorBoss->FindComponentByClass<URLBossChargeComponent>();
					if (FreePanel && RedPanel && TestTrue(TEXT("Boss charge configured"), Ram && Ram->Settings))
					{
						const FVector BankStart = FreePanel->GetActorLocation();
						const FVector ToBoss = (MirrorBoss->GetActorLocation() - BankStart).GetSafeNormal2D();
						const FVector NearShot = ToBoss.RotateAngleAxis(8.f, FVector::UpVector) * 900.;
						const FVector WideShot = ToBoss.RotateAngleAxis(12.f, FVector::UpVector) * 900.;
						const FVector Assisted = FreePanel->AssistPlayerBank(BankStart, NearShot);
						TestTrue(TEXT("Near bank closes to within two degrees without homing"),
							FVector::DotProduct(Assisted.GetSafeNormal(), ToBoss) > 0.99939 && !Assisted.Equals(ToBoss * 900.));
						TestTrue(TEXT("Bank speed preserved"), FMath::IsNearlyEqual(Assisted.Size(), 900.));
						TestTrue(TEXT("Wide bank unchanged"), FreePanel->AssistPlayerBank(BankStart, WideShot).Equals(WideShot));
						TestTrue(TEXT("Occupied wall ignores assist"), RedPanel->AssistPlayerBank(BankStart, NearShot).Equals(NearShot));
						auto* Plate = FindObjectFast<UStaticMeshComponent>(MirrorBoss, TEXT("FrontalShield"));
						auto* DefaultPlate = FindObjectFast<UStaticMeshComponent>(MirrorBoss->GetClass()->GetDefaultObject(), TEXT("FrontalShield"));
						TestTrue(TEXT("Boss shield mesh and collision width"), Plate && DefaultPlate &&
							FMath::IsNearlyEqual(Plate->GetRelativeScale3D().Y, DefaultPlate->GetRelativeScale3D().Y * 0.8));
						// Use the live boss and isolate its preview from the authored room geometry.
						{
							auto* Guide = Player->GetParryComponent();
							const FTransform SavedBoss = MirrorBoss->GetActorTransform();
							const FVector Target = SavedBoss.GetLocation() + FVector(0, 0, 3000);
							MirrorBoss->SetActorLocationAndRotation(Target, FRotator::ZeroRotator);
							auto* Upper = World->SpawnActor<ARLProjectileMirrorWall>(Target + FVector(0,450,0), FRotator::ZeroRotator);
							auto* Lower = World->SpawnActor<ARLProjectileMirrorWall>(Target - FVector(0,450,0), FRotator::ZeroRotator);
							Upper->Configure(950, nullptr);
							Lower->Configure(950, nullptr);
							const FVector Start = Target - FVector(720,0,0);
							const FVector Ray = FVector(720,1650,0).GetSafeNormal();
							Guide->BuildAimPath(Start, Ray, 16.f);
							TestTrue(TEXT("Two neutral banks into the boss highlight the guide"), Guide->IsDoubleBankOnTarget());
							const FTransform SavedPlate = Plate->GetRelativeTransform();
							const auto SavedCollision = Plate->GetCollisionEnabled();
							const auto SavedChannel = Plate->GetCollisionObjectType();
							const auto SavedResponse = Plate->GetCollisionResponseToChannel(ECC_WorldDynamic);
							// This test world skips BeginPlay, where the boss sets the shield channel.
							Plate->SetCollisionObjectType(URLEnemyShieldComponent::CollisionChannel);
							Plate->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
							Plate->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
							Plate->SetWorldLocationAndRotation(Target - Ray * 250., Ray.Rotation());
							Guide->BuildAimPath(Start, Ray, 16.f);
							TestFalse(TEXT("Flying plate blocks the highlighted path"), Guide->IsDoubleBankOnTarget());
							Plate->SetRelativeTransform(SavedPlate);
							Plate->SetCollisionEnabled(SavedCollision);
							Plate->SetCollisionObjectType(SavedChannel);
							Plate->SetCollisionResponseToChannel(ECC_WorldDynamic, SavedResponse);
							Guide->BuildAimPath(Start, Ray, 16.f);
							TestTrue(TEXT("Removing plate restores double bank highlight"), Guide->IsDoubleBankOnTarget());
							Guide->BuildAimPath(Start, FVector::ForwardVector, 16.f);
							TestFalse(TEXT("Direct aim stays normal"), Guide->IsDoubleBankOnTarget());
							Guide->BuildAimPath(Start, Ray, 16.f);
							Guide->ReleaseAimInput();
							TestFalse(TEXT("Release clears the highlight"), Guide->IsDoubleBankOnTarget());
							Upper->Destroy();
							Lower->Destroy();
							MirrorBoss->SetActorTransform(SavedBoss);
						}
						auto* WarningDecal = FindObjectFast<UDecalComponent>(MirrorBoss, TEXT("ShieldChargeWarning"));
						if (!TestNotNull(TEXT("Shield warning decal"), WarningDecal)) { return false; }
						Ram->InitializeShieldCharge(WarningDecal);
						auto RamWall = [&](ARLProjectileMirrorWall* Surface)
						{
							const FVector Toward = (Surface->GetActorLocation() - Chamber->Origin).GetSafeNormal2D();
							FVector FromWall = Surface->GetActorLocation() - Toward * 350.;
							// No character movement tick has resolved the scaled capsule against the floor.
							FromWall.Z = Chamber->Origin.Z + MirrorBoss->GetSimpleCollisionHalfHeight() + 5.f;
							MirrorBoss->SetActorLocation(FromWall);
							Ram->Phase = URLBossChargeComponent::EPhase::Charging;
							Ram->ChargeDirection = Toward;
							Ram->TravelRemaining = 1000.f;
							Ram->UpdateCharge(600.f / Ram->Settings->Speed);
						};
						auto* ShieldMove = MirrorBoss->FindComponentByClass<URLEnemyMovementComponent>();
						auto* ShieldAttack = MirrorBoss->FindComponentByClass<URLEnemyAttackComponent>();
						if (!MirrorBoss->HasActorBegunPlay())
						{
							ShieldAttack->ProjectileClass = ARLProjectile::StaticClass();
							ShieldAttack->MuzzlePoint = MirrorBoss->GetRootComponent();
						}
						Chamber->UpdateMirrorCombat(*MirrorBoss, 0.01f);
						RamWall(RedPanel);
						TestEqual(TEXT("Red wall rebounds"), int32(Ram->MirrorBounces), 1);
						TestTrue(TEXT("Rebound warns again and resets contact"), Ram->IsPreparingCharge() &&
							WarningDecal->IsVisible() && !Ram->bContactAttempted);
						const FVector PreviousPlayer = Player->GetActorLocation();
						const FVector BossLocation = MirrorBoss->GetActorLocation();
						Player->SetActorLocation(BossLocation + FVector(0, 450, 0));
						Ram->TickComponent(0.36f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Red rebound tracks until final quarter second"), Ram->ChargeDirection.Equals(FVector::RightVector, 0.01));
						Player->SetActorLocation(PreviousPlayer);
						Ram->TickComponent(0.1f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Final quarter second stays locked"), Ram->ChargeDirection.Equals(FVector::RightVector, 0.01));
						RamWall(RedPanel);
						TestTrue(TEXT("Second red impact brakes"), Ram->Phase == URLBossChargeComponent::EPhase::Braking);
						Ram->Cancel();
						Ram->MirrorBounces = 0;
						RamWall(FreePanel);
						TestTrue(TEXT("Neutral crash brakes without releasing the wall"),
							Ram->Phase == URLBossChargeComponent::EPhase::Braking &&
							!Chamber->bFirstMirrorReleased && OccupiedCount() == 1);
						TestTrue(TEXT("Neutral impact preserves both shields"), !MirrorBoss->IsShieldDisabled() &&
							MirrorBoss->IsShieldEmitterActive());
						auto FindStaggerOrbit = [World, MirrorBoss]() -> ARLExplosiveBossStaggerVisual*
						{
							for (TActorIterator<ARLExplosiveBossStaggerVisual> It(World); It; ++It)
							{
								if (It->GetOwner() == MirrorBoss) { return *It; }
							}
							return nullptr;
						};
						TestNull(TEXT("Neutral impact has no stagger effect"), FindStaggerOrbit());
						Ram->TickComponent(Ram->Remaining + 0.01f, LEVELTICK_All, nullptr);
						Ram->TickComponent(Ram->Remaining + 0.01f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Charge recovers with barrier active"), !Ram->IsActive() &&
							ShieldMove->IsShieldCommitted() && MirrorBoss->IsShieldEmitterActive());
						MirrorBoss->OnMirrorCounter.ExecuteIfBound();
						MirrorBoss->UpdateShieldRecovery(6.99f);
						TestTrue(TEXT("Shield counter gives full stagger"), FindStaggerOrbit() &&
							!MirrorBoss->IsShieldEmitterActive() && !MirrorBoss->IsReformingBarrier());
						MirrorBoss->UpdateShieldRecovery(0.02f);
						TestTrue(TEXT("Stagger enters protected recovery"), MirrorBoss->IsReformingBarrier());
						auto* WarningRing = MirrorBoss->ReformRing.Get();
						if (WarningRing && !WarningRing->HasActorBegunPlay())
						{
							// DispatchBeginPlay registers actor ticking. Replay the pool's inactive setup afterwards.
							WarningRing->DispatchBeginPlay();
							WarningRing->ActivateFromPool(WarningRing->GetActorTransform(), MirrorBoss, MirrorBoss,
								WarningRing->AttackData, false);
							MirrorBoss->UpdateShieldRecovery(0.1f);
						}
						TestTrue(TEXT("Reform ring visible and harmless during grace"), WarningRing &&
							WarningRing->GetRootComponent()->IsVisible() && !WarningRing->IsActorTickEnabled());
						MirrorBoss->UpdateShieldRecovery(0.81f);
						TestTrue(TEXT("Reform launches ring and queues counter burst"), WarningRing &&
							WarningRing->IsActorTickEnabled() && MirrorBoss->IsCounterPending());
						if (WarningRing) { WarningRing->ReturnToPool(); }
						TestTrue(TEXT("Both shields return after recovery"), !MirrorBoss->IsShieldDisabled() &&
							MirrorBoss->IsShieldEmitterActive());
						TestTrue(TEXT("Return pending after recovery"), ShieldMove->IsShieldCommitted());
						for (int32 StepIndex = 0; StepIndex < 140 && ShieldMove->IsShieldCommitted(); ++StepIndex)
						{
							ShieldMove->TickComponent(0.02f, LEVELTICK_All, nullptr);
						}
						TestTrue(TEXT("Returns to the live arena center"), FVector::Dist2D(MirrorBoss->GetActorLocation(), Chamber->Origin) < 100.);
						Chamber->UpdateMirrorPossession(nullptr);
						Chamber->UpdateMirrorPossession(MirrorBoss);
						int32 RecoveryShots = 0;
						const auto PreviousFire = ShieldAttack->OnFireShot;
						ShieldAttack->OnFireShot.BindLambda([&RecoveryShots, ShieldAttack]()
						{
							++RecoveryShots;
							ShieldAttack->Fire();
						});
						const FVector BurstAnchor = MirrorBoss->GetActorLocation();
						Player->SetActorLocation(BurstAnchor + MirrorBoss->GetActorRightVector() * 500.);
						ShieldAttack->StartFiring();
						ShieldAttack->BeginBurst();
						const FRotator BurstFacing = MirrorBoss->GetActorRotation();
						TestTrue(TEXT("Recovery burst faces player"), MirrorBoss->GetActorForwardVector().Dot(
							(Player->GetActorLocation() - BurstAnchor).GetSafeNormal2D()) > 0.99);
						TestTrue(TEXT("Opening shot starts a burst"), ShieldAttack->HasPendingBurstShots());
						for (int32 BurstStep = 0; BurstStep < 2; ++BurstStep)
						{
							ShieldMove->TickComponent(0.18f, LEVELTICK_All, nullptr);
							ShieldAttack->FireNextShot();
						}
						ShieldAttack->OnFireShot = PreviousFire;
						TestEqual(TEXT("Reform counter fires exactly three shots"), RecoveryShots, 3);
						ShieldMove->TickComponent(0.79f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Shield stays fixed through burst and recovery"), ShieldMove->IsShieldCommitted() &&
							!ShieldMove->IsRepositioning() && MirrorBoss->GetActorRotation().Equals(BurstFacing, 0.1) &&
							MirrorBoss->GetActorLocation().Equals(BurstAnchor, 0.1));
						ShieldMove->TickComponent(0.02f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Strafe resumes after hold"), !ShieldMove->IsShieldCommitted() && ShieldMove->IsRepositioning());
						ShieldMove->StopAttackStrafe();
						TestEqual(TEXT("Stationary burst keeps the same delay"), ShieldMove->FinishShieldBurst(2.f), 2.f);
						ShieldMove->TickComponent(0.81f, LEVELTICK_All, nullptr);
						TestFalse(TEXT("Second burst holds position"), ShieldMove->IsRepositioning());
						ShieldMove->FinishShieldBurst(2.f);
						ShieldMove->TickComponent(0.81f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Third burst strafes again"), ShieldMove->IsRepositioning());
						ShieldMove->StopAttackStrafe();
						MirrorBoss->PatternIndex = 7;
						TestTrue(TEXT("Eighth slot fires without charging"), MirrorBoss->TryAlternateAttack() &&
							!Ram->IsActive() && MirrorBoss->PatternIndex == 0);
						ShieldAttack->StopFiring();
						auto BankDamage = [&](int32 Banks, ARLProjectileMirrorWall* Second = nullptr)
						{
							auto* PoolForBoss = World->GetSubsystem<URLProjectilePoolSubsystem>();
							auto* Orb = PoolForBoss->AcquireProjectile(ARLProjectile::StaticClass(),
								FTransform(RoomSpawn + FVector(0,0,2000)), MirrorBoss, MirrorBoss);
							FHitResult Contact(FreePanel, Cast<UPrimitiveComponent>(FreePanel->GetRootComponent()),
								FreePanel->GetActorLocation(), -FVector::ForwardVector);
							Contact.bBlockingHit = true;
							auto* OrbMotion = Orb->FindComponentByClass<UProjectileMovementComponent>();
							OrbMotion->OnProjectileBounce.Broadcast(Contact, FVector::ForwardVector);
							Orb->Reflect(Player, Player, FVector::ForwardVector, {});
							TestEqual(TEXT("Ignore pre-parry banks"), Orb->GetPlayerRicochets(), 0);
							if (Second) { Orb->GetFieldResponse()->SetAimedBanks(FreePanel, Second); }
							for (int32 BounceIndex = 0; BounceIndex < Banks; ++BounceIndex)
							{
								if (Second && BounceIndex == 1)
								{
									Contact = FHitResult(Second, Cast<UPrimitiveComponent>(Second->GetRootComponent()),
										Second->GetActorLocation(), -FVector::ForwardVector);
									Contact.bBlockingHit = true;
								}
								OrbMotion->OnProjectileBounce.Broadcast(Contact, FVector::ForwardVector);
							}
							const float Applied = MirrorBoss->TakeDamage(4.f * Orb->GetMirrorGrowthMultiplier(), FDamageEvent(), nullptr, Orb);
							PoolForBoss->ReleaseProjectile(Orb);
							return Applied;
						};
						TestTrue(TEXT("Body barrier starts active"), MirrorBoss->IsShieldEmitterActive());
						TestEqual(TEXT("Direct reflection absorbed"), BankDamage(0), 0.f);
						TestTrue(TEXT("Guard contact also absorbed"), MirrorBoss->TryAbsorbReflectedProjectile());
						TestEqual(TEXT("Long bank absorbed"), BankDamage(3), 0.f);
						TestEqual(TEXT("No accidental release"), OccupiedCount(), 1);
						TestEqual(TEXT("Unplanned double bank only takes one wall"), BankDamage(2), 0.f);
						TestTrue(TEXT("First capture leaves barrier intact"), MirrorBoss->IsShieldEmitterActive());
						TestEqual(TEXT("First capture cannot open melee"), MirrorBoss->TakeBatHit(4.f, Player), 0.f);
						TestEqual(TEXT("All clear"), OccupiedCount(), 0);
						TestFalse(TEXT("First release keeps shield up"), MirrorBoss->IsShieldDisabled());
						TestTrue(TEXT("Next wall warning starts immediately"),
							Chamber->MirrorControl == URLLinearChamberComponent::EMirrorControl::Warning);
						Chamber->ReleaseOccupiedMirror();
						TestFalse(TEXT("Cannot double release during warning"), MirrorBoss->IsShieldDisabled());
						MirrorBoss->UpdateShieldRecovery(0.24f);
						TestTrue(TEXT("First capture interrupts without dropping shield"), MirrorBoss->IsCounterPending() && !Ram->IsActive());
						MirrorBoss->UpdateShieldRecovery(0.02f);
						ShieldAttack->StartFiring();
						ShieldAttack->BeginBurst();
						TestTrue(TEXT("Capture counter starts burst"), ShieldAttack->HasPendingBurstShots());
						Chamber->Elapsed += 0.61f;
						Chamber->UpdateMirrorPossession(MirrorBoss);
						TestEqual(TEXT("Occupation does not wait on the burst"), OccupiedCount(), 1);
						ShieldAttack->FireNextShot();
						ShieldAttack->FireNextShot();
						ShieldAttack->StopFiring();
						for (TActorIterator<ARLProjectile> ShotIt(World); ShotIt; ++ShotIt)
						{
							if (ShotIt->IsPoolActive() && ShotIt->GetOwner() == MirrorBoss)
							{
								// No world ticks here to finish the projectile fade before the next volley.
								World->GetSubsystem<URLProjectilePoolSubsystem>()->ReleaseProjectile(*ShotIt);
							}
						}
						Chamber->UpdateMirrorPossession(MirrorBoss);
						TestEqual(TEXT("Only one wall reclaimed"), OccupiedCount(), 1);
						FreePanel = Chamber->ChamberMirrors[Chamber->PossessionIndex].Wall.Get();
						TestTrue(TEXT("Next wall occupied"), FreePanel->GetPossessor() == MirrorBoss && !RedPanel->GetPossessor());
						const FVector ArenaCenter = Chamber->Origin;
						const FVector BossCenter = ArenaCenter + FVector(0,0,MirrorBoss->GetSimpleCollisionHalfHeight() + 5.);
						MirrorBoss->SetActorLocation(BossCenter);
						Player->SetActorLocation(ArenaCenter + FVector(0,450,96));
						Chamber->UpdateMirrorCombat(*MirrorBoss, 0.02f);
						TestTrue(TEXT("Bank shot uses a claimed wall"), Chamber->BankVolley.VolleyMirror.IsValid() &&
							Chamber->BankVolley.VolleyMirror->GetPossessor() == MirrorBoss);
						TestTrue(TEXT("Both guide segments"), Chamber->BankVolley.BankGuides[0].IsValid() && Chamber->BankVolley.BankGuides[1].IsValid());
						Chamber->Elapsed += 0.79f;
						Chamber->UpdateMirrorCombat(*MirrorBoss, 0.79f);
						TestEqual(TEXT("Full warning before launch"), Chamber->BankVolley.BankShotsLeft, 3);
						const FVector LockedRay = Chamber->BankVolley.BankDirections[0];
						Player->SetActorLocation(ArenaCenter + FVector(0,-450,96));
						for (int32 ShotIndex = 0; ShotIndex < 3; ++ShotIndex)
						{
							Chamber->Elapsed += ShotIndex ? 0.17f : 0.02f;
							Chamber->UpdateMirrorCombat(*MirrorBoss, 0.02f);
						}
						int32 LiveBanks = 0;
						for (TActorIterator<ARLProjectile> BankIt(World); BankIt; ++BankIt)
						{
							if (!BankIt->IsPoolActive() || BankIt->GetOwner() != MirrorBoss) { continue; }
							++LiveBanks;
							TestTrue(TEXT("Burst keeps original aim"), BankIt->GetVelocity().GetSafeNormal().Dot(LockedRay) > 0.999);
							if (LiveBanks == 1)
							{
								auto* BankMotion = BankIt->FindComponentByClass<UProjectileMovementComponent>();
								for (int32 Frame = 0; Frame < 100 && BankIt->IsPoolActive() && BankIt->GetMirrorGrowthMultiplier() < 1.05f; ++Frame)
								{
									BankMotion->TickComponent(0.01f, LEVELTICK_All, nullptr);
								}
								const FVector ExpectedRay = (ArenaCenter + FVector(0,450,0) - BankIt->GetActorLocation()).GetSafeNormal2D();
								TestTrue(TEXT("Bank returns to telegraphed target"), BankIt->GetMirrorGrowthMultiplier() > 1.f &&
									BankMotion->Velocity.GetSafeNormal2D().Dot(ExpectedRay) > 0.998);
							}
							World->GetSubsystem<URLProjectilePoolSubsystem>()->ReleaseProjectile(*BankIt);
						}
						TestEqual(TEXT("Three boss bank shots"), LiveBanks, 3);
						// Exercise each later phase on the same occupied panel before compression.
						const FVector AcrossWall = FreePanel->GetActorForwardVector().GetSafeNormal2D();
						auto* PhaseHealth = MirrorBoss->FindComponentByClass<URLHealthComponent>();
						for (int32 Phase = 1; Phase <= 3; ++Phase)
						{
							PhaseHealth->InitializeHealth(320.f, 320.f - 80.f * Phase);
							Chamber->MirrorWarningAt = Chamber->Elapsed - URLLinearChamberComponent::MirrorWarningDuration;
							Chamber->BankVolley.NextBankAction = Chamber->Elapsed;
							Player->SetActorLocation(ArenaCenter + AcrossWall * 350. + FVector(0,0,96));
							Chamber->UpdateMirrorCombat(*MirrorBoss, 0.01f);
							const bool bFan = Phase != 2;
							int32 Shown = 0;
							for (const auto& Guide : Chamber->BankVolley.BankGuides)
							{
								if (Guide.IsValid() && !Guide->IsHidden()) { ++Shown; }
							}
							TestEqual(TEXT("Each bank ray has two visible segments"), Shown, bFan ? 6 : 2);
							int32 Rings = 0;
							for (TActorIterator<ARLExpandingRingAttack> Ring(World); Ring; ++Ring)
							{
								if (Ring->IsPoolActive() && Ring->GetOwner() == MirrorBoss)
								{
									++Rings;
									Ring->ReturnToPool();
								}
							}
							TestEqual(TEXT("Only critical bank adds a ring"), Rings, Phase == 3 ? 1 : 0);
							auto AdvanceVolley = [&](float Seconds)
							{
								Chamber->Elapsed += Seconds;
								Chamber->UpdateMirrorCombat(*MirrorBoss, Seconds);
							};
							const FVector InitialRay = Chamber->BankVolley.BankDirections[0];
							AdvanceVolley(0.81f);
							if (!bFan)
							{
								Player->SetActorLocation(ArenaCenter - AcrossWall * 350. + FVector(0,0,96));
								AdvanceVolley(0.17f);
								const FVector NewAim = Chamber->BankVolley.BankDirections[0];
								TestFalse(TEXT("Delayed shot reacquires once"), NewAim.Equals(InitialRay, 0.001));
								Player->SetActorLocation(ArenaCenter + FVector(0,0,96));
								AdvanceVolley(0.59f);
								TestEqual(TEXT("Third shot waits for new warning"), Chamber->BankVolley.BankShotsLeft, 1);
								AdvanceVolley(0.02f);
								TestTrue(TEXT("Final aim remains locked"), NewAim.Equals(Chamber->BankVolley.BankDirections[0]));
							}
							int32 ShotCount = 0;
							int32 Matches[3] = {};
							for (TActorIterator<ARLProjectile> VolleyIt(World); VolleyIt; ++VolleyIt)
							{
								if (!VolleyIt->IsPoolActive() || VolleyIt->GetOwner() != MirrorBoss) { continue; }
								++ShotCount;
								const FVector Ray = VolleyIt->GetVelocity().GetSafeNormal2D();
								for (int32 Lane = 0; Lane < 3; ++Lane)
								{
									const FVector Expected = bFan ? Chamber->BankVolley.BankDirections[Lane] : Lane == 0 ? InitialRay : Chamber->BankVolley.BankDirections[0];
									if (Ray.Equals(Expected, 0.001)) { ++Matches[Lane]; }
								}
								if (bFan)
								{
									auto* Flight = VolleyIt->FindComponentByClass<UProjectileMovementComponent>();
									for (int32 Frame = 0; Frame < 100 && VolleyIt->IsPoolActive() && VolleyIt->GetMirrorGrowthMultiplier() < 1.05f; ++Frame)
									{
										Flight->TickComponent(0.01f, LEVELTICK_All, nullptr);
									}
									TestTrue(TEXT("Fan rebounds off mirror"), VolleyIt->GetMirrorGrowthMultiplier() > 1.f &&
										Flight->Velocity.GetSafeNormal2D().Dot(Ray.MirrorByVector(FreePanel->GetActorRightVector())) > 0.998);
								}
								World->GetSubsystem<URLProjectilePoolSubsystem>()->ReleaseProjectile(*VolleyIt);
							}
							TestEqual(TEXT("Later volleys keep three shots"), ShotCount, 3);
							TestTrue(TEXT("Shots match locked guides"), Matches[0] == (bFan ? 1 : 2) && Matches[1] == 1 && Matches[2] == 1);
							TestEqual(TEXT("Volley completes"), Chamber->BankVolley.BankShotsLeft, 0);
						}
						PhaseHealth->InitializeHealth(320.f, 320.f);
						const FVector WallHome = FreePanel->GetActorLocation();
						FVector Inward = FreePanel->GetActorRightVector().GetSafeNormal2D();
						if ((ArenaCenter - WallHome).Dot(Inward) < 0.) { Inward *= -1.; }
						Player->SetActorLocation(WallHome + Inward * 150.);
						Chamber->Elapsed = Chamber->MirrorWarningAt + URLLinearChamberComponent::MirrorWarningDuration + 3.f;
						Chamber->UpdateMirrorCombat(*MirrorBoss, 0.01f);
						TestTrue(TEXT("Three seconds before compression"), FreePanel->GetActorLocation().Equals(WallHome));
						for (int32 Frame = 0; Frame < 80; ++Frame)
						{
							Chamber->Elapsed += 0.1f;
							Chamber->UpdateMirrorCombat(*MirrorBoss, 0.1f);
						}
						const double Travel = (FreePanel->GetActorLocation() - WallHome).Dot(Inward);
						TestTrue(TEXT("Wall moves forty percent inward"), FMath::IsNearlyEqual(Travel,
							0.4 * ((ArenaCenter - WallHome).Dot(Inward) - 20.), 2.));
						TestTrue(TEXT("Player kept inside"), (Player->GetActorLocation() - FreePanel->GetActorLocation()).Dot(Inward)
							> Player->GetSimpleCollisionRadius());
						// A single moving wall shifts both the center and the edge of the inner 60%.
						Player->SetActorLocation(BossCenter);
						const FVector NearSide = FreePanel->GetActorLocation() + Inward * 20.;
						double CurrentWidth = 0.;
						for (const auto& PanelInfo : Chamber->ChamberMirrors)
						{
							const double Across = (PanelInfo.Wall->GetActorLocation() - NearSide).Dot(Inward);
							CurrentWidth = FMath::Max(CurrentWidth, Across - 20.);
						}
						const FVector InnerEdge = NearSide + Inward * (CurrentWidth * 0.2);
						MirrorBoss->SetActorLocation(FVector(InnerEdge.X, InnerEdge.Y, BossCenter.Z) - Inward * 160.);
						ShieldMove->TickComponent(0.3f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Compressed arena constrains boss to live central 60 percent"),
							FVector::Dist2D(MirrorBoss->GetActorLocation(), InnerEdge) < 3.);
						auto* CompressedWall = FreePanel;
						FreePanel = RedPanel; // Bank off the previously released wall.
						TestEqual(TEXT("Second capture absorbed"), BankDamage(2), 0.f);
						TestEqual(TEXT("No pre-stagger HP loss"), MirrorHealth->GetCurrentHealth(), 320.f);
						TestFalse(TEXT("Full stagger drops body barrier"), MirrorBoss->IsShieldEmitterActive());
						TestTrue(TEXT("Barrier visual and collision off in stagger"), !Body->IsVisible() && Sphere->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
						TestEqual(TEXT("Second capture clears the single wall"), OccupiedCount(), 0);
						TestTrue(TEXT("Second capture staggers immediately"), MirrorBoss->IsShieldDisabled());
						auto ReadHullTint = [&]()
						{
							auto* Material = Cast<UMaterialInstanceDynamic>(Hull->GetMaterial(0));
							return Material ? Material->K2_GetVectorParameterValue(TEXT("Tint")) : FLinearColor::Black;
						};
						MirrorBoss->UpdateHoverPresentation(0.016f, false);
						TestTrue(TEXT("Capture flashes cyan without health loss"), ReadHullTint().G > ReadHullTint().R);
						Chamber->Elapsed += 0.8f;
						Chamber->UpdateMirrorCombat(*MirrorBoss, 0.8f);
						TestTrue(TEXT("Released wall returns home"), CompressedWall->GetActorLocation().Equals(WallHome, 1.));
						TestTrue(TEXT("Full stagger"), MirrorBoss->IsShieldDisabled());
						MirrorBoss->UpdateHoverPresentation(0.3f, false);
						TestTrue(TEXT("Stagger lands the hull and hides the rim"), Hull->GetRelativeLocation().Z < -100.f && !MirrorFrame->IsVisible());
						TestTrue(TEXT("No shield or attacks during stagger"), Plate && !Plate->IsVisible() &&
							Plate->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Ram->IsActive() &&
							!ShieldAttack->HasPendingBurstShots() && !Chamber->BankVolley.BankShotsLeft);
						TWeakObjectPtr<ARLExplosiveBossStaggerVisual> Orbit = FindStaggerOrbit();
						if (TestTrue(TEXT("R02 creates stagger orbit"), Orbit.IsValid()))
						{
							TestTrue(TEXT("Stagger stars follow the landed shell"),
								Orbit->GetRootComponent()->GetAttachParent() == Hull &&
								FVector::Dist(Orbit->GetActorLocation(), Hull->GetComponentLocation()) < 170.);
							TInlineComponentArray<UStaticMeshComponent*> Stars(Orbit.Get());
							TestEqual(TEXT("Three stars above R02"), Stars.Num(), 3);
							for (auto* Star : Stars)
							{
								TestTrue(TEXT("Visible star with mesh and material"), Star->IsVisible() && Star->GetStaticMesh() && Star->GetMaterial(0));
								const FVector PreviousStar = Star->GetComponentLocation();
								Orbit->Tick(0.05f);
								TestTrue(TEXT("Star orbits above head"), Star->GetComponentLocation().Z > MirrorBoss->GetActorLocation().Z &&
									!Star->GetComponentLocation().Equals(PreviousStar, 0.1));
							}
						}
						const FVector StaggerPosition = MirrorBoss->GetActorLocation();
						ShieldMove->TickComponent(0.2f, LEVELTICK_All, nullptr);
						TestTrue(TEXT("Stagger locks movement"), MirrorBoss->GetActorLocation().Equals(StaggerPosition));
						auto CheckRecoveredBarrier = [&]()
						{
							MirrorBoss->UpdateHoverPresentation(0.1f, false);
							TestTrue(TEXT("Recovery lifts hull and restores frame"), Hull->GetRelativeLocation().Z > -10.f && MirrorFrame->IsVisible());
							TestTrue(TEXT("Personal barrier visible after stagger"), MirrorBoss->IsShieldEmitterActive() && Body && Body->IsVisible());
							TestTrue(TEXT("Personal barrier blocks projectiles"), Sphere &&
								Sphere->GetCollisionEnabled() == ECollisionEnabled::QueryOnly &&
								Sphere->GetCollisionResponseToChannel(ECC_WorldDynamic) == ECR_Block);
							Player->SetActorLocation(MirrorBoss->GetActorLocation() - MirrorBoss->GetActorForwardVector() * 220.);
							TestEqual(TEXT("Personal barrier blocks rear melee"), MirrorBoss->TakeBatHit(4.f, Player), 0.f);
						};
						auto CheckBarrierReform = [&]()
						{
							TestTrue(TEXT("Recovery starts immediately without stars"), MirrorBoss->IsReformingBarrier() && !FindStaggerOrbit());
							const float BeforeReform = MirrorHealth->GetCurrentHealth();
							MirrorBoss->UpdateShieldRecovery(0.4f);
							Chamber->UpdateMirrorPossession(MirrorBoss);
							TestTrue(TEXT("Forming shield visible without collision or attacks"), Body->IsVisible() &&
								Sphere->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
								!ShieldAttack->HasPendingBurstShots() && !Ram->IsActive() &&
								Chamber->MirrorControl == URLLinearChamberComponent::EMirrorControl::Stagger);
							TestEqual(TEXT("Grace blocks melee"), MirrorBoss->TakeBatHit(4.f, Player), 0.f);
							TestEqual(TEXT("Grace blocks bank"), BankDamage(1), 0.f);
							TestEqual(TEXT("Grace preserves health"), MirrorHealth->GetCurrentHealth(), BeforeReform);
							MirrorBoss->UpdateShieldRecovery(0.39f);
							TestTrue(TEXT("Still recovering at 0.79s"), MirrorBoss->IsReformingBarrier());
							MirrorBoss->UpdateShieldRecovery(0.02f);
							TestFalse(TEXT("Recovery complete after 0.8s"), MirrorBoss->IsShieldDisabled());
							CheckRecoveredBarrier();
						};
						MirrorBoss->UpdateShieldRecovery(6.99f);
						TestTrue(TEXT("Actual R02 opening lasts through 6.99s"), Orbit.IsValid() && !MirrorBoss->IsReformingBarrier());
						const float BeforeStagger = MirrorHealth->GetCurrentHealth();
						for (int32 Swing = 0; Swing < 14; ++Swing)
						{
							TestTrue(TEXT("Shield stays down before threshold"), MirrorBoss->IsShieldDisabled());
							TestEqual(TEXT("Stagger bat bonus capped on last swing"), MirrorBoss->TakeBatHit(4.f, Player), Swing == 13 ? 2.f : 6.f);
							MirrorBoss->UpdateHoverPresentation(0.016f, false);
							TestTrue(TEXT("Each damaging swing flashes warm"), ReadHullTint().R > ReadHullTint().G);
							TestTrue(TEXT("Hit recoil leaves capsule stationary"), MirrorBoss->GetActorLocation().Equals(StaggerPosition));
							MirrorBoss->UpdateHoverPresentation(0.2f, false);
							TestTrue(TEXT("Hit flash fades"), ReadHullTint().Equals(FLinearColor::White));
						}
						TestFalse(TEXT("Stars stop on early recovery"), Orbit.IsValid());
						CheckBarrierReform();
						TestEqual(TEXT("Stagger loses at most 25 percent to bat"), BeforeStagger - MirrorHealth->GetCurrentHealth(), 80.f);
						TestTrue(TEXT("Barrier returns on damage limit"), MirrorBoss->IsShieldEmitterActive());
						Chamber->UpdateMirrorPossession(MirrorBoss);
						TestTrue(TEXT("Warn on actual recovery"), Chamber->MirrorControl == URLLinearChamberComponent::EMirrorControl::Warning);
						Chamber->Elapsed += 0.61f;
						Chamber->UpdateMirrorPossession(MirrorBoss);
						const float ProtectedHealth = MirrorHealth->GetCurrentHealth();
						TestEqual(TEXT("Barrier absorbs bank"), BankDamage(1), 0.f);
						TestEqual(TEXT("Barrier preserves boss HP"), MirrorHealth->GetCurrentHealth(), ProtectedHealth);
						CheckRecoveredBarrier();
						TestTrue(TEXT("Protected bank counts as first release"), Chamber->bFirstMirrorReleased);
						TestFalse(TEXT("Next cycle also needs two releases"), MirrorBoss->IsShieldDisabled());
						Chamber->Elapsed += 1.1f;
						Chamber->UpdateMirrorPossession(MirrorBoss);
						TestEqual(TEXT("Second protected bank is absorbed"), BankDamage(1), 0.f);
						TestEqual(TEXT("New stagger refreshes cap and clips excess"), MirrorBoss->TakeBatHit(80.f, Player), 80.f);
						CheckBarrierReform();
						PhaseHealth->InitializeHealth(320.f, 240.f);
						MirrorBoss->DisableShield(7.f, true);
						TestEqual(TEXT("Mixed stagger bat damage"), MirrorBoss->TakeBatHit(51.f, Player), 76.5f);
						TestTrue(TEXT("Still staggered after 76.5 damage"), FindStaggerOrbit() && !MirrorBoss->IsReformingBarrier());
						TestEqual(TEXT("Ricochet limited to remaining stagger damage"), BankDamage(1), 3.5f);
						TestEqual(TEXT("Mixed attacks stop at 25 percent"), MirrorHealth->GetCurrentHealth(), 160.f);
						CheckBarrierReform();
						MirrorBoss->DisableShield(7.f, true);
						MirrorBoss->UpdateShieldRecovery(6.99f);
						TestTrue(TEXT("Stars and opening last through 6.99 seconds without damage"),
							MirrorBoss->IsShieldDisabled() && FindStaggerOrbit() && Plate && !Plate->IsVisible());
						MirrorBoss->UpdateShieldRecovery(0.02f);
						CheckBarrierReform();
						Chamber->UpdateMirrorPossession(MirrorBoss);
						TestTrue(TEXT("Warn on actual recovery"), Chamber->MirrorControl == URLLinearChamberComponent::EMirrorControl::Warning);
						Chamber->Elapsed += 0.61f;
						Chamber->UpdateMirrorPossession(MirrorBoss);
						MirrorBoss->SetActorLocation(BossCenter);
						Player->SetActorLocation(BossCenter + FVector(650, 0, 0));
						const FTransform HomePlate = Plate->GetRelativeTransform();
						MirrorBoss->PatternIndex = 2;
						TestTrue(TEXT("Reform forces a three-shot counter before resuming rotation"),
							MirrorBoss->IsCounterPending() && !MirrorBoss->TryAlternateAttack() && MirrorBoss->PatternIndex == 2);
						int32 LeadShots = 0;
						const auto SavedShotCallback = ShieldAttack->OnShotSpawned;
						ShieldAttack->OnShotSpawned.BindLambda([&LeadShots]() { ++LeadShots; });
						TestTrue(TEXT("Throw enters rotation"), MirrorBoss->TryAlternateAttack());
						TestEqual(TEXT("First shot on throw warning"), LeadShots, 1);
						MirrorBoss->UpdateShieldRecovery(0.20f);
						TestEqual(TEXT("Second shot is delayed"), LeadShots, 1);
						MirrorBoss->UpdateShieldRecovery(0.40f);
						TestEqual(TEXT("Two shots before shield launches"), LeadShots, 2);
						ShieldAttack->OnShotSpawned = SavedShotCallback;
						TestTrue(TEXT("Plate warns before detaching"), WarningDecal->IsVisible() &&
							Plate->GetRelativeTransform().Equals(HomePlate));
						MirrorBoss->UpdateShieldRecovery(0.25f);
						TestTrue(TEXT("Plate leaves the shield emitter behind"), MirrorBoss->IsShieldEmitterActive() &&
							FVector::Dist2D(Plate->GetComponentLocation(), MirrorBoss->GetShieldShotTransform(16.f).GetLocation()) > 100.);
						Player->SetActorLocation(BossCenter + FVector(0, 650, 0));
						bool bRebounded = false;
						for (int32 Frame = 0; Frame < 300 && MirrorBoss->IsThrowingShield(); ++Frame)
						{
							MirrorBoss->UpdateShieldRecovery(0.02f);
							bRebounded |= MirrorBoss->ThrowPhase == ARLDirectionalShieldBoss::EThrowPhase::Rebound;
						}
						TestTrue(TEXT("Shield rebounds at arena wall"), bRebounded);
						TestTrue(TEXT("Plate returns to socket"), !MirrorBoss->IsThrowingShield() &&
							Plate->GetRelativeTransform().Equals(HomePlate, 0.01));
						ARLProjectileMirrorWall* OtherPanel = nullptr;
						FreePanel = nullptr;
						for (auto& Panel : Chamber->ChamberMirrors)
						{
							if (Panel.Wall->GetPossessor()) { continue; }
							if (!FreePanel) { FreePanel = Panel.Wall.Get(); }
							else { OtherPanel = Panel.Wall.Get(); break; }
						}
						if (!TestNotNull(TEXT("Second neutral panel"), OtherPanel)) { return false; }
						const FVector BankAxis = (FreePanel->GetActorLocation() - BossCenter).GetSafeNormal2D();
						Player->SetActorLocation(BossCenter + BankAxis * 650.);
						const int32 PreviousClaim = Chamber->PossessionIndex;
						TestTrue(TEXT("Direct return throw starts"), MirrorBoss->BeginShieldThrow());
						MirrorBoss->UpdateShieldRecovery(0.85f);
						TArray<FVector> DirectPlatePath;
						TestTrue(TEXT("Direct shield aim predicts a body hit without a bank"),
							MirrorBoss->PreviewPlate(-BankAxis, DirectPlatePath) && DirectPlatePath.Num() == 2);
						MirrorBoss->ParryPlate(-BankAxis, false);
						TestFalse(TEXT("Catching the plate alone does not stagger"), MirrorBoss->IsShieldDisabled());
						MirrorBoss->UpdateShieldRecovery(0.4f);
						TestTrue(TEXT("Direct plate hit clears the claim and opens full stagger"),
							!MirrorBoss->IsThrowingShield() && !MirrorBoss->IsShieldEmitterActive() &&
							FindStaggerOrbit() && !Chamber->bFirstMirrorReleased && OccupiedCount() == 0);
						MirrorBoss->UpdateShieldRecovery(7.01f);
						MirrorBoss->UpdateShieldRecovery(0.81f);
						Chamber->UpdateMirrorPossession(nullptr);
						TestTrue(TEXT("No mirror claim or warning"), OccupiedCount() == 0 &&
							Chamber->MirrorControl == URLLinearChamberComponent::EMirrorControl::Rest);
						MirrorBoss->OnBankHit.ExecuteIfBound(true);
						TestFalse(TEXT("A normal double bank still requires a claim"), MirrorBoss->IsShieldDisabled());
						TestTrue(TEXT("Neutral arena throw starts"), MirrorBoss->BeginShieldThrow());
						MirrorBoss->UpdateShieldRecovery(0.85f);
						MirrorBoss->ParryPlate(BankAxis, false);
						for (int32 Frame = 0; Frame < 200 && MirrorBoss->IsThrowingShield(); ++Frame)
						{
							MirrorBoss->UpdateShieldRecovery(0.02f);
						}
						TestTrue(TEXT("Banked plate staggers without a claim"), !MirrorBoss->IsShieldEmitterActive() &&
							FindStaggerOrbit() && Chamber->MirrorControl == URLLinearChamberComponent::EMirrorControl::Stagger);
						MirrorBoss->UpdateShieldRecovery(7.01f);
						MirrorBoss->UpdateShieldRecovery(0.81f);
						Chamber->UpdateMirrorPossession(nullptr);
						Chamber->PossessionIndex = PreviousClaim;
						Chamber->UpdateMirrorPossession(MirrorBoss);
						Player->SetActorLocation(BossCenter + BankAxis * 650.);
						TestTrue(TEXT("Bank throw starts"), MirrorBoss->BeginShieldThrow());
						MirrorBoss->UpdateShieldRecovery(0.85f);
						auto* PlateParry = Player->GetParryComponent();
						PlateParry->CanPerformParry.BindLambda([] { return true; });
						Player->SetActorLocation(MirrorBoss->GetPlateLocation() + BankAxis * 100.);
						Player->SetActorRotation((-BankAxis).Rotation());
						PlateParry->bParryActive = PlateParry->bParryAttemptInProgress = true;
						PlateParry->BeginAimInput();
						PlateParry->UpdateParry();
						TestTrue(TEXT("Parry window catches thrown plate"), MirrorBoss->IsPlateHeld());
						Controller->SetControlRotation(BankAxis.Rotation());
						PlateParry->PressedAt -= 0.25;
						PlateParry->UpdateAim();
						TestTrue(TEXT("Held plate previews bank into body"), PlateParry->IsDoubleBankOnTarget() &&
							PlateParry->GetAimPath().Num() == 3);
						TestTrue(TEXT("Releasing aim launches plate"), PlateParry->ReleaseAimInput());
						PlateParry->CanPerformParry.Unbind();
						for (int32 Frame = 0; Frame < 200 && MirrorBoss->IsThrowingShield(); ++Frame)
						{
							MirrorBoss->UpdateShieldRecovery(0.02f);
						}
						TestTrue(TEXT("Banked shield opens full stagger"), !MirrorBoss->IsShieldEmitterActive() &&
							FindStaggerOrbit() && !Chamber->bFirstMirrorReleased);
						MirrorBoss->UpdateShieldRecovery(7.01f);
						MirrorBoss->UpdateShieldRecovery(0.81f);
						Chamber->UpdateMirrorPossession(nullptr);
						Chamber->UpdateMirrorPossession(MirrorBoss);
						const FVector RedAxis = (RedPanel->GetActorLocation() - BossCenter).GetSafeNormal2D();
						Player->SetActorLocation(BossCenter + RedAxis * 650.);
						TestTrue(TEXT("Red return throw starts"), MirrorBoss->BeginShieldThrow());
						MirrorBoss->UpdateShieldRecovery(0.85f);
						MirrorBoss->ParryPlate(RedAxis, false);
						Player->SetActorLocation(BossCenter);
						for (int32 Frame = 0; Frame < 100 && MirrorBoss->ThrowPhase == ARLDirectionalShieldBoss::EThrowPhase::Reflected; ++Frame)
						{
							MirrorBoss->UpdateShieldRecovery(0.02f);
						}
						TestTrue(TEXT("Red wall reclaims thrown shield"), MirrorBoss->CanParryPlate() &&
							MirrorBoss->ThrowPhase == ARLDirectionalShieldBoss::EThrowPhase::Rebound);
						MirrorBoss->CancelShieldThrow();
						Player->SetActorLocation(BossCenter + FVector(650, 0, 0));
						TestTrue(TEXT("Second throw starts"), MirrorBoss->BeginShieldThrow());
						MirrorBoss->UpdateShieldRecovery(0.85f);
						TestEqual(TEXT("Planned bank consumed by barrier"), BankDamage(2, OtherPanel), 0.f);
						TestTrue(TEXT("Planned double bank interrupts throw and staggers immediately"),
							!MirrorBoss->IsThrowingShield() && MirrorBoss->IsShieldDisabled() &&
							!MirrorBoss->IsShieldEmitterActive() && !Chamber->bFirstMirrorReleased && !Plate->IsVisible());
						MirrorBoss->UpdateShieldRecovery(7.01f);
						MirrorBoss->UpdateShieldRecovery(0.81f);
						Chamber->UpdateMirrorPossession(MirrorBoss);
						Chamber->Elapsed += 0.61f;
						Chamber->UpdateMirrorPossession(MirrorBoss);
						Chamber->ReleaseOccupiedMirror();
						TestTrue(TEXT("First release recorded"), Chamber->bFirstMirrorReleased);
						MirrorBoss->UpdateShieldRecovery(0.26f);
						Chamber->UpdateMirrorPossession(nullptr);
						TestFalse(TEXT("Encounter reset clears progress"), Chamber->bFirstMirrorReleased);
						Chamber->UpdateMirrorPossession(MirrorBoss);
						auto* Neutral = OtherPanel == RedPanel ? FreePanel : OtherPanel;
						const FVector TowardNeutral = (Neutral->GetActorLocation() - Chamber->Origin).GetSafeNormal2D();
						Player->SetActorLocation(Neutral->GetActorLocation() - TowardNeutral * 210.);
						Ram->MirrorBounces = 0;
						int32 ContactShots = 0;
						ShieldAttack->OnShotSpawned.BindLambda([&ContactShots]() { ++ContactShots; });
						RamWall(Neutral);
						ShieldAttack->OnShotSpawned = SavedShotCallback;
						TestEqual(TEXT("Body contact triggers immediate follow-up shot"), ContactShots, 1);
						TestTrue(TEXT("Hitting player ends charge without releasing the wall"), !Ram->IsActive() &&
							!Chamber->bFirstMirrorReleased && OccupiedCount() == 1);
						Player->SetActorLocation(BossCenter);
						Ram->MirrorBounces = 0;
						RamWall(RedPanel);
						RamWall(Neutral);
						TestTrue(TEXT("Red then neutral crash brakes without stagger or release"),
							Ram->Phase == URLBossChargeComponent::EPhase::Braking && !FindStaggerOrbit() &&
							MirrorBoss->IsShieldEmitterActive() && !MirrorBoss->IsShieldDisabled() &&
							!Chamber->bFirstMirrorReleased && OccupiedCount() == 1);
					}
				}
				Mode->StopRun();
			}
		}
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLShortRoundsTest, "ReflectionLab.Run.ShortRounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLShortRoundsTest::RunTest(const FString& Parameters)
{
	ARLGameModeBase* Mode = GetMutableDefault<ARLGameModeBase>();
	URLRunDefinitionDataAsset* Original = Mode->RunDefinition;
	const bool bWasPrepared = Mode->bShortRoundsPrepared;
	Mode->RunDefinition = DuplicateObject<URLRunDefinitionDataAsset>(Original, GetTransientPackage());
	Mode->bShortRoundsPrepared = false;
	const TArray<FRLRoundDefinition> Before = Mode->RunDefinition->Rounds;
	const bool bAlreadyExplicit = Mode->RunDefinition->bExplicitRoundLayout;
	Mode->PrepareShortRounds();
	int32 OutputIndex = 0;
	int32 MainRounds = 0;
	for (const FRLRoundDefinition& Round : Before)
	{
		const int32 Parts = bAlreadyExplicit || Round.bIsTutorial || Round.DifficultySchedule->Waves.Num() < 2 ? 1 : 2;
		int32 WaveIndex = 0;
		for (int32 Part = 0; Part < Parts; ++Part)
		{
			if (!TestTrue(TEXT("Split round exists"), Mode->RunDefinition->Rounds.IsValidIndex(OutputIndex)))
			{
				break;
			}
			const FRLRoundDefinition& Result = Mode->RunDefinition->Rounds[OutputIndex++];
			MainRounds += Result.bIsTutorial ? 0 : 1;
			for (const FRLWaveDefinition& Wave : Result.DifficultySchedule->Waves)
			{
				TestEqual(TEXT("Wave order preserved"), Wave.WaveName,
					Round.DifficultySchedule->Waves[WaveIndex++].WaveName);
			}
		}
		TestEqual(TEXT("All waves preserved"), WaveIndex, Round.DifficultySchedule->Waves.Num());
	}
	TestEqual(TEXT("Ten main rounds"), MainRounds, 10);
	const int32 Count = Mode->RunDefinition->Rounds.Num();
	Mode->PrepareShortRounds();
	TestEqual(TEXT("Restart does not split again"), Mode->RunDefinition->Rounds.Num(), Count);
	const bool bWasTutorialOnly = Mode->bTutorialOnlyMode;
	Mode->bTutorialOnlyMode = false;
	Mode->RunDefinition->StartingRoundNumber = 0;
	const int32 NormalStart = Mode->ResolveStartingRoundIndex();
	Mode->RunDefinition->StartingRoundNumber = 10;
	const int32 TenthRoundIndex = Mode->ResolveStartingRoundIndex();
	int32 MainRoundNumber = 0;
	for (int32 Index = 0; Index <= TenthRoundIndex; ++Index)
	{
		MainRoundNumber += Mode->RunDefinition->Rounds[Index].bIsTutorial ? 0 : 1;
	}
	TestEqual(TEXT("Start override selects displayed round ten after splitting"), MainRoundNumber, 10);
	Mode->bTutorialOnlyMode = true;
	const int32 TutorialIndex = Mode->RunDefinition->Rounds.IndexOfByPredicate(
		[](const FRLRoundDefinition& Round) { return Round.bIsTutorial; });
	TestEqual(TEXT("Tutorial mode ignores the main-round override"), Mode->ResolveStartingRoundIndex(), TutorialIndex);
	Mode->bTutorialOnlyMode = false;
	Mode->RunDefinition->StartingRoundNumber = 999;
	AddExpectedError(TEXT("Starting round 999 does not exist"), EAutomationExpectedErrorFlags::Contains, 1);
	TestEqual(TEXT("Invalid start override falls back to normal entry"), Mode->ResolveStartingRoundIndex(), NormalStart);
	Mode->bTutorialOnlyMode = bWasTutorialOnly;
	Mode->RunDefinition = Original;
	Mode->bShortRoundsPrepared = bWasPrepared;
	return true;
}
#endif
