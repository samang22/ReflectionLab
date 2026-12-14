#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLProjectileEvasionComponent.generated.h"

class ACharacter;

// Predict incoming parried shots and sweep a lateral dodge. The encounter decides when to allow it.
UCLASS()
class REFLECTIONLAB_API URLProjectileEvasionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	void UpdateDodge(ACharacter& Character, float DeltaSeconds, float Now, bool bCanStart, float DodgeDistance, float DodgeDuration);
	void StopDodge(ACharacter& Character);
	void Reset(ACharacter& Character);
	bool IsDodging() const { return !DodgeDirection.IsNearlyZero(); }

private:
	void TryStartDodge(ACharacter& Character, float Now, float DodgeDistance, float DodgeDuration);
	FVector DodgeDirection = FVector::ZeroVector;
	FTransform RestMeshTransform;
	float DodgeElapsed = 0.0f;
	float NextDodgeCheckTime = 0.0f;
};
