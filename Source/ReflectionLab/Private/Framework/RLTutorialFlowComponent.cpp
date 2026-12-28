#include "Framework/RLTutorialFlowComponent.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLImpactMarks.h"
#include "Data/RLVeraDialogue.h"
#include "Combat/RLBreakableWall.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/RLFixedTurret.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/RLPlayerCharacter.h"
#include "UI/RLTutorialPromptWidget.h"

#define LOCTEXT_NAMESPACE "ReflectionLabTutorial"

namespace
{
	AActor* TrainingMarker(UWorld* World, const FString& Label)
	{
		TArray<AActor*> Markers;
		UGameplayStatics::GetAllActorsWithTag(World, FName(*Label), Markers);
		return Markers.IsEmpty() ? nullptr : Markers[0];
	}
}

void URLTutorialFlowComponent::OpenRoute()
{
	auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (!Mode || Room < 0 || Room >= 5) { return; }
	Mode->ClearActiveProjectiles();
	if (auto* Boom = TutorialBoundPlayer->FindComponentByClass<USpringArmComponent>())
	{
		TrainingCamera.Apply(*Boom, 0.f, nullptr, 1.f, nullptr);
	}
	Doors.Set(TrainingMarker(GetWorld(), FString::Printf(TEXT("TrainOut%d"), Room)), true, true);
	++Room;
	Doors.Set(TrainingMarker(GetWorld(), FString::Printf(TEXT("TrainIn%d"), Room)), true, false);
	Entry = TrainingMarker(GetWorld(), FString::Printf(TEXT("TrainStart%d"), Room));
	TutorialStage = ERLTutorialStage::WalkingToRoom;
	UE_LOG(LogTemp, Display, TEXT("Training route to room %d open"), Room);
}

void URLTutorialFlowComponent::EnterRoom(ARLGameModeBase& Mode)
{
	if (!Entry.IsValid() || !TutorialBoundPlayer ||
		FVector::DotProduct(TutorialBoundPlayer->GetActorLocation() - Entry->GetActorLocation(), Entry->GetActorForwardVector()) > 0.) { return; }
	auto* Enemy = Mode.GetTutorialEnemy();
	AActor* Anchor = TrainingMarker(GetWorld(), FString::Printf(TEXT("TrainShooter%d"), Room));
	if (!Enemy || !Anchor) { return; }
	GetWorld()->GetSubsystem<URLImpactMarks>()->BeginRoom(Entry->GetLevel());
	Doors.Set(TrainingMarker(GetWorld(), FString::Printf(TEXT("TrainIn%d"), Room)), false, true);
	if (Room == 4)
	{
		BlastTurret = Cast<ARLFixedTurret>(Anchor);
		Enemy->SetActorHiddenInGame(true);
		Enemy->SetActorEnableCollision(false);
	}
	else
	{
		Enemy->SetActorLocationAndRotation(Anchor->GetActorLocation(), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
		if (Room == 5)
		{
			Enemy->SetActorHiddenInGame(false);
			Enemy->SetActorEnableCollision(true);
			BlastTurret.Reset();
		}
	}
	if (const auto* Deck = TrainingMarker(GetWorld(), FString::Printf(TEXT("TrainDeck%d"), Room)))
	{
		const FBox Bounds = Deck->GetComponentsBoundingBox();
		TrainingArea = FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max));
	}
	if (auto* Boom = TutorialBoundPlayer->FindComponentByClass<USpringArmComponent>())
	{
		const auto* Frame = TrainingMarker(GetWorld(), FString::Printf(TEXT("TrainFrame%d"), Room));
		TrainingCamera.Apply(*Boom, 0.f, nullptr, 1.f, Frame);
	}
	Entry.Reset();
	NextTutorialProjectileRequestTimeSeconds = 0.f;
	bPreparingTutorialShot = false;
	switch (Room)
	{
	case 1: TutorialStage = ERLTutorialStage::WaitingForRollExplanation; break;
	case 2:
		AnnounceLesson(TEXT("TutorialParry"), ERLTutorialStage::WaitingForSuccessfulParry);
		break;
	case 3: AnnounceLesson(TEXT("TutorialGuard"), ERLTutorialStage::WaitingForCombo); break;
	case 4:
		PracticeTarget = Cast<ARLBreakableWall>(TrainingMarker(GetWorld(), TEXT("TrainWall")));
		AnnounceLesson(TEXT("TutorialBomb"), ERLTutorialStage::WaitingForExplosiveResolution);
		break;
	case 5: TutorialStage = ERLTutorialStage::WaitingForFinalCombatExplanation; break;
	default: break;
	}
	UE_LOG(LogTemp, Display, TEXT("Training room %d entered"), Room);
}

