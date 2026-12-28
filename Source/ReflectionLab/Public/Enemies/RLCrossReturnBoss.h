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
	bool TryBatBackflow();
	virtual FText GetProjectileOriginIcon() const override;
	virtual bool TryAbsorbReflectedProjectile(const FVector& Incoming, const ARLProjectile* Shot) override { return IsShieldEmitterActive(); }
	virtual float TakeBatHit(float DamageAmount, APawn* Attacker) override;
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile) override;
	virtual bool GetProjectileOriginTint(FLinearColor& OutTint) const override;

protected:
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const override { return MeleeAttacker && (StaggerLeft > 0.f || RepairLeft > 0.f) && GetLinkedTwin(); }
	virtual void ApplyCombatDamage(float DamageAmount) override;
	virtual void Die() override;

private:
	friend class FRLTwinCoreTest;
	friend class URLTwinReactorComponent;
	UPROPERTY(VisibleAnywhere, Category="Twin")
	TObjectPtr<class URLTwinReactorComponent> Reactor;
	void CreateReactorRig();
	void RestoreBarrier();
	void UpdateTransfer(const ARLCrossReturnBoss& Receiver);
	void HideTransfer();
	static constexpr float RepairDuration = 5.f;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> TransferSegments;
	static constexpr float TwinHitStun = .45f;
	void InterruptTwinAttack(float StunSeconds);
	void HitBarrier(const FVector& Incoming, int32 Hits = 1, float StunSeconds = TwinHitStun);
	void OnPartnerImpact();
	void SetStaggered(bool bEnabled);
	void EndExposure();
	void ResetCombat();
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
