#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Framework/RLChamberTransitions.h"
#include "RLTutorialFlowComponent.generated.h"
class ARLPlayerController;
class ARLPlayerCharacter;
class ARLExpandingRingAttack;
class URLTutorialPromptWidget;
enum class ERLProjectileBehavior : uint8;
enum class ERLTutorialStage : uint8
{
	WaitingForTutorial,
	WaitingForMovement,
	WaitingForStageDelay,
	WaitingForRollExplanation,
	WaitingForRoll,
	WaitingForNormalProjectile,
	WaitingForSuccessfulParry,
	WaitingForAimExplanation,
	WaitingForAimedReturn,
	WaitingForPerfectExplanation,
	WaitingForPerfectParry,
	WaitingForCloseRangeExplanation,
	WaitingForCloseRangeParry,
	WaitingForExplosiveProjectile,
	WaitingForExplosiveResolution,
	WalkingToRoom,
	WaitingForGuardProjectile,
	WaitingForCombo,
	WaitingForComboExplanation,
	WaitingForRingExplanation,
	WaitingForRingDodge,
	WaitingForFinalCombatExplanation,
	WaitingForShieldBreak,
	WaitingForRewardExplanation,
	WaitingForRewardChoice,
	Complete,
};

UCLASS(ClassGroup=(ReflectionLab))
class REFLECTIONLAB_API URLTutorialFlowComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URLTutorialFlowComponent();
	void Initialize(bool bEnabled, float NormalDistance, float SpecialDistance);
	void UpdateTutorial();
	void DismissTutorialPrompt();
	void UnbindPlayer();
	void AbandonPrompt();
	void RestorePromptInputMode();
	void ObserveMovement();
	void ObserveAim();
	void ObserveAimedReturn();
	bool IsBasicParryLesson() const { return TutorialStage == ERLTutorialStage::WaitingForSuccessfulParry; }
	void ObserveRoll(bool bStarted);
	bool IsPromptVisible() const { return bTutorialPromptVisible; }
	bool IsRewardChoiceAllowed() const;
	FBox2D GetTrainingArea() const { return TrainingArea; }
	FText GetObjectiveText(const class ARLGameModeBase& GameMode) const;
protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	friend class FRLCheckTutorialRoute;
	ARLPlayerController* Controller() const;
	void OpenRoute();
	void EnterRoom(ARLGameModeBase& Mode);
	FRLChamberDoors Doors;
	FRLChamberCamera TrainingCamera;
	FBox2D TrainingArea = FBox2D(ForceInit);
	int32 Room = INDEX_NONE;
	TWeakObjectPtr<AActor> Entry;
	TWeakObjectPtr<class ARLBreakableWall> PracticeTarget;
	uint32 AimHitsAtStart = 0;
	TWeakObjectPtr<class ARLFixedTurret> BlastTurret;
	void CreateOrBindTutorialPromptWidget();
	void QueueTutorialStage(ERLTutorialStage NextStage);
	void UpdateTutorialRingRequest(class ARLGameModeBase& GameMode);

	UFUNCTION()
	void HandleTutorialRingDodged(class ARLPlayerCharacter* PlayerCharacter);
	void BeginLesson(ERLTutorialStage Stage);
	void AnnounceLesson(FName Row, ERLTutorialStage Stage);
	UPROPERTY(Transient) TObjectPtr<class UDataTable> TutorialDialogue;
	void ShowTutorialPrompt(
		FName Row,
		const FText& Title,
		const FText& Body,
		ERLTutorialStage StageAfterDismiss);
	void ShowPerfectParryTutorial();
	void ShowComboTutorial();
	void UpdateTutorialProjectileRequest(class ARLGameModeBase& GameMode);
	bool HasActiveTutorialProjectile(ERLProjectileBehavior ProjectileBehavior, bool bReflected = false) const;
	void BindTutorialPlayer(class ARLPlayerCharacter* PlayerCharacter);

	UFUNCTION()
	void HandleTutorialParryComboChanged(
		int32 ComboCount,
		int32 MultiParryCount,
		int32 EnhancementLevel,
		bool bPerfectParry,
		bool bCloseRangeParry);

	UPROPERTY(Transient) TObjectPtr<URLTutorialPromptWidget> TutorialPromptWidget;
	UPROPERTY(Transient)
	TObjectPtr<class ARLPlayerCharacter> TutorialBoundPlayer;

	bool bTutorialPromptsEnabled = true;

	float TutorialNormalProjectileTriggerDistance = 750.0f;

	float TutorialSpecialProjectileTriggerDistance = 650.0f;

	ERLTutorialStage TutorialStage = ERLTutorialStage::WaitingForTutorial;
	ERLTutorialStage TutorialStageAfterDismiss = ERLTutorialStage::WaitingForTutorial;
	bool bTutorialPromptVisible = false;
	float NextTutorialProjectileRequestTimeSeconds = 0.0f;
	bool bPreparingTutorialShot = false;
	float TutorialPromptReadyTimeSeconds = 0.0f;
	ERLTutorialStage PendingTutorialStage = ERLTutorialStage::WaitingForTutorial;
	bool bTutorialMovementObserved = false;
	bool bTutorialAimObserved = false;
	bool bTutorialMousePositionValid = false;
	FVector2D TutorialMousePosition = FVector2D::ZeroVector;
	bool bTutorialRollStarted = false;
	int32 TutorialComboBaseline = 0;
	bool bTutorialExplosiveParried = false;
	TWeakObjectPtr<ARLExpandingRingAttack> TutorialRing;
	static constexpr float TutorialStageDelaySeconds = 2.0f;
};