FText URLTutorialFlowComponent::GetObjectiveText(const ARLGameModeBase& GameMode) const
{
	if (!bTutorialPromptsEnabled || bTutorialPromptVisible || !GameMode.IsCurrentRoundTutorial())
	{
		return FText::GetEmpty();
	}
	if (GameMode.IsChoosingReward())
	{
		return TutorialStage == ERLTutorialStage::WaitingForRewardChoice
			? LOCTEXT("ChooseRewardObjective", "Choose a reward card") : FText::GetEmpty();
	}
	if (GameMode.GetRunState() != ERLRunState::PlayingRound) { return FText::GetEmpty(); }

	switch (TutorialStage)
	{
	case ERLTutorialStage::WaitingForMovement:
		return LOCTEXT("MoveObjective", "Move with WASD and aim with the mouse");
	case ERLTutorialStage::WaitingForRoll:
		return LOCTEXT("RollObjective", "Press Space to dodge roll");
	case ERLTutorialStage::WaitingForSuccessfulParry:
		return LOCTEXT("ParryObjective", "Left-click to parry a shot");
	case ERLTutorialStage::WaitingForAimedReturn:
		if (Room == 2) { return LOCTEXT("AimPlate", "Hold left click and return a shot to the shooter"); }
		return LOCTEXT("AimReturnObjective", "Hold left click to parry, aim, then release");
	case ERLTutorialStage::WaitingForPerfectParry:
		return LOCTEXT("PerfectObjective", "Parry a shot in the outer ring");
	case ERLTutorialStage::WaitingForCloseRangeParry:
		return LOCTEXT("CloseRangeObjective", "Parry a shot at close range");
	case ERLTutorialStage::WaitingForExplosiveResolution:
		if (Room == 4) { return LOCTEXT("BlastPlate", "Reflect a bomb into the wall at the exit"); }
		return LOCTEXT("ExplosiveObjective", "Parry an explosive shot");
	case ERLTutorialStage::WalkingToRoom:
		return LOCTEXT("WalkToRoom", "Follow the cyan path to the next room");
	case ERLTutorialStage::WaitingForCombo:
		return LOCTEXT("ComboObjective", "Parry two shots in a row");
	case ERLTutorialStage::WaitingForRingDodge:
		return LOCTEXT("RingObjective", "Roll through the red ring");
	case ERLTutorialStage::WaitingForShieldBreak:
		return GameMode.IsTutorialEnemyShieldActive()
			? LOCTEXT("ShieldObjective", "Return a shot to break the barrier") : FText::GetEmpty();
	case ERLTutorialStage::Complete:
	{
		const FText BatObjective = GameMode.GetArenaExperimentStatus();
		return BatObjective.IsEmpty() ? LOCTEXT("FinishObjective", "Defeat the enemy") : BatObjective;
	}
	default:
		return FText::GetEmpty();
	}
}

void URLTutorialFlowComponent::BindTutorialPlayer(ARLPlayerCharacter* PlayerCharacter)
{
	if (TutorialBoundPlayer)
	{
		TutorialBoundPlayer->OnParryComboChanged.RemoveDynamic(
			this, &ThisClass::HandleTutorialParryComboChanged);
	}

	TutorialBoundPlayer = PlayerCharacter;
	if (TutorialBoundPlayer)
	{
		TutorialBoundPlayer->OnParryComboChanged.AddUniqueDynamic(
			this, &ThisClass::HandleTutorialParryComboChanged);
	}
}

void URLTutorialFlowComponent::QueueTutorialStage(ERLTutorialStage NextStage)
{
	if (!GetWorld() || TutorialStage == ERLTutorialStage::WaitingForStageDelay) { return; }
	PendingTutorialStage = NextStage;
	TutorialStage = ERLTutorialStage::WaitingForStageDelay;
	TutorialPromptReadyTimeSeconds = GetWorld()->GetTimeSeconds() + TutorialStageDelaySeconds;
}

