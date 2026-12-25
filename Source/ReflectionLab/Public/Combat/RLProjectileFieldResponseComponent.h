#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLProjectileFieldResponseComponent.generated.h"

class ARLProjectileMirrorWall;
class UProjectileMovementComponent;

// Flight limits reset on reflection. Growth lasts until pool return. Bank credit belongs to the current player return.
UCLASS()
class REFLECTIONLAB_API URLProjectileFieldResponseComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	void BeginLaunch(const FVector& Position);
	void ClearPlayerBanks();
	void SetAimedBanks(ARLProjectileMirrorWall* First, ARLProjectileMirrorWall* Second);
	bool HasAimedDoubleBank() const { return PlayerRicochets == 2 && AimedBanks[0].IsValid() && AimedBanks[1].IsValid(); }
	void RemoveMirrorGrowth(AActor& Projectile);
	APawn* ApplyMirrorBounce(ARLProjectileMirrorWall& Mirror, const FHitResult& Hit,
		const FVector& ImpactVelocity, UProjectileMovementComponent& Movement, bool bPlayerShot);
	void NotifyPracticeHit(APawn& Target);
	int32 GetPlayerRicochets() const { return PlayerRicochets; }
	bool HasBankHit() const { return bRecordedBankHit; }
	float GetMirrorGrowthMultiplier() const { return 1.f + 0.1f * MirrorRicochets; }
	void ResetForActivation(const FVector& Position) { SpeedMultiplier = 1; FlightStart = Position; MirrorBounceCount = 0; bAccelerationCharged = false; ++ActivationSerial; }
	bool TryConsumeMirrorBounce(int32 Limit) { if (MirrorBounceCount >= Limit) { return false; } ++MirrorBounceCount; return true; }
	const FVector& GetFlightStart() const { return FlightStart; }
	float GetSpeedMultiplier() const { return SpeedMultiplier; }
	uint64 GetActivationSerial() const { return ActivationSerial; }
	void SetSpeedMultiplier(float Value);
	void Refract(float Degrees);
	void MarkAccelerationCharged() { bAccelerationCharged = true; }
	void ClearAccelerationCharge() { bAccelerationCharged = false; }
	bool HasAccelerationCharge() const { return bAccelerationCharged; }
	int32 GetMirrorBounceCount() const { return MirrorBounceCount; }
private:
	int32 MirrorRicochets = 0;
	int32 PlayerRicochets = 0;
	bool bRecordedBankHit = false;
	TWeakObjectPtr<ARLProjectileMirrorWall> AimedBanks[2];
	TWeakObjectPtr<ARLProjectileMirrorWall> LastPlayerMirror;
	int32 MirrorBounceCount = 0;
	bool bAccelerationCharged = false;
	float SpeedMultiplier = 1;
	uint64 ActivationSerial = 0;
	FVector FlightStart = FVector::ZeroVector;
};
