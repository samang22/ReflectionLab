#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLEnemyFeedbackComponent.generated.h"

class USoundBase;
class UStaticMesh;
class UMaterialInterface;
class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class URLEnemyAttackComponent;
class ARLProjectile;
class UMeshComponent;

USTRUCT(BlueprintType)
struct REFLECTIONLAB_API FRLEnemyFeedbackSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback")
	TObjectPtr<USoundBase> HitSound;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback")
	float HitSoundVolume = 0.65f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback")
	float HitSoundPitchMin = 0.94f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback")
	float HitSoundPitchMax = 1.06f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	TObjectPtr<UStaticMesh> DeathEffectShardMesh;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	TObjectPtr<UMaterialInterface> DeathEffectShardMaterial;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	FVector DeathEffectShardScale = FVector(0.22f, 0.07f, 0.07f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	float DeathEffectRadius = 75.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	FLinearColor DeathEffectColor = FLinearColor(1.0f, 0.015f, 0.005f, 1.0f);
};

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLEnemyFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLEnemyFeedbackComponent();
	void Configure(const FRLEnemyFeedbackSettings& NewSettings);
	void InitializeShotCharge(URLEnemyAttackComponent& Attack, USceneComponent& Muzzle, UMaterialInterface* Material);
	void PlayHitSound() const;
	void PlayBodyHit(const FVector& Direction, const ARLProjectile* Projectile, bool bBat, bool bLethal);
	void PlayBarrierBreak(const FVector& Direction);
	UMaterialInstanceDynamic* DetachFinishingFlash();
	static void FadeImpact(UMaterialInstanceDynamic& Flash, float Seconds);
	void SpawnDeathEffect() const;
	void PlayShootAnimation();
	void ResetCombatAnimation();

private:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void ScheduleShotCharge();
	void BeginShotCharge();
	void HideShotCharge();
	void StartImpact(const FVector& Direction, float Angle, float Hold, bool bBat, bool bShowFlash);
	void UpdateImpact();
	void ResetImpact();

	UPROPERTY(EditDefaultsOnly, Category="Enemy|Feedback|Impact")
	TObjectPtr<UMaterialInterface> ImpactOverlay;
	// Modular bosses name their body meshes here. Empty means the character's skeletal mesh.
	UPROPERTY(EditDefaultsOnly, Category="Enemy|Feedback|Impact")
	TArray<FName> ImpactSurfaces;
	UPROPERTY(EditDefaultsOnly, Category="Enemy|Feedback|Impact")
	TArray<TObjectPtr<USoundBase>> BodyHitSounds;
	// Optional direct bat contacts. Empty keeps the regular body sounds, including on bosses.
	UPROPERTY(EditDefaultsOnly, Category="Enemy|Feedback|Impact")
	TArray<TObjectPtr<USoundBase>> BatHitSounds;
	// Optional follow-through after a lethal hit. The shell contact still uses the weapon's own sound.
	UPROPERTY(EditDefaultsOnly, Category="Enemy|Feedback|Death")
	TObjectPtr<USoundBase> DefeatSound;
	UPROPERTY(EditDefaultsOnly, Category="Enemy|Feedback|Death", meta=(ClampMin="0", ClampMax="2"))
	float DefeatVolume = .95f;
	UPROPERTY(EditDefaultsOnly, Category="Enemy|Feedback|Impact", meta=(ClampMin="0", ClampMax="2"))
	float BodyHitVolume = .82f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlashMID;
	UPROPERTY(Transient)
	TMap<TObjectPtr<UMeshComponent>, TObjectPtr<UMaterialInterface>> SavedOverlays;
	double ImpactTime = -1.;
	float PoseHold = 0.f;
	bool bHeldPose = false;
	bool bFinishingBlow = false;
	int32 LastBodySound = INDEX_NONE;
	int32 LastBatSound = INDEX_NONE;

	TWeakObjectPtr<URLEnemyAttackComponent> ChargeSource;
	FTimerHandle ChargeTimer;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialBillboardComponent> ChargeSprite;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ChargeMID;

	UPROPERTY(Transient)
	FRLEnemyFeedbackSettings Settings;
};