void URLTutorialFlowComponent::UpdateTutorial()
{
	if (!bTutorialPromptsEnabled || bTutorialPromptVisible || Controller()->IsPauseMenuVisible() || !GetWorld())
	{
		return;
	}

	ARLGameModeBase* GameMode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (!GameMode || !GameMode->IsCurrentRoundTutorial())
	{
		return;
	}
	Doors.Update(GetWorld()->GetDeltaSeconds());
	TrainingCamera.Update(GetWorld()->GetDeltaSeconds(), {});
	if (TutorialStage == ERLTutorialStage::WalkingToRoom)
	{
		EnterRoom(*GameMode);
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForStageDelay)
	{
		if (GetWorld()->GetTimeSeconds() < TutorialPromptReadyTimeSeconds) { return; }
		TutorialStage = PendingTutorialStage;
		bPreparingTutorialShot = false;
		NextTutorialProjectileRequestTimeSeconds = 0.0f;
	}
	if (GameMode->IsChoosingReward() && TutorialStage != ERLTutorialStage::WaitingForRewardChoice)
	{
		if (TutorialStage != ERLTutorialStage::WaitingForRewardExplanation)
		{
			QueueTutorialStage(ERLTutorialStage::WaitingForRewardExplanation);
			return;
		}
		ShowTutorialPrompt(TEXT("TutorialReward"),
			LOCTEXT("RoundRewardTitle", "ROUND CLEAR — CHOOSE A REWARD"),
			GameMode->IsLinearCampaign()
				? LOCTEXT("TrainingRoomRewardBody",
					"Choose an upgrade to carry into the next experiment.\nThe exit opens after you select a card.")
				: LOCTEXT("RoundRewardBody",
				"After clearing a round, choose one of three reward cards.\nThe selected upgrade lasts for the rest of that run.\nClose this message and select a card to finish the tutorial.\nTutorial upgrades reset when you start the main game."),
			ERLTutorialStage::WaitingForRewardChoice);
		return;
	}
	if (GameMode->GetRunState() != ERLRunState::PlayingRound)
	{
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForMovement &&
		bTutorialMovementObserved && bTutorialAimObserved)
	{
		if (Room == 0) { OpenRoute(); }
		else { QueueTutorialStage(ERLTutorialStage::WaitingForRollExplanation); }
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForRollExplanation)
	{
		ShowTutorialPrompt(TEXT("TutorialRoll"), LOCTEXT("RollTitle", "DODGE ROLL"),
			LOCTEXT("RollBody", "Hold WASD and press SPACE to roll in that movement direction.\nWithout movement input, you roll forward in the direction you face.\nYou are invulnerable while rolling.\nClose this message and complete one roll to continue."),
			ERLTutorialStage::WaitingForRoll);
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForRoll && bTutorialRollStarted &&
		TutorialBoundPlayer && !TutorialBoundPlayer->IsRolling())
	{
		QueueTutorialStage(Room == 1 ? ERLTutorialStage::WaitingForRingExplanation : ERLTutorialStage::WaitingForNormalProjectile);
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForAimExplanation)
	{
		ShowTutorialPrompt(TEXT("TutorialAim"), LOCTEXT("AimReturnTitle", "AIM YOUR RETURN"),
			Room == 2 ? LOCTEXT("AimTraining", "Hold left click when you parry. Aim at the shooter and release.") : LOCTEXT("AimReturnBody", "Parry a shot and keep holding the left mouse button.\nWhen time slows, move the mouse to aim along the guide.\nRelease the button to send the shot flying.\nTry it once to continue."),
			ERLTutorialStage::WaitingForAimedReturn);
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForPerfectExplanation)
	{
		ShowPerfectParryTutorial();
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForCloseRangeExplanation)
	{
		ShowTutorialPrompt(TEXT("TutorialClose"),
			LOCTEXT("CloseParryTitle", "CLOSE-RANGE PARRY"),
			LOCTEXT("CloseParryBody",
				"Let a projectile get close to your character before parrying.\nA close-range parry returns a faster, larger shot with extra piercing.\nDistance is measured from you to the projectile, not to the enemy.\nGuard shots still cannot damage enemies or pierce."),
			ERLTutorialStage::WaitingForCloseRangeParry);
		return;
	}

	if (TutorialStage == ERLTutorialStage::WaitingForTutorial)
	{
		if (TrainingMarker(GetWorld(), TEXT("TrainOut0"))) { Room = 0; }
		ShowTutorialPrompt(TEXT("TutorialMove"),
			LOCTEXT("MovementTitle", "MOVE & AIM"),
			LOCTEXT(
				"MovementBody",
				"Use WASD to move. Your character faces the mouse cursor.\nMove and move the mouse after closing this message to continue."),
			ERLTutorialStage::WaitingForMovement);
		return;
	}

	if (TutorialStage == ERLTutorialStage::WaitingForSuccessfulParry &&
		TutorialBoundPlayer && TutorialBoundPlayer->GetParryComboCount() > 0)
	{
		UE_LOG(
			LogTemp,
			Display,
			TEXT("Tutorial advanced after polling a successful parry."));
		QueueTutorialStage(ERLTutorialStage::WaitingForAimExplanation);
		return;
	}

	if (TutorialStage == ERLTutorialStage::WaitingForExplosiveResolution)
	{
		if (Room == 4)
		{
			if (PracticeTarget.IsValid() && PracticeTarget->GetRemainingHealth() == 0) { OpenRoute(); }
			else { UpdateTutorialProjectileRequest(*GameMode); }
			return;
		}
		bTutorialExplosiveParried |= HasActiveTutorialProjectile(ERLProjectileBehavior::Explosive, true);
		if (bTutorialExplosiveParried && !HasActiveTutorialProjectile(ERLProjectileBehavior::Explosive, true))
		{
			QueueTutorialStage(ERLTutorialStage::WaitingForGuardProjectile);
			return;
		}
	}
	if (Room == 2 && TutorialStage == ERLTutorialStage::WaitingForAimedReturn &&
		GameMode->GetTutorialEnemy() && GameMode->GetTutorialEnemy()->GetTutorialAimHits() != AimHitsAtStart)
	{
		OpenRoute();
		return;
	}

	if (TutorialStage == ERLTutorialStage::WaitingForComboExplanation)
	{
		ShowComboTutorial();
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForRingExplanation)
	{
		ShowTutorialPrompt(TEXT("TutorialRing"), LOCTEXT("RingTitle", "UNPARRYABLE RING"),
			LOCTEXT("RingBody", "The expanding red ring cannot be parried.\nOnly the ring's band deals damage; the inside is safe.\nHold WASD toward the other side and press SPACE to roll through it.\nSuccessfully avoid the ring while rolling to continue."),
			ERLTutorialStage::WaitingForRingDodge);
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForRingDodge)
	{
		UpdateTutorialRingRequest(*GameMode);
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForFinalCombatExplanation)
	{
		ShowTutorialPrompt(TEXT("TutorialBarrier"), LOCTEXT("TutorialShieldTitle", "BREAK THE BARRIER"),
			LOCTEXT("TutorialShieldBody", "Parry a shot back at the enemy to break its barrier.\nOnce the barrier is down, get close to hit the enemy directly with your bat."),
			ERLTutorialStage::WaitingForShieldBreak);
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForShieldBreak && !GameMode->IsTutorialEnemyShieldActive())
	{
		ShowTutorialPrompt(TEXT("TutorialBat"), LOCTEXT("TutorialFinisherTitle", "BAT ATTACK"),
			LOCTEXT("TutorialFinisherBody", "Get close, aim at the enemy, and left-click to hit it directly with your bat.\nLand one bat hit to practice. Then you can finish with the bat or reflected shots."),
			ERLTutorialStage::Complete);
		return;
	}
	UpdateTutorialProjectileRequest(*GameMode);
	if (TutorialStage == ERLTutorialStage::WaitingForCombo && TutorialBoundPlayer &&
		TutorialBoundPlayer->GetParryComboCount() >= TutorialComboBaseline + 2)
	{
		QueueTutorialStage(ERLTutorialStage::WaitingForComboExplanation);
		return;
	}

	if (TutorialStage != ERLTutorialStage::WaitingForNormalProjectile &&
		TutorialStage != ERLTutorialStage::WaitingForExplosiveProjectile &&
		TutorialStage != ERLTutorialStage::WaitingForGuardProjectile)
	{
		return;
	}

	const APawn* ControlledPawn = Controller()->GetPawn();
	if (!ControlledPawn)
	{
		return;
	}

	const float NormalDistanceSquared = FMath::Square(TutorialNormalProjectileTriggerDistance);
	const float SpecialDistanceSquared = FMath::Square(
		FMath::Min(TutorialSpecialProjectileTriggerDistance, 650.0f));
	for (TActorIterator<ARLProjectile> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		const ARLProjectile* Projectile = *Iterator;
		if (!Projectile->IsPoolActive() || Projectile->IsReflected())
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared2D(
			Projectile->GetActorLocation(), ControlledPawn->GetActorLocation());
		if (TutorialStage == ERLTutorialStage::WaitingForNormalProjectile &&
			Projectile->CanBeReflected() && !Projectile->IsExplosive() &&
			!Projectile->IsGuardProjectile() && DistanceSquared <= NormalDistanceSquared)
		{
			if (Room == INDEX_NONE) { GameMode->SetTutorialEnemyMovementLocked(false); }
			ShowTutorialPrompt(TEXT("TutorialParry"),
				LOCTEXT("ParryTitle", "PARRY"),
				LOCTEXT(
					"ParryBody",
					"Press Left Mouse Button to reflect projectiles in front of you.\nThe inner zone is a normal parry; the outer ring is a perfect parry."),
				ERLTutorialStage::WaitingForSuccessfulParry);
			return;
		}

		if (TutorialStage == ERLTutorialStage::WaitingForExplosiveProjectile &&
			Projectile->IsExplosive() && DistanceSquared <= SpecialDistanceSquared)
		{
			ShowTutorialPrompt(TEXT("TutorialBomb"),
				LOCTEXT("ExplosiveTitle", "EXPLOSIVE — PARRY"),
				Room == 4 ? LOCTEXT("BlastTraining", "Parry an explosive shot into the cracked wall at the exit.") : LOCTEXT(
					"ExplosiveBody",
					"Parry the blinking red shot to turn it into your bomb.\nIt keeps its speed; only speed rewards make it faster.\nIt explodes on enemy contact or when its restarted timer ends.\nThe practice enemy takes no damage. Parry one to continue."),
				ERLTutorialStage::WaitingForExplosiveResolution);
			return;
		}

		if (TutorialStage == ERLTutorialStage::WaitingForGuardProjectile &&
			Projectile->IsGuardProjectile() && DistanceSquared <= SpecialDistanceSquared)
		{
			ShowTutorialPrompt(TEXT("TutorialGuard"),
				LOCTEXT("GuardTitle", "GUARD SHOT"),
				Room == 3 ? LOCTEXT("ComboTraining", "Parry two guard shots in a row. Try the outer ring for a perfect parry or wait for a close parry. Either counts.") : LOCTEXT(
					"GuardBody",
					"You can parry this projectile, but it cannot damage enemies.\nUse it defensively to keep your combo alive."),
				ERLTutorialStage::WaitingForCombo);
			return;
		}
	}
}

