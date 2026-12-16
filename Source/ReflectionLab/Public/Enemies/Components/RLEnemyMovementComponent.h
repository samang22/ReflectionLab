#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLEnemyMovementComponent.generated.h"

class URLEnemyMovementDataAsset;
class URLEnemyAttackComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLEnemyMovementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void ResumeAfterSpawn();
	URLEnemyMovementComponent();
	void InitializeMovement();
	void ActivateForPool();
	void DeactivateForPool();
	void SetTutorialMovementLocked(bool bLocked);
	void UpdateFacingPlayer(float DeltaSeconds = 0.0f);
	void SetMirrorMoveRate(float Rate) { MirrorMoveRate = Rate; }
	float GetMirrorMoveRate() const { return MirrorMoveRate; }
	void SetFlankLeader(AActor* Leader, int32 Side) { FlankLeader = Leader; FlankSide = Side; }
	void HoldSniperShotFacing() { bHoldSniperShot = true; }
	void ShiftSniper(const FVector& Target) { ShiftTarget = Target; ShiftRemaining = 1.f; }
	bool IsShiftingSniper() const { return ShiftRemaining > 0.f; }
	void EnableGuardFacing(URLEnemyAttackComponent* Attack);
	bool IsShieldGuard() const { return GuardAttack.IsValid(); }
	bool IsHoldingGuardAim() const { return GuardHoldRemaining > 0.f; }
	void HoldGuardFacing() { GuardHoldRemaining = 0.25f; }
	void SetFacingLocked(bool bLocked) { bFacingLocked = bLocked; }
	void BeginReposition(float RecoverySeconds = 0.0f);
	void CancelReposition();
	void EnableStrafeBetweenBursts() { bStrafeBetweenBursts = true; }
	void EnablePracticeStrafe();
	void ConfigureSweepingStrafe(const FVector& RoomCenter, UStaticMeshComponent* Preview);
	void SetShieldArena(const FVector& Center, const FVector& Axis, const FVector2D& Limits);
	void StartShieldReturn();
	void CancelShieldReturn() { bReturning = false; }
	bool IsShieldCommitted() const { return ShieldHold > 0.f || bReturning || IsShieldBurst(); }
	float FinishShieldBurst(float Delay);
	void StopAttackStrafe();
	bool IsRepositioning() const { return bWaitingToMove || bMoving || StrafeDirection != 0; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Movement")
	TObjectPtr<URLEnemyMovementDataAsset> MovementSettings;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool IsShieldBurst() const;
	FVector ClampShieldPosition(const FVector& Position) const;
	bool UpdateShieldPosition(float DeltaTime);
	TWeakObjectPtr<URLEnemyAttackComponent> ShieldAttack;
	FVector ArenaAxis = FVector::ForwardVector;
	FVector2D ArenaLimits = FVector2D::ZeroVector;
	float ShieldHold = 0.f;
	float DeferredStrafe = 0.f;
	bool bStrafeNextBurst = true;
	bool bReturning = false;
	void SelectMovingEnemy();
	void RequestReposition();
	void UpdateAttackStrafe(float DeltaTime);
	void StopStrafeMotion();
	bool bSelectedToMove = false;
	bool bWaitingToMove = false;
	bool bMoving = false;
	float RepositionTimeRemaining = 0.0f;
	bool bTutorialMovementLocked = false;
	bool bFacingLocked = false;
	TWeakObjectPtr<URLEnemyAttackComponent> GuardAttack;
	TWeakObjectPtr<AActor> FlankLeader;
	int32 FlankSide = 1;
	FVector ShiftTarget = FVector::ZeroVector;
	bool bHoldSniperShot = false;
	float ShiftRemaining = 0.f;
	float MirrorMoveRate = 1.f;
	float GuardHoldRemaining = 0.f;
	bool bStrafeBetweenBursts = false;
	bool bPracticeStrafe = false;
	bool bShieldStrafeShotPending = false;
	int32 StrafeDirection = 0;
	int32 NextStrafeDirection = 1;
	TWeakObjectPtr<UStaticMeshComponent> StrafePreview;
	FVector StrafeRoomCenter = FVector::ZeroVector;
	FVector SweepTarget = FVector::ZeroVector;
	int32 BurstsUntilSweep = 3;
	int32 NextSweepSide = -1;
	float SweepWarningRemaining = 0.0f;
	float WalkSpeedBeforeSweep = 0.0f;
	bool bSweeping = false;
};

