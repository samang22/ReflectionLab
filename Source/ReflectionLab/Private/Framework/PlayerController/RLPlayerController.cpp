// Fill out your copyright notice in the Description page of Project Settings.

#include "Framework/PlayerController/RLPlayerController.h"
#include "Framework/RLPlaytest.h"
#include "Framework/RLGameInstance.h"
#include "Framework/RLUserOptions.h"
#include "TimerManager.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Framework/PlayerController/RLLabTuning.h"
#include "Framework/RLTutorialFlowComponent.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "UI/SRLCombatCursor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "GameFramework/Pawn.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLParryComponent.h"
#include "SceneView.h"
#include "UI/RLParryComboWidget.h"
#include "UI/RLPlayerHealthWidget.h"
#include "UI/RLRunStatusWidget.h"
#include "UI/RLBossHealthWidget.h"
#include "UI/RLOffscreenEnemyWidget.h"
#include "UI/RLTutorialPromptWidget.h"
#include "UI/RLPauseMenuWidget.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace
{
	FVector2D PinCombatWarning(const FVector2D& Target, const FVector2D& HalfSize, const FVector2D& ViewSize)
	{
		// Leave the outside strip for the ordinary off-screen arrow.
		const FVector2D Mid = ViewSize * .5;
		const FVector2D Limit = Mid - HalfSize - FVector2D(1., 1.) * (ViewSize.Y * .075);
		const FVector2D Direction = Target - Mid;
		if (Limit.GetMin() <= 0.) { return Mid; }
		return Mid + Direction / FMath::Max(1., (Direction.GetAbs() / Limit).GetMax());
	}

	FVector2D AvoidHudCard(FVector2D Center, const FVector2D& HalfSize, const FBox2D& Card,
		const FVector2D& ViewSize)
	{
		const double Gap = FMath::Max(6., ViewSize.Y * .014);
		if (!Card.ExpandBy(Gap).Intersect(FBox2D(Center - HalfSize, Center + HalfSize)))
		{
			return Center;
		}

		// Keep the full warning visible when the enemy is also against a screen edge.
		const double Inset = FMath::Min(HalfSize.X + Gap, ViewSize.X * .5);
		Center.X = FMath::Clamp(Center.X, Inset, ViewSize.X - Inset);
		Center.Y = FMath::Max(HalfSize.Y, Card.Min.Y - Gap - HalfSize.Y);
		return Center;
	}
}

