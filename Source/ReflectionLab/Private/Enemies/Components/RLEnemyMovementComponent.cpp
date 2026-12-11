#include "Enemies/Components/RLEnemyMovementComponent.h"

#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyAIController.h"
#include "Data/RLEnemyMovementDataAsset.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Kismet/GameplayStatics.h"

URLEnemyMovementComponent::URLEnemyMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void URLEnemyMovementComponent::InitializeMovement()
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return; }
	// Enforce facing ownership even when a blueprint saved other defaults.
	Enemy->bUseControllerRotationPitch = false;
	Enemy->bUseControllerRotationYaw = false;
	Enemy->bUseControllerRotationRoll = false;
	if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
	}
	SetComponentTickEnabled(Enemy->IsPoolActive());
	if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
	SelectMovingEnemy();
	UpdateFacingPlayer();
}

void URLEnemyMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ARLEnemyCharacter* SpawningEnemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (SpawningEnemy && SpawningEnemy->IsSpawning()) { return; }
	UpdateFacingPlayer(DeltaTime);
	if (!IsRepositioning()) { return; }
	RepositionTimeRemaining -= DeltaTime;
	if (StrafeDirection != 0)
	{
		UpdateAttackStrafe(DeltaTime);
		return;
	}
	if (bWaitingToMove && RepositionTimeRemaining <= 0.0f)
	{
		bWaitingToMove = false;
		RequestReposition();
	}
	else if (bMoving)
	{
		const APawn* EnemyPawn = Cast<APawn>(GetOwner());
		const AAIController* AI = EnemyPawn ? Cast<AAIController>(EnemyPawn->GetController()) : nullptr;
		if (!AI || AI->GetMoveStatus() != EPathFollowingStatus::Moving || RepositionTimeRemaining <= 0.0f)
		{
			CancelReposition();
		}
	}
}

void URLEnemyMovementComponent::UpdateFacingPlayer(float DeltaSeconds)
{
	if (bFacingLocked) { return; }
	const ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy || !Enemy->IsPoolActive()) { return; }
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(PlayerPawn)) { return; }
	const FVector ToPlayer = (PlayerPawn->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
	if (!ToPlayer.IsNearlyZero())
	{
		const float TargetYaw = ToPlayer.Rotation().Yaw;
		const float Speed = Enemy->GetFacingTurnDegreesPerSecond();
		const float Yaw = DeltaSeconds > 0.0f && Speed > 0.0f
			? FMath::FixedTurn(Enemy->GetActorRotation().Yaw, TargetYaw, Speed * DeltaSeconds)
			: TargetYaw;
		GetOwner()->SetActorRotation(FRotator(0.0f, Yaw, 0.0f));
	}
}

void URLEnemyMovementComponent::SetTutorialMovementLocked(bool bLocked)
{
	bTutorialMovementLocked = bLocked;
	CancelReposition();
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy || !Enemy->IsPoolActive()) { return; }
	// Lock translation, not facing: tutorial enemies still face the player.
	SetComponentTickEnabled(true);
	if (AController* Controller = Enemy->GetController()) { Controller->StopMovement(); }
	if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		if (bTutorialMovementLocked) { Movement->DisableMovement(); }
		else if (!Enemy->IsSpawning()) { Movement->SetDefaultMovementMode(); }
	}
}

void URLEnemyMovementComponent::ActivateForPool()
{
	bPracticeStrafe = false;
	bFacingLocked = false;
	NextStrafeDirection = 1;
	StrafePreview.Reset();
	BurstsUntilSweep = 3;
	NextSweepSide = -1;
	bTutorialMovementLocked = false;
	InitializeMovement();
	SetTutorialMovementLocked(false);
}

void URLEnemyMovementComponent::ResumeAfterSpawn()
{
	SetTutorialMovementLocked(bTutorialMovementLocked);
}

void URLEnemyMovementComponent::EnablePracticeStrafe()
{
	bPracticeStrafe = true;
	NextStrafeDirection = FMath::RandBool() ? 1 : -1;
}

