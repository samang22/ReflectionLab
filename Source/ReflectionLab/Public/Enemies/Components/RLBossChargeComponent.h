#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLBossChargeComponent.generated.h"

class ARLEnemyCharacter;
class ARLProjectile;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class URLBossChargeDataAsset;

UCLASS(ClassGroup=(ReflectionLab), meta=(BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLBossChargeComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URLBossChargeComponent();
	void Initialize(USkeletalMeshComponent* InMesh, UDecalComponent* InDecal, TSubclassOf<ARLProjectile> InProjectileClass);
	void InitializeShieldCharge(UDecalComponent* InDecal);
	void InitializeTwinCharge(UDecalComponent* InDecal, UStaticMesh* Shape, UMaterialInterface* GuideMaterial);
	bool StartTwinCharge(double ShotPath = 0., bool bRescue = false);
	float GetWarningDuration() const;
	bool StartShieldCharge();
	FSimpleDelegate OnChargerStagger;
	TWeakObjectPtr<ARLEnemyCharacter> ChargePartner;
	// Only the twin boss has a chassis wider than its movement capsule.
	float PartnerBodyRadius = 0.f;
	FSimpleDelegate OnPartnerImpact;
	bool bAssaultCharge = false;
	bool bMirrorCharge = false;
	bool bGuardCharge = false;
	bool IsCharging() const { return Phase == EPhase::Charging; }
	bool IsPreparingCharge() const { return Phase == EPhase::Preparing || IsDirectionLocked(); }
	bool IsDirectionLocked() const { return Phase == EPhase::Locked; }
	bool IsPartnerInPath() const { return IsPreparingCharge() && bPartnerInPath; }
	float GetLockProgress() const { return IsDirectionLocked() ? 1.f - Remaining / TwinLockSeconds : 0.f; }
	void Cancel(bool bResumeCombat = false);
	bool IsActive() const { return Phase != EPhase::Waiting; }
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Charge") TObjectPtr<URLBossChargeDataAsset> Settings;
protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
	friend class FRLTutorialRewardTest;
	friend class FRLTwinCoreTest;
	static constexpr float TwinLockSeconds = .9f;
	static constexpr int32 GuideArrows = 4;
	enum class EPhase : uint8 { Waiting, Preparing, Locked, Charging, Braking, Recovering };
	void BeginPreparation();
	bool UpdatePreview();
	void UpdateDashGuide();
	void HideDashGuide();
	void UpdateCharge(float DeltaTime);
	void FireCounterShots();
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> Decal;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> DashGuide;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GuideLight;
	UPROPERTY(Transient) TSubclassOf<ARLProjectile> ProjectileClass;
	EPhase Phase = EPhase::Waiting;
	FVector ChargeDirection = FVector::ForwardVector;
	float Remaining = 0.0f;
	float TravelRemaining = 0.0f;
	int32 MirrorBounces = 0;
	bool bContactAttempted = false;
	bool bPartnerInPath = false;
	bool bTwinCharge = false;
	bool bShieldCharge = false;
};
