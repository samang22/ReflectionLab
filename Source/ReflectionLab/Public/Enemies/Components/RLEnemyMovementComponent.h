#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLEnemyMovementComponent.generated.h"

class URLEnemyMovementDataAsset;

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
	void SetFacingLocked(bool bLocked) { bFacingLocked = bLocked; }
	void BeginReposition(float RecoverySeconds = 0.0f);
	void CancelReposition();
	void EnableStrafeBetweenBursts() { bStrafeBetweenBursts = true; }
	void StopAttackStrafe();
	bool IsRepositioning() const { return bWaitingToMove || bMoving || StrafeDirection != 0; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Movement")
	TObjectPtr<URLEnemyMovementDataAsset> MovementSettings;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	void SelectMovingEnemy();
	void RequestReposition();
	bool bSelectedToMove = false;
	bool bWaitingToMove = false;
	bool bMoving = false;
	float RepositionTimeRemaining = 0.0f;
	bool bTutorialMovementLocked = false;
	bool bFacingLocked = false;
	bool bStrafeBetweenBursts = false;
	int32 StrafeDirection = 0;
	int32 NextStrafeDirection = 1;
};