void URLEnemyMovementComponent::DeactivateForPool()
{
	bFacingLocked = false;
	CancelReposition();
	bTutorialMovementLocked = false;
	SetComponentTickEnabled(false);
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy) { return; }
	if (AController* Controller = Enemy->GetController()) { Controller->StopMovement(); }
	if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
}

void URLEnemyMovementComponent::SelectMovingEnemy()
{
	const URLEnemyMovementDataAsset* Settings = MovementSettings
		? MovementSettings.Get() : GetDefault<URLEnemyMovementDataAsset>();
	bSelectedToMove = FMath::FRand() < FMath::Clamp(Settings->MovingEnemyRatio, 0.0f, 1.0f);
}

void URLEnemyMovementComponent::BeginReposition(float RecoverySeconds)
{
	const ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	const ARLGameModeBase* Mode = Cast<ARLGameModeBase>(UGameplayStatics::GetGameMode(this));
	if (!Enemy || !Enemy->IsPoolActive() || bTutorialMovementLocked ||
		(Mode && Mode->IsCurrentRoundTutorial())) { return; }
	if (bStrafeBetweenBursts || bPracticeStrafe)
	{
		StrafeDirection = NextStrafeDirection;
		NextStrafeDirection = -NextStrafeDirection;
		RepositionTimeRemaining = bPracticeStrafe ? FMath::Min(RecoverySeconds, 0.9f) : RecoverySeconds;
		if (auto* Preview = StrafePreview.Get(); Preview && RecoverySeconds >= 1.7f && --BurstsUntilSweep <= 0)
		{
			BurstsUntilSweep = 3;
			const FVector Start = Enemy->GetActorLocation();
			SweepTarget = FVector(Start.X, StrafeRoomCenter.Y + 550.0f * NextSweepSide, Start.Z);
			if (FVector::DistSquared2D(Start, SweepTarget) < FMath::Square(240.0f))
			{
				NextSweepSide = -NextSweepSide;
				SweepTarget.Y = StrafeRoomCenter.Y + 550.0f * NextSweepSide;
			}
			NextSweepSide = -NextSweepSide;
			const FVector Path = SweepTarget - Start;
			FVector Center = Start + Path * 0.5f;
			Center.Z = StrafeRoomCenter.Z + 3.0f;
			Preview->SetWorldLocationAndRotation(Center, Path.Rotation());
			Preview->SetWorldScale3D(FVector(Path.Size2D() / 100.0f, 0.42f, 0.035f));
			Preview->SetVisibility(true);
			bSweeping = true;
			SweepWarningRemaining = 0.36f;
		}
		return;
	}
	if (!bSelectedToMove) { return; }
	const URLEnemyMovementDataAsset* Settings = MovementSettings
		? MovementSettings.Get() : GetDefault<URLEnemyMovementDataAsset>();
	bWaitingToMove = true;
	RepositionTimeRemaining = FMath::Max(0.0f, Settings->PostAttackDelay);
}

void URLEnemyMovementComponent::CancelReposition()
{
	StopAttackStrafe();
	bWaitingToMove = false;
	bMoving = false;
	RepositionTimeRemaining = 0.0f;
	APawn* EnemyPawn = Cast<APawn>(GetOwner());
	if (EnemyPawn && EnemyPawn->GetController()) { EnemyPawn->GetController()->StopMovement(); }
}

void URLEnemyMovementComponent::StopAttackStrafe()
{
	if (StrafeDirection == 0) { return; }
	StrafeDirection = 0;
	RepositionTimeRemaining = 0.0f;
	bSweeping = false;
	if (auto* Preview = StrafePreview.Get()) { Preview->SetVisibility(false); }
	StopStrafeMotion();
}

void URLEnemyMovementComponent::ConfigureSweepingStrafe(const FVector& RoomCenter, UStaticMeshComponent* Preview)
{
	StrafeRoomCenter = RoomCenter;
	StrafePreview = Preview;
}

