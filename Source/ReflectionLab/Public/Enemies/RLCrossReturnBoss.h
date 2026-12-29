#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLCrossReturnBoss.generated.h"

UCLASS()
class REFLECTIONLAB_API ARLCrossReturnBoss : public ARLEnemyCharacter
{
	GENERATED_BODY()

public:
	ARLCrossReturnBoss();
	virtual void OnConstruction(const FTransform& Transform) override;
	void LinkTwin(ARLCrossReturnBoss& Partner, bool bPrimary, UMaterialInterface* ChargeMaterial);
	void UpdateTwins(float DeltaTime, URLProjectileDefinitionDataAsset* Shot);
	void StopTwins();
	ARLCrossReturnBoss* GetLinkedTwin() const;
	int32 GetBarrierHits() const { return BarrierHits; }
	float GetRepairSeconds() const { return RepairLeft; }
	float GetStaggerSeconds() const { return StaggerLeft; }
	float GetRecoverySeconds() const { return RecoveryLeft; }
	bool IsRunner() const { return bPrimaryTwin; }
	bool IsWindingUp() const;
	bool HasTwinGuard() const;
	bool CanCounterGuardHit() const;
	URLProjectileDefinitionDataAsset* GetGuardCounterShot() const;
	bool IsCoveringRunner() const { return CoverVolleys > 0; }
	bool IsRescueDash() const;
	bool IsCrossfireWarning() const { return FormationLeft > 0.f || CrossfireWarning > 0.f || RepositionLeft > 0.f; }
	bool IsReverseVolley() const { return bSecondVolley; }
	bool CanBackflow() const { return RepairLeft > 0.f && !bBackflowSpent; }
	bool IsRescuePrimed() const;
	bool TryBatBackflow();
	virtual FText GetProjectileOriginIcon() const override;
	virtual bool TryAbsorbReflectedProjectile(const FVector& Incoming, const ARLProjectile* Shot) override { return IsShieldEmitterActive(); }
	virtual float TakeBatHit(float DamageAmount, APawn* Attacker) override;
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile) override;
	virtual bool GetProjectileOriginTint(FLinearColor& OutTint) const override;

protected:
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const override
	{
		return MeleeAttacker && (StaggerLeft > 0.f || RepairLeft > 0.f || CanCounterGuardHit()) && GetLinkedTwin();
	}
	virtual void ApplyCombatDamage(float DamageAmount) override;
	virtual void Die() override;

private:
	friend class FRLTwinCoreTest;
	friend class URLTwinReactorComponent;
	UPROPERTY(VisibleAnywhere, Category="Twin")
	TObjectPtr<class URLTwinReactorComponent> Reactor;
	void CreateReactorRig();
	void RestoreBarrier();
	void UpdateTransfer(const ARLCrossReturnBoss& Receiver, bool bGuard = false);
	void UpdateTwinGuides(const ARLCrossReturnBoss& Gun);
	void HideTwinGuides();
	UStaticMeshComponent* MakeGuide();
	void PlaceGuide(int32 Index, const FVector& From, const FVector& To, float Width, const FLinearColor& Tint);
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> TwinGuides;
	bool bGuardLink = false;
	float GuardFlash = 0.f;
	float UnlockFlash = 0.f;
	void HideTransfer();
	static constexpr float RepairDuration = 5.f;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> TransferSegments;
	static constexpr float TwinHitStun = .45f;
	void InterruptTwinAttack(float StunSeconds);
	void HitBarrier(const FVector& Incoming, int32 Hits = 1, float StunSeconds = TwinHitStun, bool bBackflow = false);
	void OnPartnerImpact();
	void SetStaggered(bool bEnabled);
	void EndExposure();
	void ResetCombat();
	bool AtOrBelow(float Ratio) const;
	void StartRescue(ARLCrossReturnBoss& Exposed);
	void ClearPatterns();
	void UpdateRescue(float Dt, ARLCrossReturnBoss& Gun, URLProjectileDefinitionDataAsset* Shot);
	void UpdateFlank(float Dt, const ARLCrossReturnBoss& Gun, const FVector& Center);
	void MoveSwept(const FVector& Step, float Dt);
	void StopRescueRing();
	bool UpdateCrossfire(float Dt, ARLCrossReturnBoss& Gun, const APawn& Player, URLProjectileDefinitionDataAsset* Shot);
	void AcceptCrossfireReturn(uint8 Bit);
	void BeginVolley(const ARLCrossReturnBoss& Gun);
	void CancelCrossfire();
	TWeakObjectPtr<URLProjectileDefinitionDataAsset> TwinShot;
	bool bFirstBrokenLastStagger = false;
	// Pair attacks are driven by the runner. Each target only scores once per salvo.
	bool bBackflowSpent = false;
	bool bRescueDash = false;
	TWeakObjectPtr<ARLExpandingRingAttack> RescueRing;
	float RingDelay = 0.f;
	float RingWarningDuration = 0.f;
	float SecondFanWait = 0.f;
	int32 RescueRounds = 0;
	float RescueDelay = 0.f;
	float FlankCooldown = 0.f;
	float FlankLeft = 0.f;
	float FlankSign = 1.f;
	int32 CoverVolleys = 0;
	float CoverDelay = 0.f;
	FVector CoverTarget = FVector::ZeroVector;
	float CrossfireDelay = 0.f;
	float FormationLeft = 0.f;
	float CrossfireWarning = 0.f;
	float RepositionLeft = 0.f;
	float ArrivalLeft = 0.f;
	float ReturnWindow = 0.f;
	float ReprisalDelay = 0.f;
	uint8 MissedShots = 0;
	bool bSecondVolley = false;
	FVector RepositionGoal = FVector::ZeroVector;
	uint32 CrossfireId = 0;
	uint8 CrossfireReturns = 0;
	FVector CrossfireTarget = FVector::ZeroVector;
	float RunnerFireIn = -1.f;
	float GunFireIn = -1.f;
	static constexpr int32 MaxHits = 3;
	int32 BarrierHits = MaxHits;
	int32 VolleyLeft = 0;
	float ShotDelay = 0.f;
	float ComboDelay = 0.f;
	float RepairLeft = 0.f;
	float StaggerLeft = 0.f;
	float InterruptedLeft = 0.f;
	float BackflowLeft = 0.f;
	float RecoveryLeft = 0.f;
	float HealthFloor = 0.f;
	UPROPERTY(VisibleAnywhere, Category="Twin")
	TObjectPtr<class URLExplosiveBossPresentationComponent> StaggerPresentation;
	UPROPERTY(Transient) TObjectPtr<class UTextRenderComponent> RoleIcon;
	UPROPERTY(Transient) TObjectPtr<class URLBossChargeComponent> Dash;
	UPROPERTY(Transient) TObjectPtr<class UDecalComponent> Preview;

	UPROPERTY(VisibleAnywhere, Category="Twin")
	TObjectPtr<UStaticMeshComponent> SourceMarker;
	UPROPERTY(EditDefaultsOnly, Category="Twin")
	TObjectPtr<UMaterialInterface> LeftMarkerMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Twin")
	TObjectPtr<UMaterialInterface> RightMarkerMaterial;
	TWeakObjectPtr<ARLCrossReturnBoss> Twin;
	uint64 TwinActivationSerial = 0;
	uint64 LinkedActivationSerial = 0;
	bool bPrimaryTwin = false;
};