void URLTutorialFlowComponent::UpdateTutorialRingRequest(ARLGameModeBase& GameMode)
{
	if (TutorialRing.IsValid() && TutorialRing->IsPoolActive() && !TutorialRing->IsActorBeingDestroyed()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextTutorialProjectileRequestTimeSeconds) { return; }
	ARLExpandingRingAttack* Ring = GameMode.RequestTutorialRingAttack();
	if (!Ring)
	{
		NextTutorialProjectileRequestTimeSeconds = Now + 0.25f;
		return;
	}
	TutorialRing = Ring;
	Ring->OnPlayerDodged.AddUniqueDynamic(this, &ThisClass::HandleTutorialRingDodged);
	// Bind before activation so an immediate contact cannot lose the success event.
	if (!Ring->StartAttack())
	{
		Ring->ReturnToPool();
		TutorialRing.Reset();
	}
	NextTutorialProjectileRequestTimeSeconds = Now + 0.75f;
}

void URLTutorialFlowComponent::HandleTutorialRingDodged(ARLPlayerCharacter* PlayerCharacter)
{
	if (TutorialStage != ERLTutorialStage::WaitingForRingDodge || PlayerCharacter != Controller()->GetPawn()) { return; }
	if (Room == 1) { OpenRoute(); }
	else { QueueTutorialStage(ERLTutorialStage::WaitingForFinalCombatExplanation); }
	// Successful practice ends this hazard; do not damage the player during the delay.
	if (TutorialRing.IsValid()) { TutorialRing->BeginFadeOut(); }
	TutorialRing.Reset();
}

