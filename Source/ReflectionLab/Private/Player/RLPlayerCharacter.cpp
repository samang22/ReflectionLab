#include "Player/RLPlayerCharacter.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Player/Components/RLSubjectDisposalComponent.h"
#include "Combat/RLProjectile.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLExplosiveLaserLanes.h"
#include "Framework/RLPlaytest.h"
#include "Framework/PlayerController/RLLabTuning.h"
#include "Framework/PlayerController/RLPlayerController.h"

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Data/RLPlayerStatsDataAsset.h"
#include "Engine/World.h"
#include "Framework/RLGameInstance.h"
#include "Framework/RLPlayerSaveGame.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLCampaignVera.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/Components/RLHitRecoveryComponent.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/Components/RLParryFeedbackComponent.h"
#include "Player/Components/RLParryProgressionComponent.h"
#include "Player/Components/RLRunRewardComponent.h"

namespace
{
	constexpr int32 SubjectNumberDataIndex = 0; // M_TestSubject, four-digit back panel.

	void UpdateSubjectNumber(ARLPlayerCharacter& Player)
	{
		auto* Instance = Cast<URLGameInstance>(Player.GetGameInstance());
		const auto* Record = Instance ? Instance->GetPlayerRecord() : nullptr;
		Player.GetMesh()->SetCustomPrimitiveDataFloat(SubjectNumberDataIndex, Record ? Record->GetSubjectNumber() : 1);
	}
}

ARLPlayerCharacter::ARLPlayerCharacter()
{
	Disposal = CreateDefaultSubobject<URLSubjectDisposalComponent>(TEXT("SubjectDisposal"));
	HealthComponent = CreateDefaultSubobject<URLHealthComponent>(TEXT("HealthComponent"));
	HitRecoveryComponent = CreateDefaultSubobject<URLHitRecoveryComponent>(TEXT("HitRecoveryComponent"));
	DodgeRollComponent = CreateDefaultSubobject<URLDodgeRollComponent>(TEXT("DodgeRollComponent"));
	RunRewardComponent = CreateDefaultSubobject<URLRunRewardComponent>(TEXT("RunRewardComponent"));
	ParryProgressionComponent = CreateDefaultSubobject<URLParryProgressionComponent>(TEXT("ParryProgressionComponent"));
	ParryComponent = CreateDefaultSubobject<URLParryComponent>(TEXT("ParryComponent"));
	ParryFeedbackComponent = CreateDefaultSubobject<URLParryFeedbackComponent>(TEXT("ParryFeedbackComponent"));
	ParryFeedbackComponent->SetupAttachment(RootComponent);
	// Preserve Blueprint Event Tick support; parry detection now ticks independently.
	PrimaryActorTick.bCanEverTick = true;

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 720.0f, 0.0f);
	GetMesh()->SetReceivesDecals(false);

	BatMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BatMesh"));
	BatMesh->SetupAttachment(GetMesh(), TEXT("hand_r"));
	BatMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BatMesh->SetGenerateOverlapEvents(false);
	BatMesh->SetCanEverAffectNavigation(false);
	BatMesh->SetReceivesDecals(false);
	// The imported bat extends along +Z from its handle; fit it to the right-hand grip.
	BatMesh->SetRelativeScale3D(FVector(0.045f));
	BatMesh->SetRelativeRotation(FRotator(0.0f, 0.0f, -90.0f));
	BatMesh->SetRelativeLocation(FVector(0.0f, -10.0f, 0.0f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BatMeshFinder(
		TEXT("/Game/ReflectionLab/Art/Weapons/BaseballBat/baseball_bat/StaticMeshes/baseball_bat.baseball_bat"));
	if (BatMeshFinder.Succeeded()) { BatMesh->SetStaticMesh(BatMeshFinder.Object); }

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->TargetArmLength = 1950.0f;
	CameraBoom->SetRelativeRotation(FRotator(-75.0f, 90.0f, 0.0f));
	CameraBoom->bDoCollisionTest = false;

	TopDownCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));
	TopDownCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	TopDownCamera->bUsePawnControlRotation = false;
	TopDownCamera->FieldOfView = 60.0f;
}

void ARLPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();
	UpdateSubjectNumber(*this);
	HealthComponent->OnHealthChanged.AddUniqueDynamic(this, &ThisClass::HandleHealthChanged);
	HealthComponent->OnDeath.AddUniqueDynamic(this, &ThisClass::HandleDeath);
	HitRecoveryComponent->OnRecoveryStarted.AddUObject(this, &ThisClass::HandleHitRecoveryStarted);
	HitRecoveryComponent->OnStunExpired.AddUObject(this, &ThisClass::HandleStunExpired);
	HitRecoveryComponent->OnRecoveryEnded.AddUObject(this, &ThisClass::HandleHitRecoveryEnded);
	ParryProgressionComponent->OnParryChainChanged.AddUObject(this, &ThisClass::HandleParryChainChanged);
	ParryProgressionComponent->OnParryComboChanged.AddUObject(this, &ThisClass::HandleParryComboChanged);
	RunRewardComponent->OnRewardsChanged.AddUObject(this, &ThisClass::HandleRewardsChanged);
	ParryComponent->OnStateChanged.AddUObject(this, &ThisClass::RefreshParryFeedback);
	ParryComponent->CanPerformParry.BindUObject(this, &ThisClass::CanPerformParry);
	ApplyPlayerStats();
	HealthComponent->InitializeHealth(GetMaxHealth());
}

void ARLPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HealthComponent->OnHealthChanged.RemoveAll(this);
	HealthComponent->OnDeath.RemoveAll(this);
	HitRecoveryComponent->OnRecoveryStarted.RemoveAll(this);
	HitRecoveryComponent->OnStunExpired.RemoveAll(this);
	HitRecoveryComponent->OnRecoveryEnded.RemoveAll(this);
	ParryProgressionComponent->OnParryChainChanged.RemoveAll(this);
	ParryProgressionComponent->OnParryComboChanged.RemoveAll(this);
	RunRewardComponent->OnRewardsChanged.RemoveAll(this);
	ParryComponent->OnStateChanged.RemoveAll(this);
	ParryComponent->CanPerformParry.Unbind();
	HitRecoveryComponent->EndRecovery();
	Super::EndPlay(EndPlayReason);
}

void ARLPlayerCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyPlayerStats();
}

void ARLPlayerCharacter::ApplyPlayerStats()
{
	ParryComponent->Initialize(ParryProgressionComponent, RunRewardComponent, ParryFeedbackComponent);
	DodgeRollComponent->SetPlayerStats(PlayerStatsData);
	HitRecoveryComponent->SetPlayerStats(PlayerStatsData);
	if (PlayerStatsData)
	{
		HealthComponent->SetMaxHealth(FMath::Max(1.0f, PlayerStatsData->MaxHealth)
			+ RunRewardComponent->GetMaxHealthBonus());
		GetCharacterMovement()->MaxWalkSpeed = FMath::Max(0.0f, PlayerStatsData->MaxWalkSpeed);
	}
	ParryProgressionComponent->Configure(PlayerStatsData);
	ParryFeedbackComponent->Configure(PlayerStatsData);
	ParryFeedbackComponent->InitializeEnhancementLights(BatMesh);
	ParryComponent->Configure(PlayerStatsData);
	RefreshParryFeedback();
}

void ARLPlayerCharacter::RestoreHealth(float Amount)
{
	HealthComponent->RestoreHealth(Amount);
}

float ARLPlayerCharacter::GetCurrentHealth() const
{
	return HealthComponent->GetCurrentHealth();
}

float ARLPlayerCharacter::GetMaxHealth() const
{
	return HealthComponent->GetMaxHealth();
}