FVector ARLPlayerController::PlaceCombatMarker(const FVector& Anchor, const UTextRenderComponent& Marker, bool bPinWarning) const
{
	const auto* Local = GetLocalPlayer();
	FViewport* Viewport = Local && Local->ViewportClient ? Local->ViewportClient->Viewport : nullptr;
	FSceneViewProjectionData View;
	if (!Viewport || !Local->GetProjectionData(Viewport, View)) { return Anchor; }

	const FGeometry Host = UWidgetLayoutLibrary::GetViewportWidgetGeometry(this);
	const FVector2D ViewSize(Viewport->GetSizeXY());
	if (Host.GetLocalSize().GetMin() <= 0. || ViewSize.GetMin() <= 0.) { return Anchor; }
	const FMatrix Projection = View.ComputeViewProjectionMatrix();
	const FIntRect& Rect = View.GetConstrainedViewRect();
	FVector2D Center, Corner;
	if (!FSceneView::ProjectWorldToScreen(Anchor, Rect, Projection, Center) ||
		(!bPinWarning && !FBox2D(FVector2D::ZeroVector, ViewSize).IsInside(Center))) { return Anchor; }

	// The pair uses centered, camera-facing text. Project its actual size at the current zoom.
	const FVector Half = Marker.GetTextLocalSize() * .5;
	const FVector Side = Marker.GetRightVector() * Half.Y;
	const FVector Top = Marker.GetUpVector() * Half.Z;
	if (!FSceneView::ProjectWorldToScreen(Anchor + Side + Top, Rect, Projection, Corner)) { return Anchor; }
	const FVector2D Delta = Corner - Center;
	if (Delta.GetAbs().GetMin() < UE_KINDA_SMALL_NUMBER) { return Anchor; }

	FVector2D Position = Center;
	if (bPinWarning)
	{
		const FVector2D HalfSize = Delta.GetAbs();
		const FBox2D Safe(HalfSize, ViewSize - HalfSize);
		FVector2D Target;
		if (!Safe.IsInside(Center) && Marker.GetOwner() &&
			FSceneView::ProjectWorldToScreen(Marker.GetOwner()->GetActorLocation(), Rect, Projection, Target))
		{
			Position = PinCombatWarning(Target, HalfSize, ViewSize);
		}
	}
	auto Avoid = [&](const auto* Hud)
	{
		if (!Hud || !Hud->IsInViewport() || !Hud->IsVisible() || !Hud->GetHudCard()) { return; }
		const FGeometry& Card = Hud->GetHudCard()->GetCachedGeometry();
		if (Card.GetLocalSize().GetMin() <= 0.) { return; }
		const FVector2D Scale = ViewSize / Host.GetLocalSize();
		const FVector2D Min = Host.AbsoluteToLocal(Card.LocalToAbsolute(FVector2D::ZeroVector)) * Scale;
		const FVector2D Max = Host.AbsoluteToLocal(Card.LocalToAbsolute(Card.GetLocalSize())) * Scale;
		Position = AvoidHudCard(Position, Delta.GetAbs(), FBox2D(Min, Max), ViewSize);
	};
	Avoid(PlayerHealthWidget.Get());
	Avoid(ParryComboWidget.Get());
	const FVector2D Offset = (Position - Center) / Delta;
	return Anchor + Side * Offset.X + Top * Offset.Y;
}