void URLTutorialFlowComponent::UpdateTutorialProjectileRequest(ARLGameModeBase& GameMode)
{
	ERLProjectileBehavior RequestedBehavior;
	switch (TutorialStage)
	{
	case ERLTutorialStage::WaitingForNormalProjectile:
	case ERLTutorialStage::WaitingForSuccessfulParry:
	case ERLTutorialStage::WaitingForAimedReturn:
	case ERLTutorialStage::WaitingForPerfectParry:
	case ERLTutorialStage::WaitingForCloseRangeParry:
	case ERLTutorialStage::WaitingForShieldBreak:
		RequestedBehavior = ERLProjectileBehavior::Normal;
		break;
	case ERLTutorialStage::WaitingForExplosiveProjectile:
	case ERLTutorialStage::WaitingForExplosiveResolution:
		RequestedBehavior = ERLProjectileBehavior::Explosive;
		break;
	case ERLTutorialStage::WaitingForGuardProjectile:
	case ERLTutorialStage::WaitingForCombo:
		RequestedBehavior = ERLProjectileBehavior::Guard;
		break;
	default:
		return;
	}

	if (HasActiveTutorialProjectile(RequestedBehavior))
	{
		bPreparingTutorialShot = false;
		return;
	}

	const float CurrentTimeSeconds = GetWorld()->GetTimeSeconds();
	if (Room != 4 && !bPreparingTutorialShot)
	{
		auto* Shooter = GameMode.GetTutorialEnemy();
		if (!Shooter || Shooter->IsSpawning() ||
			CurrentTimeSeconds + URLEnemyAttackComponent::ShotWindup < NextTutorialProjectileRequestTimeSeconds) { return; }
		if (Room == 3)
		{
			const TCHAR* Tag = TutorialBoundPlayer && TutorialBoundPlayer->GetParryComboCount() > TutorialComboBaseline
				? TEXT("TrainAlternate") : TEXT("TrainShooter3");
			if (auto* Point = TrainingMarker(GetWorld(), Tag)) { Shooter->SetActorLocation(Point->GetActorLocation()); }
		}
		bPreparingTutorialShot = true;
		NextTutorialProjectileRequestTimeSeconds = CurrentTimeSeconds + URLEnemyAttackComponent::ShotWindup;
		Shooter->FindComponentByClass<URLEnemyAttackComponent>()->PrepareShot(URLEnemyAttackComponent::ShotWindup);
		return;
	}
	if (CurrentTimeSeconds < NextTutorialProjectileRequestTimeSeconds) { return; }
	if (Room == 4 && !BlastTurret.IsValid()) { return; }
	bPreparingTutorialShot = false;
	if (Room == 4 ? GameMode.FireTutorialBomb(*BlastTurret.Get()) : GameMode.RequestTutorialProjectile(RequestedBehavior))
	{
		NextTutorialProjectileRequestTimeSeconds = CurrentTimeSeconds + 0.75f;
	}
	else
	{
		NextTutorialProjectileRequestTimeSeconds = CurrentTimeSeconds + 0.25f;
	}
}