bool ARLPlayerCharacter::IsDead() const
{
	return HealthComponent->IsDead();
}

void ARLPlayerCharacter::HandleHealthChanged(float CurrentHealth, float MaxHealth)
{
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
}

void ARLPlayerCharacter::HandleDeath()
{
	if (IsPlayerControlled())
	{
		auto* Instance = Cast<URLGameInstance>(GetGameInstance());
		if (auto* Record = Instance ? Instance->GetPlayerRecord() : nullptr)
		{
			Disposal->BeginDisposal(Record->GetSubjectNumber(), BatMesh, DisposalMaterial, DisposalSound);
			++Record->TotalDeaths;
			const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
			// Active rounds flush the record with combat time and boss stats on GameOver.
			if (!Mode || Mode->GetRunState() != ERLRunState::PlayingRound) { Instance->SavePlayerRecord(); }
		}
	}
	Die();
}

bool ARLPlayerCharacter::IsInHitRecovery() const
{
	return HitRecoveryComponent->IsRecovering();
}

bool ARLPlayerCharacter::IsRolling() const
{
	return DodgeRollComponent->IsRolling();
}

bool ARLPlayerCharacter::TryRewardPerfectDodge(float IncomingDamage)
{
	if (!(IncomingDamage > 0.0f) || !FMath::IsFinite(IncomingDamage) || IsDead() || bInvincibilityEnabled ||
		IsInHitRecovery() || !CanBeDamaged() || !DodgeRollComponent->TryRewardPerfectDodge()) { return false; }
	ParryProgressionComponent->ExtendChainOnDodge();
	return true;
}

float ARLPlayerCharacter::TakeDamage(
	float DamageAmount,
	const FDamageEvent& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (!FMath::IsFinite(DamageAmount) || DamageAmount <= 0.0f || IsDead() ||
		bInvincibilityEnabled || IsInHitRecovery() || IsRolling())
	{
		return 0.0f;
	}

#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	DamageAmount *= FRLLabTuning::Scale(GetWorld(), FRLLabTuning::Incoming);
#endif
	const float AppliedDamage = Super::TakeDamage(
		DamageAmount,
		DamageEvent,
		EventInstigator,
		DamageCauser);
	if (!FMath::IsFinite(AppliedDamage) || AppliedDamage <= 0.0f)
	{
		return 0.0f;
	}

#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	// ApplyDamage can synchronously close the attempt on death.
	const TCHAR* Cause = TEXT("hit_other");
	if (const auto* Shot = Cast<ARLProjectile>(DamageCauser))
	{
		Cause = Shot->IsExplosive() ? TEXT("hit_explosive") :
			Shot->IsBossRallyShot() || Shot->IsRallyProjectile() ? TEXT("hit_rally") : TEXT("hit_projectile");
	}
	else if (Cast<ARLExpandingRingAttack>(DamageCauser)) { Cause = TEXT("hit_ring"); }
	else if (Cast<ARLExplosiveLaserLanes>(DamageCauser)) { Cause = TEXT("hit_laser_lane"); }
	else if (Cast<ARLEnemyCharacter>(DamageCauser)) { Cause = TEXT("hit_enemy"); }
	FRLPlaytest::Event(this, Cause);
	FRLPlaytest::Event(this, TEXT("damage_taken"), FMath::Min(AppliedDamage, GetCurrentHealth()));
#endif
	if (AppliedDamage >= GetCurrentHealth())
	{
		if (const auto* Bomb = Cast<ARLProjectile>(DamageCauser); Bomb && Bomb->IsExplosive())
		{
			const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
			if (Mode && Bomb->WasLaunchedBy(Mode->GetChamberBoss()))
			{
				URLCampaignVera::Cue(this, TEXT("R01Retry"));
			}
		}
		FVector Direction = DamageCauser ? GetActorLocation() - DamageCauser->GetActorLocation() : FVector::ZeroVector;
		if (Cast<ARLProjectile>(DamageCauser) && !DamageCauser->GetVelocity().IsNearlyZero())
		{
			Direction = DamageCauser->GetVelocity();
		}
		Disposal->SetImpactDirection(Direction);
	}
	HealthComponent->ApplyDamage(AppliedDamage);
	HitRecoveryComponent->PlayHitSound();

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Player took %.1f damage. Health: %.1f / %.1f"),
		AppliedDamage,
		GetCurrentHealth(),
		GetMaxHealth());

	if (!IsDead())
	{
		HitRecoveryComponent->BeginRecovery();
	}

	return AppliedDamage;
}