ARLPlayerController::ARLPlayerController()
{
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Crosshairs;
	TutorialFlow = CreateDefaultSubobject<URLTutorialFlowComponent>(TEXT("TutorialFlow"));
	OffscreenEnemyWidgetClass = URLOffscreenEnemyWidget::StaticClass();

	static ConstructorHelpers::FObjectFinder<UInputMappingContext> MappingContextFinder(
		TEXT("/Game/ReflectionLab/Input/IMC_Player.IMC_Player"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveForwardActionFinder(
		TEXT("/Game/ReflectionLab/Input/Actions/IA_MoveForward.IA_MoveForward"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveBackwardActionFinder(
		TEXT("/Game/ReflectionLab/Input/Actions/IA_MoveBackward.IA_MoveBackward"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveLeftActionFinder(
		TEXT("/Game/ReflectionLab/Input/Actions/IA_MoveLeft.IA_MoveLeft"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveRightActionFinder(
		TEXT("/Game/ReflectionLab/Input/Actions/IA_MoveRight.IA_MoveRight"));
	static ConstructorHelpers::FObjectFinder<UInputAction> ReflectActionFinder(
		TEXT("/Game/ReflectionLab/Input/Actions/IA_Reflect.IA_Reflect"));

	DefaultMappingContext = MappingContextFinder.Object;
	MoveForwardAction = MoveForwardActionFinder.Object;
	MoveBackwardAction = MoveBackwardActionFinder.Object;
	MoveLeftAction = MoveLeftActionFinder.Object;
	MoveRightAction = MoveRightActionFinder.Object;
	ReflectAction = ReflectActionFinder.Object;
}

bool ARLPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (!bPauseMenuVisible && (Params.Key.IsMouseButton() || !Params.Key.IsAnalog()))
	{
		const FKey Action = FRLUserOptions::Get(this).Translate(Params.Key);
		if (!Action.IsValid()) { return true; }
		if (Action != Params.Key)
		{
			auto Mapped = Params;
			Mapped.Key = Action;
			return Super::InputKey(Mapped);
		}
	}
	return Super::InputKey(Params);
}

void ARLPlayerController::AdjustCameraDistance(FKey Key)
{
	if (!IsLocalController() || !GetPawn() || !IsCombatView()) { return; }
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	if (LabPanel) { return; }
#endif
	auto* Game = GetGameInstance<URLGameInstance>();
	if (Game && Game->Options.AdjustCameraDistance(Key))
	{
		// Commit a scroll burst once, without delaying the camera response.
		GetWorldTimerManager().SetTimer(CameraSaveTimer, this, &ThisClass::SaveCameraDistance, .5f, false);
	}
}

void ARLPlayerController::SaveCameraDistance()
{
	if (auto* Game = GetGameInstance<URLGameInstance>()) { Game->Options.Save(); }
}

void ARLPlayerController::UpdateCursorSpeed()
{
	const auto* Subject = Cast<ARLPlayerCharacter>(GetPawn());
	const auto& Options = FRLUserOptions::Get(this);
	const float Gain = Options.Sensitivity * (Subject && Subject->GetParryComponent()->GetAimPath().Num() >= 2 ? Options.AimSensitivity : 1.f);
	auto* View = GetWorld()->GetGameViewport();
	FVector2D Cursor;
	if (!Subject || !View || !View->Viewport || !View->Viewport->HasFocus() ||
		GetMouseCursor() != EMouseCursor::Crosshairs || !GetMousePosition(Cursor.X, Cursor.Y))
	{
		PreviousCursor.Reset();
		CursorRemainder = FVector2D::ZeroVector;
		return;
	}
	if (PreviousCursor && !FMath::IsNearlyEqual(Gain, 1.f))
	{
		const auto Bounds = View->Viewport->GetSizeXY();
		const FVector2D Target = *PreviousCursor + (Cursor - *PreviousCursor) * Gain + CursorRemainder;
		const FVector2D Clamped(FMath::Clamp(Target.X,0.,double(Bounds.X-1)), FMath::Clamp(Target.Y,0.,double(Bounds.Y-1)));
		const FIntPoint Pixel = Clamped.IntPoint();
		CursorRemainder = Clamped - FVector2D(Pixel);
		if (Cursor != FVector2D(Pixel))
		{
			SetMouseLocation(Pixel.X, Pixel.Y);
			Cursor = FVector2D(Pixel);
		}
	}
	else { CursorRemainder = FVector2D::ZeroVector; }
	PreviousCursor = Cursor;
}

void ARLPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateCursorSpeed();

	if (CombatCursor) { CombatCursor->Update(Cast<ARLPlayerCharacter>(GetPawn()), IsCombatView()); }
	if (bPauseMenuVisible) { return; }
	UpdateAimRotation();
	TutorialFlow->UpdateTutorial();
}

void ARLPlayerController::BeginPlay()
{
	Super::BeginPlay();
#if WITH_EDITOR && !UE_BUILD_SHIPPING
	if (IsLocalController() && GetWorld()->WorldType == EWorldType::PIE) { InstallPIETools(); }
#endif

	if (!IsLocalController())
	{
		return;
	}
	RestoreGameplayInputMode();

	if (auto* Viewport = GetWorld()->GetGameViewport())
	{
		PreviousCrosshair = Viewport->GetSoftwareCursorWidget(EMouseCursor::Crosshairs);
		CombatCursor = SNew(SRLCombatCursor);
		Viewport->SetSoftwareCursorWidget(EMouseCursor::Crosshairs, CombatCursor);
		CombatCursor->Update(Cast<ARLPlayerCharacter>(GetPawn()), IsCombatView());
	}

	if (DefaultMappingContext)
	{
		if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem =
				ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
			{
				InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}

	CreateOrBindParryComboWidget();
	CreateOrBindPlayerHealthWidget();
	CreateOrBindRunStatusWidget();
	TutorialFlow->Initialize(bTutorialPromptsEnabled, TutorialNormalProjectileTriggerDistance, TutorialSpecialProjectileTriggerDistance);
	CreateOffscreenEnemyWidget();
}

void ARLPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	RestoreGameplayInputMode();
	CreateOrBindParryComboWidget();
	CreateOrBindPlayerHealthWidget();
	CreateOrBindRunStatusWidget();
	TutorialFlow->Initialize(bTutorialPromptsEnabled, TutorialNormalProjectileTriggerDistance, TutorialSpecialProjectileTriggerDistance);
	CreateOffscreenEnemyWidget();
}

void ARLPlayerController::CreateOffscreenEnemyWidget()
{
	if (IsLocalController() && !OffscreenEnemyWidget)
	{
		OffscreenEnemyWidget = CreateWidget<URLOffscreenEnemyWidget>(
			this, OffscreenEnemyWidgetClass
				? OffscreenEnemyWidgetClass.Get() : URLOffscreenEnemyWidget::StaticClass());
		if (OffscreenEnemyWidget)
		{
			OffscreenEnemyWidget->AddToViewport(5);
		}
	}
}

void ARLPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorldTimerManager().TimerExists(CameraSaveTimer))
	{
		GetWorldTimerManager().ClearTimer(CameraSaveTimer);
		SaveCameraDistance();
	}
	if (CombatCursor)
	{
		auto* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
		if (Viewport && Viewport->GetSoftwareCursorWidget(EMouseCursor::Crosshairs) == CombatCursor)
		{
			Viewport->SetSoftwareCursorWidget(EMouseCursor::Crosshairs, PreviousCrosshair);
		}
		CombatCursor->Update(nullptr, false);
		CombatCursor.Reset();
		PreviousCrosshair.Reset();
	}
	if (PauseMenuWidget) { PauseMenuWidget->RemoveFromParent(); }
	bPauseMenuVisible = false;
#if WITH_EDITOR && !UE_BUILD_SHIPPING
	RemovePIETools();
#endif
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	CloseLab();
	LabTuning.Reset();
#endif
	Super::EndPlay(EndPlayReason);
}

void ARLPlayerController::TogglePauseMenu()
{
	if (!IsLocalController()) { return; }
	if (bPauseMenuVisible)
	{
		if (PauseMenuWidget && PauseMenuWidget->IsConfirming())
		{
			PauseMenuWidget->CancelConfirmation();
		}
		else { ResumeFromPauseMenu(); }
	}
	else { OpenPauseMenu(); }
}

void ARLPlayerController::OpenPauseMenu()
{
	ARLGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARLGameModeBase>() : nullptr;
	if (!GameMode || bPauseMenuVisible) { return; }
	// Do not take ownership of pauses from another system. Tutorial prompts are
	// our own modal UI and remain paused when this overlay is dismissed.
	if (UGameplayStatics::IsGamePaused(this) && !TutorialFlow->IsPromptVisible()) { return; }
	if (!PauseMenuWidget)
	{
		PauseMenuWidget = CreateWidget<URLPauseMenuWidget>(this, URLPauseMenuWidget::StaticClass());
	}
	if (!PauseMenuWidget) { return; }
	if (!UGameplayStatics::IsGamePaused(this) && !UGameplayStatics::SetGamePaused(this, true))
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not pause the game."));
		return;
	}
	ReleaseParry();
	PreviousCursor.Reset();
	bPauseMenuVisible = true;
	if (!PauseMenuWidget->IsInViewport()) { PauseMenuWidget->AddToViewport(200); }
	PauseMenuWidget->ShowMenu(GameMode->CanReturnToMainMenu());
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(PauseMenuWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	DefaultMouseCursor = EMouseCursor::Default;
	bShowMouseCursor = true;
}

void ARLPlayerController::ResumeFromPauseMenu()
{
	if (!bPauseMenuVisible) { return; }
	if (!TutorialFlow->IsPromptVisible() && !UGameplayStatics::SetGamePaused(this, false))
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not resume the game."));
		return;
	}
	bPauseMenuVisible = false;
	if (PauseMenuWidget) { PauseMenuWidget->RemoveFromParent(); }
	RestoreModalInputMode();
}

void ARLPlayerController::RestoreModalInputMode()
{
	if (TutorialFlow->IsPromptVisible()) { TutorialFlow->RestorePromptInputMode(); }
	else { RestoreGameplayInputMode(); }
}

bool ARLPlayerController::PreparePauseMenuTravel()
{
	if (!bPauseMenuVisible || !UGameplayStatics::SetGamePaused(this, false)) { return false; }
	bPauseMenuVisible = false;
	if (PauseMenuWidget) { PauseMenuWidget->RemoveFromParent(); }
	// Travel abandons the lesson; do not advance its stage or fire completion.
	TutorialFlow->AbandonPrompt();
	RestoreGameplayInputMode();
	return true;
}

void ARLPlayerController::RestartFromPauseMenu()
{
	ARLGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARLGameModeBase>() : nullptr;
	if (GameMode && PreparePauseMenuTravel()) { GameMode->RestartRun(); }
}

void ARLPlayerController::ReturnToMainMenuFromPauseMenu()
{
	ARLGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARLGameModeBase>() : nullptr;
	if (GameMode && GameMode->CanReturnToMainMenu() && PreparePauseMenuTravel())
	{
		GameMode->ReturnToMainMenu();
	}
}

void ARLPlayerController::RestoreGameplayInputMode()
{
	if (!IsLocalController())
	{
		return;
	}

	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	DefaultMouseCursor = EMouseCursor::Crosshairs;
	bShowMouseCursor = true;
	UE_LOG(LogTemp, Display, TEXT("Gameplay input mode restored for RLPlayerController."));
}

void ARLPlayerController::CreateOrBindRunStatusWidget()
{
	if (!BossHealthWidget)
	{
		BossHealthWidget = CreateWidget<URLBossHealthWidget>(this, URLBossHealthWidget::StaticClass());
		if (BossHealthWidget) { BossHealthWidget->AddToViewport(11); }
	}
	if (!IsLocalController())
	{
		return;
	}

	if (!RunStatusWidget)
	{
		RunStatusWidget = CreateWidget<URLRunStatusWidget>(
			this,
			URLRunStatusWidget::StaticClass());
		if (RunStatusWidget)
		{
			RunStatusWidget->AddToViewport(10);
		}
	}

	if (RunStatusWidget)
	{
		ARLGameModeBase* GameMode = GetWorld()
			? GetWorld()->GetAuthGameMode<ARLGameModeBase>()
			: nullptr;
		RunStatusWidget->BindToGameMode(GameMode);
	}
}

void ARLPlayerController::OnUnPossess()
{
	if (bPauseMenuVisible) { ResumeFromPauseMenu(); }
	TutorialFlow->UnbindPlayer();
	if (ParryComboWidget)
	{
		ParryComboWidget->BindToPlayer(nullptr);
	}
	if (PlayerHealthWidget)
	{
		PlayerHealthWidget->BindToPlayer(nullptr);
	}
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	CloseLab();
	if (LabTuning)
	{
		LabTuning->ClearShot();
		if (auto* Hero = Cast<ARLPlayerCharacter>(GetPawn()); Hero && !Hero->IsActorBeingDestroyed() && LabTuning->HasAppliedTo(Hero))
		{
			LabTuning->Reset();
			LabTuning->Apply(*Hero);
		}
		LabTuning.Reset();
	}
#endif
	Super::OnUnPossess();
}

void ARLPlayerController::SetGameplayHUDVisible(bool bVisible, bool bKeepHealthVisible)
{
	const ESlateVisibility Visibility = bVisible
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed;
	if (ParryComboWidget)
	{
		const ARLGameModeBase* GameMode = GetWorld()
			? GetWorld()->GetAuthGameMode<ARLGameModeBase>() : nullptr;
		const bool bShowCombo = bVisible && GameMode &&
			GameMode->GetRunState() == ERLRunState::PlayingRound && ParryComboWidget->IsFeedbackActive();
		ParryComboWidget->SetVisibility(bShowCombo
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (PlayerHealthWidget)
	{
		PlayerHealthWidget->SetVisibility(bKeepHealthVisible ? ESlateVisibility::HitTestInvisible : Visibility);
	}
	if (OffscreenEnemyWidget)
	{
		OffscreenEnemyWidget->SetVisibility(Visibility);
	}
}

void ARLPlayerController::CreateOrBindPlayerHealthWidget()
{
	if (!IsLocalController())
	{
		return;
	}

	if (!PlayerHealthWidget)
	{
		PlayerHealthWidget = CreateWidget<URLPlayerHealthWidget>(
			this,
			URLPlayerHealthWidget::StaticClass());
		if (PlayerHealthWidget)
		{
			PlayerHealthWidget->AddToViewport(15);
		}
	}

	if (PlayerHealthWidget)
	{
		PlayerHealthWidget->BindToPlayer(Cast<ARLPlayerCharacter>(GetPawn()));
	}
}

void ARLPlayerController::CreateOrBindParryComboWidget()
{
	if (!IsLocalController())
	{
		return;
	}

	if (!ParryComboWidget)
	{
		ParryComboWidget = CreateWidget<URLParryComboWidget>(
			this,
			URLParryComboWidget::StaticClass());
		if (ParryComboWidget)
		{
			ParryComboWidget->AddToViewport(20);
		}
	}

	if (ParryComboWidget)
	{
		ParryComboWidget->BindToPlayer(Cast<ARLPlayerCharacter>(GetPawn()));
	}
}

void ARLPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent) { return; }
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	InputComponent->BindKey(EKeys::F2, IE_Pressed, this, &ThisClass::ToggleLab);
#endif
	FInputKeyBinding& PauseBinding = InputComponent->BindKey(
		EKeys::Escape, IE_Pressed, this, &ThisClass::TogglePauseMenu);
	PauseBinding.bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ThisClass::ActivateRoll);
	for (const FKey& Key : {EKeys::MouseScrollUp, EKeys::MouseScrollDown, EKeys::MiddleMouseButton})
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &ThisClass::AdjustCameraDistance);
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EnhancedInputComponent)
	{
		UE_LOG(LogTemp, Error, TEXT("RLPlayerController requires an EnhancedInputComponent."));
		return;
	}

	if (MoveForwardAction)
	{
		EnhancedInputComponent->BindAction(
			MoveForwardAction, ETriggerEvent::Triggered, this, &ARLPlayerController::MoveForward);
	}

	if (MoveBackwardAction)
	{
		EnhancedInputComponent->BindAction(
			MoveBackwardAction, ETriggerEvent::Triggered, this, &ARLPlayerController::MoveBackward);
	}

	if (MoveLeftAction)
	{
		EnhancedInputComponent->BindAction(
			MoveLeftAction, ETriggerEvent::Triggered, this, &ARLPlayerController::MoveLeft);
	}

	if (MoveRightAction)
	{
		EnhancedInputComponent->BindAction(
			MoveRightAction, ETriggerEvent::Triggered, this, &ARLPlayerController::MoveRight);
	}

	if (ReflectAction)
	{
		EnhancedInputComponent->BindAction(
			ReflectAction,
			ETriggerEvent::Started,
			this,
			&ThisClass::ActivateParry);
		EnhancedInputComponent->BindAction(ReflectAction, ETriggerEvent::Completed, this, &ThisClass::ReleaseParry);
		EnhancedInputComponent->BindAction(ReflectAction, ETriggerEvent::Canceled, this, &ThisClass::ReleaseParry);
	}
}