bool URLTutorialFlowComponent::HasActiveTutorialProjectile(
	ERLProjectileBehavior ProjectileBehavior, bool bReflected) const
{
	if (!GetWorld())
	{
		return false;
	}

	for (TActorIterator<ARLProjectile> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		const ARLProjectile* Projectile = *Iterator;
		const URLProjectileDefinitionDataAsset* Definition =
			Projectile->GetProjectileDefinition();
		if (Projectile->IsPoolActive() && Projectile->IsReflected() == bReflected && Definition &&
			Definition->Behavior == ProjectileBehavior)
		{
			return true;
		}
	}
	return false;
}

void URLTutorialFlowComponent::AnnounceLesson(FName Row, ERLTutorialStage Stage)
{
	if (!TutorialDialogue)
	{
		TutorialDialogue = LoadObject<UDataTable>(nullptr, TEXT("/Game/ReflectionLab/Audio/VERA/DT_Vera.DT_Vera"));
	}
	// Controls and the objective remain available even with audio disabled.
	const bool bPlayed = URLVeraDialogue::PlayVeraLine(this, TutorialDialogue, Row);
	UE_LOG(LogTemp, Display, TEXT("Tutorial broadcast %s played=%d"), *Row.ToString(), bPlayed);
	BeginLesson(Stage);
	NextTutorialProjectileRequestTimeSeconds = GetWorld()->GetTimeSeconds() + 1.25f;
}

void URLTutorialFlowComponent::ShowTutorialPrompt(
	FName Row,
	const FText& Title,
	const FText& Body,
	ERLTutorialStage StageAfterDismiss)
{
	// Only the legacy single-room map uses modal lesson cards.
	if (Room != INDEX_NONE)
	{
		AnnounceLesson(Row, StageAfterDismiss);
		return;
	}
	if (!TutorialPromptWidget || bTutorialPromptVisible || Controller()->IsPauseMenuVisible())
	{
		return;
	}

	TutorialStageAfterDismiss = StageAfterDismiss;
	bTutorialPromptVisible = true;
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Tutorial prompt shown. Current stage: %d, next stage: %d."),
		static_cast<int32>(TutorialStage),
		static_cast<int32>(TutorialStageAfterDismiss));
	TutorialPromptWidget->SetPrompt(Title, Body);
	TutorialPromptWidget->SetVisibility(ESlateVisibility::Visible);

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(TutorialPromptWidget->TakeWidget());
	InputMode.SetHideCursorDuringCapture(false);
	Controller()->SetInputMode(InputMode);
	Controller()->bShowMouseCursor = true;
	if (!UGameplayStatics::SetGamePaused(this, true))
	{
		UE_LOG(LogTemp, Warning, TEXT("Tutorial prompt could not pause the game."));
	}
}

void URLTutorialFlowComponent::ShowPerfectParryTutorial()
{
	ShowTutorialPrompt(TEXT("TutorialPerfect"),
		LOCTEXT("PerfectParryTitle", "PERFECT PARRY"),
		LOCTEXT(
			"PerfectParryBody",
			"Parry a projectile in the outer ring to perform a perfect parry.\nA perfect parry splits the reflected shot into three projectiles and covers a wider area."),
		ERLTutorialStage::WaitingForPerfectParry);
}