void URLEnemyMovementComponent::UpdateAttackStrafe(float DeltaTime)
{
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy || RepositionTimeRemaining <= 0.0f)
	{
		StopAttackStrafe();
		return;
	}
	if (!bSweeping)
	{
		const FVector Input = Enemy->GetActorRightVector() * StrafeDirection;
		if (StrafePreview.IsValid())
		{
			const FVector Local = Enemy->GetActorLocation() - StrafeRoomCenter;
			if ((FMath::Abs(Local.Y) >= 755.0f && Local.Y * Input.Y > 0.0f) ||
				(FMath::Abs(Local.X) >= 1240.0f && Local.X * Input.X > 0.0f))
			{
				StopAttackStrafe();
				return;
			}
		}
		Enemy->AddMovementInput(Input, 0.65f);
		return;
	}
	if (SweepWarningRemaining > 0.0f)
	{
		SweepWarningRemaining -= DeltaTime;
		return;
	}

	const FVector ToTarget = SweepTarget - Enemy->GetActorLocation();
	if (ToTarget.SizeSquared2D() <= FMath::Square(55.0f) || RepositionTimeRemaining <= 0.40f)
	{
		StopAttackStrafe();
		return;
	}
	if (WalkSpeedBeforeSweep <= 0.0f)
	{
		if (auto* Preview = StrafePreview.Get()) { Preview->SetVisibility(false); }
		auto* Movement = Enemy->GetCharacterMovement();
		WalkSpeedBeforeSweep = Movement->MaxWalkSpeed;
		Movement->MaxWalkSpeed = 780.0f;
	}
	Enemy->AddMovementInput(ToTarget.GetSafeNormal2D());
}

void URLEnemyMovementComponent::StopStrafeMotion()
{
	if (auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner()))
	{
		Enemy->ConsumeMovementInputVector();
		auto* Movement = Enemy->GetCharacterMovement();
		if (WalkSpeedBeforeSweep > 0.0f) { Movement->MaxWalkSpeed = WalkSpeedBeforeSweep; }
		Movement->StopMovementImmediately();
	}
	WalkSpeedBeforeSweep = 0.0f;
}

void URLEnemyMovementComponent::RequestReposition()
{
	ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	AAIController* AI = Enemy ? Cast<AAIController>(Enemy->GetController()) : nullptr;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Enemy || !PlayerPawn || !AI || !Nav || bTutorialMovementLocked || !Enemy->IsPoolActive()) { return; }
	const URLEnemyMovementDataAsset* Settings = MovementSettings
		? MovementSettings.Get() : GetDefault<URLEnemyMovementDataAsset>();
	for (int32 Attempt = 0; Attempt < 16; ++Attempt)
	{
		const float Angle = FMath::FRandRange(-PI, PI);
		const float Radius = FMath::FRandRange(80.0f, FMath::Max(80.0f, Settings->MaxRepositionDistance));
		const FVector Candidate = Enemy->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Radius;
		FNavLocation Destination;
		if (!Nav->ProjectPointToNavigation(Candidate, Destination, FVector(100.0f, 100.0f, 250.0f))) { continue; }
		const float PlayerDistance = FVector::Dist2D(Destination.Location, PlayerPawn->GetActorLocation());
		if (PlayerDistance < Settings->MinPlayerDistance || PlayerDistance > FMath::Max(Settings->MinPlayerDistance, Settings->MaxPlayerDistance)) { continue; }
		bool bOccupied = false;
		for (TActorIterator<ARLEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (*It != Enemy && It->IsPoolActive() && FVector::Dist2D(It->GetActorLocation(), Destination.Location) < Settings->EnemySeparation)
			{
				bOccupied = true;
				break;
			}
		}
		if (bOccupied) { continue; }
		Enemy->GetCharacterMovement()->MaxWalkSpeed = FMath::Max(1.0f, Settings->MoveSpeed);
		const EPathFollowingRequestResult::Type Result = AI->MoveToLocation(Destination.Location, 35.0f, true, true, false, true, nullptr, false);
		if (Result == EPathFollowingRequestResult::RequestSuccessful)
		{
			bMoving = true;
			RepositionTimeRemaining = FMath::Max(0.1f, Settings->MoveTimeout);
			return;
		}
	}
}