void ARLPlayerController::TogglePlayerInvincibility()
{
#if WITH_EDITOR
	if (!GetWorld() || GetWorld()->WorldType != EWorldType::PIE || !IsGameplayInputAllowed()) { return; }
	if (ARLPlayerCharacter* PlayerCharacter = Cast<ARLPlayerCharacter>(GetPawn()); PlayerCharacter && !PlayerCharacter->IsDead())
	{
		FRLPlaytest::Event(this, TEXT("debug_invincible"));
		PlayerCharacter->ToggleInvincibility();
		UE_LOG(LogTemp, Display, TEXT("Player invincibility: %s"),
			PlayerCharacter->IsInvincibilityEnabled() ? TEXT("ON") : TEXT("OFF"));
	}
#endif
}

void ARLPlayerController::MoveForward()
{
	Move(FVector2D(0.0, 1.0));
}

void ARLPlayerController::MoveBackward()
{
	Move(FVector2D(0.0, -1.0));
}

void ARLPlayerController::MoveLeft()
{
	Move(FVector2D(-1.0, 0.0));
}

void ARLPlayerController::MoveRight()
{
	Move(FVector2D(1.0, 0.0));
}

void ARLPlayerController::Move(const FVector2D& Direction)
{
	if (!IsGameplayInputAllowed())
	{
		return;
	}

	APawn* ControlledPawn = GetPawn();
	if (const ARLPlayerCharacter* RollingCharacter = Cast<ARLPlayerCharacter>(ControlledPawn); RollingCharacter && RollingCharacter->IsRolling())
	{
		return;
	}
	if (!ControlledPawn)
	{
		return;
	}

	const FRotator ViewRotation = PlayerCameraManager
		? PlayerCameraManager->GetCameraRotation()
		: GetControlRotation();
	const FRotator YawRotation(0.0, ViewRotation.Yaw, 0.0);

	const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	ControlledPawn->AddMovementInput(ForwardDirection, Direction.Y);
	ControlledPawn->AddMovementInput(RightDirection, Direction.X);
	TutorialFlow->ObserveMovement();
}

