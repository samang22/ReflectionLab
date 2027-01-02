// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RLPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class UTextRenderComponent;
class URLParryComboWidget;
class URLPlayerHealthWidget;
class URLRunStatusWidget;
class URLBossHealthWidget;
class URLTutorialFlowComponent;
class URLPauseMenuWidget;
class URLOffscreenEnemyWidget;
class ARLGameModeBase;

UCLASS()
class REFLECTIONLAB_API ARLPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ARLPlayerController();
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual EMouseCursor::Type GetMouseCursor() const override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	void DismissTutorialPrompt();
	void SetGameplayHUDVisible(bool bVisible, bool bKeepHealthVisible = false);
	FVector PlaceCombatMarker(const FVector& Anchor, const UTextRenderComponent& Marker, bool bPinWarning = false) const;
	void TogglePauseMenu();
	void TogglePlayerInvincibility();
	void ResumeFromPauseMenu();
	void RestartFromPauseMenu();
	void ReturnToMainMenuFromPauseMenu();
	bool IsTutorialRewardChoiceAllowed() const;
	FText GetTutorialObjectiveText(const ARLGameModeBase& GameMode) const;
	bool IsPauseMenuVisible() const { return bPauseMenuVisible; }
	bool IsGameplayInputAllowed() const;
	void NotifyRollStarted();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void SetupInputComponent() override;

private:
	TSharedPtr<class SRLCombatCursor> CombatCursor;
	TSharedPtr<SWidget> PreviousCrosshair;
	bool IsCombatView() const;
#if WITH_EDITOR
	friend class FRLPIETools;
	TSharedPtr<class FRLPIETools> PIETools;
	void InstallPIETools();
	void RemovePIETools();
#endif
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	friend struct FRLLabTuning;
	friend class SRLLabPanel;
	TSharedPtr<FRLLabTuning> LabTuning;
	TSharedPtr<SWidget> LabPanel;
	void ToggleLab();
	void CloseLab();
#endif
	void OpenPauseMenu();
	void RestoreModalInputMode();
	bool PreparePauseMenuTravel();
	void MoveForward();
	void MoveBackward();
	void MoveLeft();
	void MoveRight();
	void Move(const FVector2D& Direction);
	void ActivateParry();
	void ReleaseParry();
	void ActivateRoll();
	void UpdateAimRotation();
	void RestoreGameplayInputMode();
	void UpdateCursorSpeed();
	void AdjustCameraDistance(FKey Key);
	void SaveCameraDistance();
	FTimerHandle CameraSaveTimer;
	TOptional<FVector2D> PreviousCursor;
	FVector2D CursorRemainder = FVector2D::ZeroVector;
	void CreateOrBindParryComboWidget();
	void CreateOrBindPlayerHealthWidget();
	void CreateOrBindRunStatusWidget();
	void CreateOffscreenEnemyWidget();

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveForwardAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveBackwardAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveLeftAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveRightAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ReflectAction;

	UPROPERTY(Transient)
	TObjectPtr<URLParryComboWidget> ParryComboWidget;

	UPROPERTY(Transient)
	TObjectPtr<URLPlayerHealthWidget> PlayerHealthWidget;

	UPROPERTY(Transient)
	TObjectPtr<URLRunStatusWidget> RunStatusWidget;
	UPROPERTY(Transient)
	TObjectPtr<URLBossHealthWidget> BossHealthWidget;

	UPROPERTY(Transient)
	TObjectPtr<URLPauseMenuWidget> PauseMenuWidget;

	bool bPauseMenuVisible = false;

	UPROPERTY(Transient)
	TObjectPtr<URLOffscreenEnemyWidget> OffscreenEnemyWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI|Enemy Indicators")
	TSubclassOf<URLOffscreenEnemyWidget> OffscreenEnemyWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	bool bTutorialPromptsEnabled = true;

	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "100.0"))
	float TutorialNormalProjectileTriggerDistance = 750.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "100.0"))
	float TutorialSpecialProjectileTriggerDistance = 650.0f;

	UPROPERTY(VisibleAnywhere, Category = "Tutorial")
	TObjectPtr<URLTutorialFlowComponent> TutorialFlow;
};
