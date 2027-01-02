#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Engine/TimerHandle.h"
#include "Player/RLPlayerCombatTypes.h"
#include "RLParryFeedbackComponent.generated.h"

class UDecalComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UPointLightComponent;
class UNiagaraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UParticleSystem;
class USoundBase;
class UAudioComponent;
class URLPlayerStatsDataAsset;

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLParryFeedbackComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	URLParryFeedbackComponent();
	void Configure(const URLPlayerStatsDataAsset* Stats);
	void UpdateView(const FRLParryViewState& State);
	void InitializeEnhancementLights(UStaticMeshComponent* Bat);
	void ShowParrySuccessIndicator(bool bPerfectParry = false);
	void ClearParrySuccessIndicator();
	void PlayParrySwingSound() const;
	void PlayParryImpactSound(const FVector& SoundLocation, int32 EnhancementLevel, bool bPerfectParry);
	void PlayBarrierHit(AActor& Enemy, const FVector& Direction, bool bCounter, float Pitch = 1.f);
	void PlayBatHit(const FVector& Location);
	void PlayBatImpactSound(bool bAlsoParried);
	void PlayLaserReturn(const FVector& Contact, bool bPerfect, bool bAiming);
	void PlayOverloadBurst(const FVector& Location);
	void ShowCoreCharge(int32 Charge, UMaterialInterface* ChargeMaterial);
	void TriggerParryHitStop(bool bPerfectParry, bool bOverdrive, float Minimum = 0.f);
	void TriggerHitStop(float Duration);
	bool IsHitStopActive() const { return bParryHitStopActive; }
	void RestoreTimeDilation();

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UDecalComponent> ParryRangeIndicator;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Parry|Overdrive|VFX", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UNiagaraComponent> OverdriveAuraComponent;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> ParryRangeIndicatorMaterial;
	UPROPERTY(EditDefaultsOnly, Category = "Parry|Indicator")
	TObjectPtr<UStaticMesh> IndicatorPlaneMesh;
	UPROPERTY(EditDefaultsOnly, Category = "Parry|Indicator")
	TObjectPtr<UMaterialInterface> IndicatorPlaneMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> IndicatorPlane;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	bool bShowParryRangeIndicator = true;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	FLinearColor ParryAvailableIndicatorColor = FLinearColor(0.015f, 0.72f, 1.0f, 1.0f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	FLinearColor PerfectParryAvailableIndicatorColor = FLinearColor(0.08f, 0.92f, 1.0f, 1.0f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	FLinearColor ParryCooldownIndicatorColor = FLinearColor(1.0f, 0.05f, 0.03f, 1.0f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	FLinearColor PerfectParryCooldownIndicatorColor = FLinearColor(1.0f, 0.25f, 0.03f, 1.0f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	FLinearColor ParrySuccessIndicatorColor = FLinearColor(0.02f, 0.45f, 1.0f, 1.0f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (AllowPrivateAccess = "true"))
	FLinearColor PerfectParrySuccessIndicatorColor = FLinearColor(0.02f, 0.75f, 1.0f, 1.0f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Indicator", meta = (ClampMin = "0.0", AllowPrivateAccess = "true"))
	float ParrySuccessIndicatorDuration = 0.18f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry|Feedback", meta = (AllowPrivateAccess = "true", DisplayName = "Parry Impact Sound"))
	TObjectPtr<USoundBase> ParryImpactSound;

private:
	void UpdateLaserPulse();
	void UpdateLaserSlow();
	bool bLaserSlowActive = false;
	void StopLaserPulse();
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> LaserPulse;
	TWeakObjectPtr<class UCameraComponent> PulseCamera;
	FVector PulseContact = FVector::ZeroVector;
	double PulseStart = 0.;
	float ReleaseDelay = 0.f;
	bool bPerfectLaser = false;
	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit|Barrier")
	TObjectPtr<UMaterialInterface> BarrierPulseMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit|Barrier")
	TObjectPtr<USoundBase> BarrierCounterSound;

	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit|Barrier")
	TObjectPtr<USoundBase> BarrierBlockedSound;

	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit")
	TObjectPtr<USoundBase> BatImpactSound;

	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit", meta = (ClampMin = "0.0"))
	float BatImpactVolume = 0.85f;

	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit")
	TObjectPtr<UMaterialInterface> BatImpactMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BatFlashes;

	void ShowBatFlash(const FVector& Location);

	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit")
	TObjectPtr<UParticleSystem> BatHitSparks;

	UPROPERTY(EditDefaultsOnly, Category = "Bat Hit", meta = (ClampMin = "0.01"))
	float BatHitSparkScale = 0.7f;

	void UpdateParryRangeIndicator();
	void UpdateParryIndicatorColor();
	void UpdateEnhancementLights();
	void UpdateSwingTrail(float DeltaTime);
	FVector GetChargedBatScale() const;
	UPROPERTY(EditDefaultsOnly, Category = "Parry|Enhancement")
	TObjectPtr<UStaticMesh> EnhancementLightMesh;
	UPROPERTY(EditDefaultsOnly, Category = "Parry|Enhancement")
	TObjectPtr<UMaterialInterface> EnhancementLightMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> EnhancementLights;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> BatLight;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> BatPulseLight;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SwingTrail;
	struct FBatTrailSample
	{
		FTransform Transform;
		float Age = 0.0f;
	};
	TArray<FBatTrailSample, TInlineAllocator<3>> SwingSamples;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> CoreLight;
	FVector BatIdleLightScale = FVector::OneVector;
	FVector BatLightStart = FVector::ZeroVector;
	FVector BatLightEnd = FVector::ZeroVector;
	float PulseElapsed = 0.0f;
	FRLParryViewState View;
	uint64 BatParryFrame = MAX_uint64;
	float PerfectHitStopDurationMultiplier = 1.75f;
	float OverdriveHitStopDurationMultiplier = 2.5f;
	float ParryIndicatorIdleOpacity = 0.18f;
	float ParryIndicatorActiveOpacity = 0.38f;
	float ParryIndicatorSuccessOpacity = 0.55f;
	float ParryIndicatorUnavailableOpacity = 0.22f;
	float ParryImpactSoundVolume = 0.65f;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> PerfectParrySound;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> PerfectParryAudioComponent;
	float PerfectParrySoundVolume = 0.8f;
	float PerfectImpactVolumeMultiplier = 0.4f;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> PowerLevelUpSound;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> PowerLevelUpAudioComponent;
	float PowerLevelUpSoundVolume = 0.65f;
	bool bHasViewState = false;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> ParrySwingSound;
	float ParrySwingSoundVolume = 0.45f;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> ParryComboImpactSounds;
	TArray<float> ParryComboImpactSoundVolumes;
	float ParryHitStopDuration = 0.04f;
	float ParryHitStopTimeDilation = 0.1f;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ParryRangeIndicatorMaterialInstance;
	FTimerHandle ParrySuccessIndicatorTimerHandle;
	FTimerHandle ParryHitStopTimerHandle;
	bool bShowingParrySuccessIndicator = false;
	bool bParryHitStopActive = false;
	float PreviousTimeDilation = 1.0f;
};

