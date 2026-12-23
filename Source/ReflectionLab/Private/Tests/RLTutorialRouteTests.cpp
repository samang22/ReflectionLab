#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Combat/RLBreakableWall.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Editor.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLFixedTurret.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLTutorialFlowComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Player/RLPlayerCharacter.h"
#include "Tests/AutomationEditorCommon.h"

class FRLCheckTutorialRoute : public IAutomationLatentCommand
{
public:
	explicit FRLCheckTutorialRoute(FAutomationTestBase* InTest) : Test(InTest) {}

	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 50.)
		{
			Test->AddError(FString::Printf(TEXT("Tutorial route stalled in stage %d"), LastStage));
			return true;
		}
		UWorld* World = GEditor->PlayWorld;
		auto* Controller = World ? World->GetFirstPlayerController() : nullptr;
		auto* Flow = Controller ? Controller->FindComponentByClass<URLTutorialFlowComponent>() : nullptr;
		if (!Flow || !Flow->TutorialBoundPlayer) { return false; }
		auto* Player = Flow->TutorialBoundPlayer.Get();
		auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
		if (!Mode || !Mode->IsCurrentRoundTutorial()) { return false; }
		if (Flow->IsPromptVisible() || UGameplayStatics::IsGamePaused(World))
		{
			Test->AddError(TEXT("Linear training must not block on a modal prompt or pause."));
			return true;
		}
		auto GetShooter = [World]() -> ARLEnemyCharacter*
		{
			for (TActorIterator<ARLEnemyCharacter> It(World); It; ++It)
			{
				if (It->IsPoolActive()) { return *It; }
			}
			return nullptr;
		};
		const auto Stage = Flow->TutorialStage;
		if (LastStage != int32(Stage))
		{
			LastStage = int32(Stage);
			Test->AddInfo(FString::Printf(TEXT("Room %d, stage %d"), Flow->Room, LastStage));
		}
		// Exercise the actual gates and projectile requests, injecting skill successes.
		switch (Stage)
		{
		case ERLTutorialStage::WaitingForMovement:
			Flow->ObserveMovement();
			Flow->bTutorialAimObserved = true;
			break;
		case ERLTutorialStage::WalkingToRoom:
		{
			if (!Test->TestTrue(TEXT("Entry marker present"), Flow->Entry.IsValid())) { return true; }
			const auto Start = Flow->Entry->GetActorLocation();
			const auto Tag = FName(*FString::Printf(TEXT("TrainIn%d"), Flow->Room));
			TArray<AActor*> Doors;
			UGameplayStatics::GetAllActorsWithTag(World, Tag, Doors);
			if (!Test->TestEqual(TEXT("One entry door"), Doors.Num(), 1)) { return true; }
			Test->TestFalse(TEXT("Open in corridor"), Doors[0]->GetActorEnableCollision());
			Player->SetActorLocation(Start + FVector(220, 0, 0));
			Flow->UpdateTutorial();
			Test->TestFalse(TEXT("No early close"), Doors[0]->GetActorEnableCollision());
			FHitResult Hit;
			Player->SetActorLocation(Start - FVector(20, 0, 0), true, &Hit);
			Test->TestFalse(TEXT("Doorway passage is unobstructed"), Hit.bBlockingHit);
			Flow->UpdateTutorial();
			Test->TestTrue(TEXT("Sealed behind player"), Doors[0]->GetActorEnableCollision());
			break;
		}
		case ERLTutorialStage::WaitingForRoll:
			Flow->ObserveRoll(true);
			break;
		case ERLTutorialStage::WaitingForRingDodge:
			if (Flow->TutorialRing.IsValid()) { Flow->HandleTutorialRingDodged(Player); }
			break;
		case ERLTutorialStage::WaitingForSuccessfulParry:
			Flow->HandleTutorialParryComboChanged(1, 1, 0, false, false);
			break;
		case ERLTutorialStage::WaitingForAimedReturn:
		{
			auto* Enemy = GetShooter();
			if (!Enemy) { return false; }
			if (!bTestedAim)
			{
				Flow->ObserveAimedReturn();
				Flow->UpdateTutorial();
				Test->TestTrue(TEXT("Miss does not unlock door"), Flow->TutorialStage == Stage);
				bTestedAim = true;
			}
			for (TActorIterator<ARLProjectile> It(World); It; ++It)
			{
				if (!It->IsPoolActive() || It->IsReflected() || It->GetOwner() != Enemy) { continue; }
				const FVector Delta = Enemy->GetActorLocation() - It->GetActorLocation();
				if (Delta.Size2D() < 350.f) { continue; }
				Test->TestFalse(TEXT("Fresh shot has no prior aim"), It->WasAimedReturn());
				if (!It->Reflect(Player, Player, Delta.GetSafeNormal2D(), {})) { continue; }
				if (bSentNormal) { It->MarkAimedReturn(); bSentAimed = true; }
				bSentNormal = true;
				break;
			}
			break;
		}
		case ERLTutorialStage::WaitingForCombo:
			Test->TestTrue(TEXT("Requires aimed return"), bSentAimed);
			Flow->HandleTutorialParryComboChanged(2, 1, 0, false, false);
			break;
		case ERLTutorialStage::WaitingForExplosiveResolution:
			if (!Test->TestTrue(TEXT("Exit wall present"), Flow->PracticeTarget.IsValid())) { return true; }
			for (TActorIterator<ARLProjectile> It(World); It; ++It)
			{
				if (!It->IsPoolActive() || !It->IsExplosive() || It->IsReflected()) { continue; }
				Test->TestTrue(TEXT("Turret fired the bomb"), It->GetOwner() == Flow->BlastTurret.Get() && Flow->BlastTurret.IsValid());
				Test->TestTrue(TEXT("No shooter during blast lesson"), GetShooter() && GetShooter()->IsHidden());
				if (FVector::Dist2D(It->GetActorLocation(), Flow->PracticeTarget->GetActorLocation()) < 600.f) { continue; }
				Test->TestTrue(TEXT("Tutorial bomb travels at 400 cm/s"), FMath::IsNearlyEqual(It->GetTravelSpeed(), 400.f, 0.1f));
				Flow->PracticeTarget->HitByNormalProjectile(Player->GetActorLocation());
				Test->TestTrue(TEXT("Normal shot cannot open wall"), Flow->PracticeTarget->GetRemainingHealth() > 0);
				const FVector Aim = Flow->PracticeTarget->GetActorLocation() - It->GetActorLocation();
				It->Reflect(Player, Player, Aim.GetSafeNormal2D(), {});
				break;
			}
			break;
		case ERLTutorialStage::WaitingForShieldBreak:
			Test->TestFalse(TEXT("Shooter restored"), GetShooter() && GetShooter()->IsHidden());
			Test->TestEqual(TEXT("Reached the final room"), Flow->Room, 5);
			Test->TestTrue(TEXT("Final shield active"), Mode->IsTutorialEnemyShieldActive());
			for (TActorIterator<ARLEnemyCharacter> It(World); It; ++It)
			{
				if (!It->IsPoolActive()) { continue; }
				auto* Shot = World->GetSubsystem<URLProjectilePoolSubsystem>()->AcquireProjectile(
					ARLProjectile::StaticClass(), FTransform(Player->GetActorLocation()), *It, *It);
				if (!Test->TestNotNull(TEXT("Training projectile"), Shot)) { return true; }
				Shot->Reflect(Player, Player, -FVector::ForwardVector, {});
				It->TakeDamage(1.f, FDamageEvent(), Controller, Shot);
				Test->TestFalse(TEXT("Reflected shot removes shield"), Mode->IsTutorialEnemyShieldActive());
				break;
			}
			break;
		case ERLTutorialStage::Complete:
			if (Mode->GetRemainingEnemyCount() == 2) { bSawPair = true; }
			for (TActorIterator<ARLEnemyCharacter> It(World); It; ++It)
			{
				if (!It->IsPoolActive()) { continue; }
				if (bSawPair) { It->ReturnToPool(); }
				else { It->TakeBatHit(999.f, Player); }
			}
			break;
		case ERLTutorialStage::WaitingForRewardChoice:
			Test->TestTrue(TEXT("Two enemies after the bat lesson"), bSawPair);
			Test->TestTrue(TEXT("End at reward selection"), Mode->IsChoosingReward());
			return true;
		default: break;
		}
		return false;
	}
private:
	FAutomationTestBase* Test;
	double Started = FPlatformTime::Seconds();
	int32 LastStage = -1;
	bool bSawPair = false;
	bool bTestedAim = false;
	bool bSentNormal = false;
	bool bSentAimed = false;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLTrainingRouteTest, "RLEditor.TutorialRoute",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLTrainingRouteTest::RunTest(const FString&)
{
	if (!FApp::IsUnattended() || GEditor->PlayWorld)
	{
		AddWarning(TEXT("Run the route test in an isolated unattended editor."));
		return true;
	}
	if (GEditor->GetEditorWorldContext().World()->GetName() != TEXT("T00_Orientation"))
	{
		AddError(TEXT("Launch the test editor with /Game/ReflectionLab/Maps/Campaign/T00_Orientation"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRLCheckTutorialRoute(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