void ARLPlayerController::ActivateRoll()
{
	if (!IsGameplayInputAllowed())
	{
		return;
	}
	if (ARLPlayerCharacter* RollingCharacter = Cast<ARLPlayerCharacter>(GetPawn()))
	{
		// Read held keys directly: movement input may already have been consumed
		// this frame, and the last input vector can remain after releasing a key.
		const float ForwardInput = (IsInputKeyDown(EKeys::W) ? 1.0f : 0.0f) -
			(IsInputKeyDown(EKeys::S) ? 1.0f : 0.0f);
		const float RightInput = (IsInputKeyDown(EKeys::D) ? 1.0f : 0.0f) -
			(IsInputKeyDown(EKeys::A) ? 1.0f : 0.0f);
		const FRotator ViewRotation = PlayerCameraManager
			? PlayerCameraManager->GetCameraRotation() : GetControlRotation();
		const FRotator YawRotation(0.0, ViewRotation.Yaw, 0.0);
		const FVector RollDirection = (FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X) * ForwardInput +
			FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y) * RightInput).GetSafeNormal2D();
		RollingCharacter->StartRoll(RollDirection.IsNearlyZero()
			? RollingCharacter->GetActorForwardVector() : RollDirection);
	}
}

void ARLPlayerController::NotifyRollStarted()
{
	TutorialFlow->ObserveRoll(true);
}