void URLTutorialFlowComponent::DismissTutorialPrompt()
{
	if (!bTutorialPromptVisible || Controller()->IsPauseMenuVisible())
	{
		return;
	}

	bTutorialPromptVisible = false;
	BeginLesson(TutorialStageAfterDismiss);
	UE_LOG(
		LogTemp,
		Display,
		TEXT("Tutorial prompt dismissed. New stage: %d."),
		static_cast<int32>(TutorialStage));
	if (TutorialPromptWidget)
	{
		TutorialPromptWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	UGameplayStatics::SetGamePaused(this, false);

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	Controller()->SetInputMode(InputMode);
	Controller()->bShowMouseCursor = true;
}

void URLTutorialFlowComponent::BeginLesson(ERLTutorialStage Stage)
{
	bPreparingTutorialShot = false;
	TutorialStage = Stage;
	if (TutorialStage == ERLTutorialStage::WaitingForMovement)
	{
		bTutorialMovementObserved = false;
		bTutorialAimObserved = false;
		bTutorialMousePositionValid = false;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForRoll) { bTutorialRollStarted = false; }
	if (TutorialStage == ERLTutorialStage::WaitingForExplosiveResolution) { bTutorialExplosiveParried = false; }
	if (Room == 2 && Stage == ERLTutorialStage::WaitingForAimedReturn)
	{
		const auto* Enemy = GetWorld()->GetAuthGameMode<ARLGameModeBase>()->GetTutorialEnemy();
		AimHitsAtStart = Enemy ? Enemy->GetTutorialAimHits() : 0;
	}
	if (Room == 3 && TutorialStage == ERLTutorialStage::WaitingForRingExplanation)
	{
		OpenRoute();
	}
	if (TutorialStage == ERLTutorialStage::WaitingForCombo)
	{
		TutorialComboBaseline = TutorialBoundPlayer ? TutorialBoundPlayer->GetParryComboCount() : 0;
		if (Room == INDEX_NONE) { QueueTutorialStage(ERLTutorialStage::WaitingForCombo); }
	}
	else if (Room == INDEX_NONE && TutorialStage == ERLTutorialStage::WaitingForRingExplanation)
	{
		QueueTutorialStage(ERLTutorialStage::WaitingForRingExplanation);
	}
	NextTutorialProjectileRequestTimeSeconds = 0.0f;
	if (TutorialStage == ERLTutorialStage::WaitingForShieldBreak || TutorialStage == ERLTutorialStage::Complete)
	{
		if (ARLGameModeBase* GameMode = GetWorld()
			? GetWorld()->GetAuthGameMode<ARLGameModeBase>()
			: nullptr)
		{
			if (TutorialStage == ERLTutorialStage::WaitingForShieldBreak) { GameMode->BeginTutorialShieldPractice(); }
			else { GameMode->CompleteTutorialCombatIntroduction(); }
		}
	}
}

void URLTutorialFlowComponent::HandleTutorialParryComboChanged(
	int32 ComboCount,
	int32 MultiParryCount,
	int32 EnhancementLevel,
	bool bPerfectParry,
	bool bCloseRangeParry)
{
	if (ComboCount > 0 && MultiParryCount == 0) { return; }
	(void)EnhancementLevel;
	if (ComboCount > 0 && TutorialStage == ERLTutorialStage::WaitingForExplosiveResolution &&
		HasActiveTutorialProjectile(ERLProjectileBehavior::Explosive, true))
	{
		bTutorialExplosiveParried = true;
		return;
	}
	if (TutorialStage == ERLTutorialStage::WaitingForCombo && ComboCount == 0)
	{
		TutorialComboBaseline = 0;
	}

	if (ComboCount > 0 &&
		TutorialStage == ERLTutorialStage::WaitingForSuccessfulParry)
	{
		UE_LOG(
			LogTemp,
			Display,
			TEXT("Tutorial advanced from parry success event. Combo: %d."),
			ComboCount);
		QueueTutorialStage(ERLTutorialStage::WaitingForAimExplanation);
		return;
	}
	if (bPerfectParry && TutorialStage == ERLTutorialStage::WaitingForPerfectParry)
	{
		QueueTutorialStage(ERLTutorialStage::WaitingForCloseRangeExplanation);
		return;
	}

	if (bCloseRangeParry && TutorialStage == ERLTutorialStage::WaitingForCloseRangeParry)
	{
		QueueTutorialStage(ERLTutorialStage::WaitingForExplosiveProjectile);
		return;
	}
	if (ComboCount >= TutorialComboBaseline + 2 && TutorialStage == ERLTutorialStage::WaitingForCombo)
	{
		QueueTutorialStage(ERLTutorialStage::WaitingForComboExplanation);
	}
}

void URLTutorialFlowComponent::ShowComboTutorial()
{
	if (GetWorld())
	{
		ShowTutorialPrompt(TEXT("TutorialCombo"),
			LOCTEXT("ComboTitle", "BUILD THE COMBO"),
			LOCTEXT(
				"ComboBody",
				"Your combo continues until you miss a swing.\nReach 3, 5, and 8 consecutive parries to trigger stronger rewards."),
			ERLTutorialStage::WaitingForRingExplanation);
	}
}

void URLTutorialFlowComponent::CreateOrBindTutorialPromptWidget()
{
	if (!Controller()->IsLocalController())
	{
		return;
	}

	if (!TutorialPromptWidget && !TrainingMarker(GetWorld(), TEXT("TrainOut0")))
	{
		TutorialPromptWidget = CreateWidget<URLTutorialPromptWidget>(
			Controller(), URLTutorialPromptWidget::StaticClass());
		if (TutorialPromptWidget)
		{
			TutorialPromptWidget->AddToViewport(100);
			TutorialPromptWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	BindTutorialPlayer(Cast<ARLPlayerCharacter>(Controller()->GetPawn()));
}
URLTutorialFlowComponent::URLTutorialFlowComponent() { PrimaryComponentTick.bCanEverTick = false; }
ARLPlayerController* URLTutorialFlowComponent::Controller() const { return CastChecked<ARLPlayerController>(GetOwner()); }
void URLTutorialFlowComponent::Initialize(bool bEnabled, float NormalDistance, float SpecialDistance)
{
	bTutorialPromptsEnabled = bEnabled;
	TutorialNormalProjectileTriggerDistance = NormalDistance;
	TutorialSpecialProjectileTriggerDistance = SpecialDistance;
	CreateOrBindTutorialPromptWidget();
}
bool URLTutorialFlowComponent::IsRewardChoiceAllowed() const
{
	return !bTutorialPromptsEnabled || (TutorialStage == ERLTutorialStage::WaitingForRewardChoice && !bTutorialPromptVisible);
}
void URLTutorialFlowComponent::ObserveMovement()
{
	if (TutorialStage == ERLTutorialStage::WaitingForMovement) { bTutorialMovementObserved = true; }
}
void URLTutorialFlowComponent::ObserveRoll(bool bStarted)
{
	if (TutorialStage == ERLTutorialStage::WaitingForRoll && bStarted) { bTutorialRollStarted = true; }
}
void URLTutorialFlowComponent::ObserveAimedReturn()
{
	if (TutorialStage == ERLTutorialStage::WaitingForAimedReturn)
	{
		if (Room != 2) { QueueTutorialStage(ERLTutorialStage::WaitingForPerfectExplanation); }
	}
}

void URLTutorialFlowComponent::ObserveAim()
{
	if (TutorialStage != ERLTutorialStage::WaitingForMovement) { return; }
	float MouseX = 0, MouseY = 0;
	if (Controller()->GetMousePosition(MouseX, MouseY))
	{
		const FVector2D MousePosition(MouseX, MouseY);
		bTutorialAimObserved |= bTutorialMousePositionValid && !MousePosition.Equals(TutorialMousePosition, 0.1f);
		TutorialMousePosition = MousePosition;
		bTutorialMousePositionValid = true;
	}
}
void URLTutorialFlowComponent::AbandonPrompt()
{
	bTutorialPromptVisible = false;
	if (TutorialPromptWidget) { TutorialPromptWidget->SetVisibility(ESlateVisibility::Collapsed); }
}
void URLTutorialFlowComponent::RestorePromptInputMode()
{
	if (!bTutorialPromptVisible || !TutorialPromptWidget) { return; }
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(TutorialPromptWidget->TakeWidget());
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Controller()->SetInputMode(InputMode);
	Controller()->DefaultMouseCursor = EMouseCursor::Default;
	Controller()->bShowMouseCursor = true;
}
void URLTutorialFlowComponent::UnbindPlayer()
{
	if (TutorialRing.IsValid())
	{
		TutorialRing->OnPlayerDodged.RemoveDynamic(this, &ThisClass::HandleTutorialRingDodged);
		TutorialRing->BeginFadeOut();
	}
	TutorialRing.Reset();
	if (bTutorialPromptVisible) { DismissTutorialPrompt(); }
	Doors.FinishAll();
	TrainingCamera.Reset();
	BindTutorialPlayer(nullptr);
}
void URLTutorialFlowComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	AbandonPrompt();
	UnbindPlayer();
	if (TutorialPromptWidget) { TutorialPromptWidget->RemoveFromParent(); }
	Super::EndPlay(Reason);
}
#undef LOCTEXT_NAMESPACE