void ARLPlayerCharacter::Die_Implementation()
{
	DodgeRollComponent->StopRoll();
	HitRecoveryComponent->EndRecovery();

	ParryComponent->CancelParry(false);
	ParryFeedbackComponent->SetHiddenInGame(true, true);
	BatMesh->SetHiddenInGame(true, true);
	BatMesh->SetHiddenInGame(false);
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	if (ARLGameModeBase* GameMode = GetWorld()
		? GetWorld()->GetAuthGameMode<ARLGameModeBase>()
		: nullptr)
	{
		GameMode->NotifyPlayerDied();
	}

	UE_LOG(LogTemp, Display, TEXT("Player died."));
}

bool ARLPlayerCharacter::ReviveAtCheckpoint(const FTransform& Entry, float Health)
{
	if (!IsDead() || Health <= 0.f) { return false; }
	auto* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	if (!TeleportTo(Entry.GetLocation(), Entry.Rotator(), false, true)) { return false; }
	DodgeRollComponent->ResetCooldown();
	ParryComponent->ResetForRetry();
	ParryProgressionComponent->ResetForRetry();
	HealthComponent->InitializeHealth(GetMaxHealth(), Health);
	UpdateSubjectNumber(*this);
	auto* Instance = Cast<URLGameInstance>(GetGameInstance());
	const auto* Record = Instance ? Instance->GetPlayerRecord() : nullptr;
	Disposal->Redeploy(Record ? Record->GetSubjectNumber() : 1);
	ParryFeedbackComponent->SetHiddenInGame(false, true);
	BatMesh->SetHiddenInGame(false, true);
	RefreshParryFeedback();
	SetActorEnableCollision(true);
	Movement->SetMovementMode(MOVE_Walking);
	return true;
}

void ARLPlayerCharacter::StartRoll(const FVector& Direction)
{
	if (IsDead() || ParryComponent->IsAttemptInProgress() || IsParryActive()) { return; }
	if (HitRecoveryComponent->IsStunned())
	{
		if (HitRecoveryComponent->CanBufferInput())
		{
			RecoveryInput = ERecoveryInput::Roll;
			RecoveryRollDirection = Direction;
		}
		return;
	}
	if (DodgeRollComponent->TryStartRoll(Direction))
	{
		if (auto* PC = Cast<ARLPlayerController>(GetController())) { PC->NotifyRollStarted(); }
	}
}

bool ARLPlayerCharacter::CanPerformParry() const
{
	return !IsDead() && !HitRecoveryComponent->IsStunned() && !IsRolling();
}

void ARLPlayerCharacter::StartParry()
{
	PressParryInput(false);
}

void ARLPlayerCharacter::PressParryInput(bool bAllowAim)
{
	if (IsDead() || IsRolling()) { return; }
	if (HitRecoveryComponent->IsStunned())
	{
		if (HitRecoveryComponent->CanBufferInput())
		{
			RecoveryInput = bAllowAim ? ERecoveryInput::AimParry : ERecoveryInput::Parry;
		}
		return;
	}
	ParryComponent->TryStartParry();
	if (bAllowAim) { ParryComponent->BeginAimInput(); }
}

