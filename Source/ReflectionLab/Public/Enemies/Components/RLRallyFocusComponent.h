#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLRallyFocusComponent.generated.h"

class ARLEnemyCharacter;
class UStaticMeshComponent;

// Lives on the player so the recovery grace period can outlast the mini-boss.
UCLASS(Transient)
class URLRallyFocusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLRallyFocusComponent();
	void StartImpact();
	void StartStunPulse(FVector Center, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Targets, float Duration);
	void KickWallImpact(float Strength);
	void ParryBeat(int32 Count);
	bool IsDueling() const { return bDuel && FadeStart < 0.; }
	int32 GetBeat() const { return Beat; }
	float BeginDodgeBeat();
	bool HasDodgedBeat() const { return DodgeBeat == EDodgeBeat::None; }
	bool HasMissedDodgeBeat(bool bAtDeadline) const;
	static constexpr float FeintDelay = .38f;
	static float FeintScale(float Remaining);
	void Start(ARLEnemyCharacter& Rival, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Escorts,
		class URLProjectileDefinitionDataAsset* ShotDefinition = nullptr, bool bFinalDuel = false);
	static constexpr float TransferCharge = 1.f;
	void Transfer(ARLEnemyCharacter& Rival, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Survivors,
		URLProjectileDefinitionDataAsset* ShotDefinition, bool bDischarge = false);
	double BeginVolley();
	void ReleaseAfter(float Seconds, bool bSuccess = false);

protected:
	virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	enum class EDodgeBeat : uint8 { None, Waiting, Missed };
	EDodgeBeat DodgeBeat = EDodgeBeat::None;
	TWeakObjectPtr<class ARLExpandingRingAttack> DodgeRing;
	double PulseAt = 0.;
	void CancelDodgeBeat();
	struct FStunnedEnemy
	{
		TWeakObjectPtr<ARLEnemyCharacter> Enemy;
		uint64 Serial;
		TWeakObjectPtr<UStaticMeshComponent> Halo;
		TWeakObjectPtr<UStaticMeshComponent> Sight;
		FVector Push = FVector::ZeroVector;
		float Arrival = 0.f;
		bool bArrived = false;
		bool bVolleyArmed = false;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Arcs;
		ARLEnemyCharacter* Resolve() const;
	};
	TArray<FStunnedEnemy> Stunned;
	bool bStunPulse = false;
	TWeakObjectPtr<class URLProjectileDefinitionDataAsset> Definition;
	FVector VolleyTarget = FVector::ZeroVector;
	float PushProgress = 0.f;
	bool bVolley = false;
	bool bTransferring = false;
	bool bDischarging = false;
	static constexpr float DischargeStun = 1.8f;
	bool bTransferAnnounced = false;
	bool bSecondVolley = false;
	int32 VolleyShooters = 0;
	void UpdateEscorts(float Age);
	void Stun(TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Escorts);
	void UpdateTransfer(FStunnedEnemy& Entry, ARLEnemyCharacter& Enemy, float Age);
	void ReleaseEscort(FStunnedEnemy& Entry, ARLEnemyCharacter& Enemy);
	bool AimVolley(int32 First, int32 End, float Warning);
	void FireVolley(int32 First, int32 End);
	static void ClearArcs(FStunnedEnemy& Entry);
	UStaticMeshComponent* MakeBeam(const FVector& From, const FVector& To, float Width, FLinearColor Tint);
	double Started = 0.;
	double ReleaseAt = 0.;
	float CameraOffset = 0.f;
	double WallKickTime = -1.;
	float WallKickStrength = 0.f;
	void SetKick(float Amount);
	UStaticMeshComponent* MakeRing(const FVector& Center, float Radius, float Width);

	UPROPERTY()
	TObjectPtr<class UStaticMesh> Surface;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Overlay;
	TWeakObjectPtr<class UCameraComponent> Camera;
	bool bDuel = false;
	int32 Beat = 0;
	double RippleStart = 0.;
	double WinTime = 0.;
	FVector PulseOrigin = FVector::ZeroVector;
	FVector RivalPosition = FVector::ZeroVector;
	TWeakObjectPtr<ARLEnemyCharacter> Opponent;
	uint64 OpponentSerial = 0;
	FVector Origin = FVector::ZeroVector;
	double FadeStart = -1.;
	bool bWon = false;
	bool bFinalRally = false;
	void UpdateFocus(float Age, double Now);
	void ClearFocus();
};