void ARLPlayerController::ActivateParry()
{
	if (!IsGameplayInputAllowed())
	{
		return;
	}

	if (ARLPlayerCharacter* PlayerCharacter = Cast<ARLPlayerCharacter>(GetPawn()))
	{
		PlayerCharacter->PressParryInput(!TutorialFlow->IsBasicParryLesson());
	}
}

void ARLPlayerController::ReleaseParry()
{
	if (auto* CharacterOwner = Cast<ARLPlayerCharacter>(GetPawn()))
	{
		if (CharacterOwner->ReleaseParryInput()) { TutorialFlow->ObserveAimedReturn(); }
	}
}

void ARLPlayerController::UpdateAimRotation()
{
	if (const ARLPlayerCharacter* RollingCharacter = Cast<ARLPlayerCharacter>(GetPawn()); RollingCharacter && RollingCharacter->IsRolling())
	{
		return;
	}
	APawn* ControlledPawn = GetPawn();
	if (!IsLocalController() || !ControlledPawn || !IsGameplayInputAllowed())
	{
		return;
	}

	FVector MouseWorldOrigin;
	FVector MouseWorldDirection;
	if (!DeprojectMousePositionToWorld(MouseWorldOrigin, MouseWorldDirection))
	{
		return;
	}

	if (FMath::IsNearlyZero(FVector::DotProduct(MouseWorldDirection, FVector::UpVector)))
	{
		return;
	}

	const FPlane PlayerPlane(ControlledPawn->GetActorLocation(), FVector::UpVector);
	const FVector AimLocation = FMath::LinePlaneIntersection(
		MouseWorldOrigin,
		MouseWorldOrigin + MouseWorldDirection * 100000.0f,
		PlayerPlane);

	FVector AimDirection = AimLocation - ControlledPawn->GetActorLocation();
	AimDirection.Z = 0.0f;
	if (!AimDirection.IsNearlyZero())
	{
		SetControlRotation(AimDirection.Rotation());
		TutorialFlow->ObserveAim();
	}
}