bool ARLPlayerCharacter::ReleaseParryInput()
{
	// A tap still swings on recovery, but cannot leave a returned shot held.
	if (RecoveryInput == ERecoveryInput::AimParry) { RecoveryInput = ERecoveryInput::Parry; }
	return ParryComponent->ReleaseAimInput();
}

void ARLPlayerCharacter::BeginParryWindow()
{
	if (CanPerformParry()) { ParryComponent->BeginParryWindow(); }
}

void ARLPlayerCharacter::EndParryWindow()
{
	ParryComponent->EndParryWindow();
}

bool ARLPlayerCharacter::IsParryActive() const { return ParryComponent->IsActive(); }
bool ARLPlayerCharacter::IsParryOnCooldown() const { return ParryComponent->IsOnCooldown(); }
int32 ARLPlayerCharacter::GetParryChainCount() const { return ParryProgressionComponent->GetChainCount(); }
int32 ARLPlayerCharacter::GetParryEnhancementLevel() const { return ParryProgressionComponent->GetEnhancementLevel(); }
bool ARLPlayerCharacter::HasPerfectRecoveryReward() const { return RunRewardComponent->HasPerfectRecoveryReward(); }

void ARLPlayerCharacter::ApplyRunReward(ERLRunRewardType RewardType)
{
	// Compatibility wrapper; gameplay selection talks to the component directly.
	RunRewardComponent->ApplyRunReward(RewardType);
	if (!HasActorBegunPlay()) { HandleRewardsChanged(); }
}

void ARLPlayerCharacter::ResetRunRewards()
{
	RunRewardComponent->ResetRunRewards();
	if (!HasActorBegunPlay()) { HandleRewardsChanged(); }
}

void ARLPlayerCharacter::HandleRewardsChanged()
{
	ParryComponent->Initialize(ParryProgressionComponent, RunRewardComponent, ParryFeedbackComponent);
	ParryComponent->Configure(PlayerStatsData);
	RefreshParryFeedback();
}

void ARLPlayerCharacter::HandleParryChainChanged(int32 ChainCount)
{
	OnParryChainChanged.Broadcast(ChainCount);
}

void ARLPlayerCharacter::HandleParryComboChanged(int32 ComboCount, int32 MultiParryCount,
	int32 EnhancementLevel, bool bPerfectParry, bool bCloseRangeParry)
{
	RefreshParryFeedback();
	OnParryComboChanged.Broadcast(ComboCount, MultiParryCount, EnhancementLevel, bPerfectParry, bCloseRangeParry);
}

void ARLPlayerCharacter::RefreshParryFeedback()
{
	FRLParryViewState State = ParryComponent->GetViewState();
	State.ComboCount = GetParryChainCount();
	State.bInHitRecovery = HitRecoveryComponent->IsStunned();
	ParryFeedbackComponent->UpdateView(State);
}

void ARLPlayerCharacter::HandleHitRecoveryStarted()
{
	RecoveryInput = ERecoveryInput::None;
	ParryFeedbackComponent->ClearParrySuccessIndicator();
	ParryComponent->CancelParry(true);
	RefreshParryFeedback();
}

void ARLPlayerCharacter::HandleStunExpired()
{
	const ERecoveryInput Input = RecoveryInput;
	RecoveryInput = ERecoveryInput::None;
	RefreshParryFeedback();
	if (Input == ERecoveryInput::None || IsDead()) { return; }
	const auto* PC = Cast<ARLPlayerController>(GetController());
	if (PC && !PC->IsGameplayInputAllowed()) { return; }
	// Re-enter the normal input paths so neither cooldown can be bypassed.
	if (Input == ERecoveryInput::Roll) { StartRoll(RecoveryRollDirection); }
	else { PressParryInput(Input == ERecoveryInput::AimParry); }
}

void ARLPlayerCharacter::HandleHitRecoveryEnded()
{
	RecoveryInput = ERecoveryInput::None;
	RefreshParryFeedback();
}