bool ARLPlayerController::IsGameplayInputAllowed() const
{
	if (const auto* CharacterOwner = Cast<ARLPlayerCharacter>(GetPawn()); CharacterOwner && CharacterOwner->GetParryComponent()->IsInBacklash())
	{
		return false;
	}
	return IsCombatView();
}

EMouseCursor::Type ARLPlayerController::GetMouseCursor() const
{
	if (!CombatCursor || !ShouldShowMouseCursor()) { return Super::GetMouseCursor(); }
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	if (LabPanel) { return EMouseCursor::Default; }
#endif
	return GetPawn() && IsCombatView() ? EMouseCursor::Crosshairs : EMouseCursor::Default;
}

bool ARLPlayerController::IsCombatView() const
{
	const ARLGameModeBase* GameMode = GetWorld()
		? GetWorld()->GetAuthGameMode<ARLGameModeBase>()
		: nullptr;
	return !bPauseMenuVisible && !TutorialFlow->IsPromptVisible() && !UGameplayStatics::IsGamePaused(this) &&
		(!GameMode || GameMode->GetRunState() == ERLRunState::PlayingRound ||
			GameMode->GetRunState() == ERLRunState::AwaitingExit);
}

void ARLPlayerController::DismissTutorialPrompt() { TutorialFlow->DismissTutorialPrompt(); }
FText ARLPlayerController::GetTutorialObjectiveText(const ARLGameModeBase& GameMode) const
{
	return TutorialFlow ? TutorialFlow->GetObjectiveText(GameMode) : FText::GetEmpty();
}

bool ARLPlayerController::IsTutorialRewardChoiceAllowed() const
{
	return !bPauseMenuVisible && TutorialFlow->IsRewardChoiceAllowed();
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLCombatMarkerHudTest, "ReflectionLab.UI.CombatMarkerHud",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLCombatMarkerHudTest::RunTest(const FString& Parameters)
{
	const FVector2D View(1280, 720);
	const FBox2D Health(FVector2D(28, 558), FVector2D(331, 594));
	const FBox2D Combo(FVector2D(1079, 507), FVector2D(1252, 594));
	const FVector2D Half(54, 21);
	const FVector2D Edge = PinCombatWarning(FVector2D(-340, 625), Half, View);
	TestTrue(TEXT("Barrage marker fits inside the viewport behind the edge arrow"),
		Edge.X > Half.X + 36. && Edge.Y > View.Y*.5 && Edge.Y < View.Y - Half.Y);
	TestTrue(TEXT("Warning retains the bearing toward the shooter"),
		(Edge - View*.5).GetSafeNormal().Equals((FVector2D(-340, 625) - View*.5).GetSafeNormal(), .001));
	const FVector2D Left = AvoidHudCard(FVector2D(42, 564), Half, Health, View);
	TestTrue(TEXT("Full warning clears health and left edge"), Left.Y + Half.Y < Health.Min.Y && Left.X > Half.X);
	const FVector2D Right = AvoidHudCard(FVector2D(1060, 572), Half, Combo, View);
	TestTrue(TEXT("Partial overlap clears combo"), Right.Y + Half.Y < Combo.Min.Y);
	for (const FVector2D Free : {FVector2D(640, 564), FVector2D(225, 300), FVector2D(225, 680)})
	{
		TestTrue(TEXT("Unobstructed marker keeps its anchor"), AvoidHudCard(Free, Half, Health, View).Equals(Free));
	}
	const FVector2D HD = AvoidHudCard(FVector2D(63, 846), Half * 1.5,
		FBox2D(Health.Min * 1.5, Health.Max * 1.5), View * 1.5);
	TestTrue(TEXT("Layout follows resolution"), HD.Equals(Left * 1.5, .01));
	return true;
}
#endif
