#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLEnemyShieldComponent.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UMaterialInstanceDynamic;
class ARLEnemyCharacter;
class URLHealthComponent;
class UNiagaraSystem;
class USoundBase;

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLEnemyShieldComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLEnemyShieldComponent();
	static constexpr ECollisionChannel CollisionChannel = ECC_GameTraceChannel1;
	void Configure(UStaticMeshComponent* NewVisual, USphereComponent* NewCollider, float NewVisualRadius, const FLinearColor& Color);
	void SetEmitter(bool bEnabled);
	void ShowBatPulse(UMaterialInterface* Material, FVector Direction, bool bCounter);
	void SetRallyCharge(float Alpha, bool bDimEscort = false);
	void SetPersonalColor(FLinearColor Color) { PersonalColor = Color; UpdateVisual(); }
	void SetFadeInSeconds(float Seconds);
	void ShowFormingShield(float Progress);
	void UpdateVisual();
	void BeginSpawnReveal();
	bool IsEmitterActive() const;
	bool TryAbsorbReflectedProjectile(const FVector& Incoming = FVector::ZeroVector);
	void BreakBarrier(const FVector& Incoming, bool bOverloadDefeat = false);
	void SetSupportSource(ARLEnemyCharacter* Source, const FLinearColor& Color = FLinearColor(0.65f,0.15f,1));
	bool IsSupportProtected() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void StopBatPulse();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BatPulse;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PulseShell;
	float PulseAge = 0.f;
	float PulseDuration = 0.f;

	UPROPERTY(EditDefaultsOnly, Category="Shield|Shatter")
	TObjectPtr<UNiagaraSystem> ShatterSystem;

	UPROPERTY(EditDefaultsOnly, Category="Shield|Shatter")
	TObjectPtr<UMaterialInterface> ShardMaterial;

	UPROPERTY(EditDefaultsOnly, Category="Shield|Shatter")
	TObjectPtr<USoundBase> ShatterSound;

	UPROPERTY(EditDefaultsOnly, Category="Shield|Shatter")
	TObjectPtr<USoundBase> OverloadDefeatSound;

	UPROPERTY(EditDefaultsOnly, Category="Shield|Shatter", meta=(ClampMin="0", ClampMax="2"))
	float OverloadDefeatVolume = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Shield|Shatter", meta=(ClampMin="0.0"))
	float ShatterVolume = 0.7f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ShardInstance;

	UFUNCTION()
	void HandleSupportHealthChanged(float CurrentHealth, float MaxHealth);

	TWeakObjectPtr<ARLEnemyCharacter> SupportSource;
	TWeakObjectPtr<URLHealthComponent> SupportHealth;
	uint64 SupportSourceSerial = 0;
	FLinearColor PersonalColor = FLinearColor::White;
	FLinearColor SupportColor = FLinearColor(0.65f,0.15f,1);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Visual;
	UPROPERTY(Transient)
	TObjectPtr<USphereComponent> Collider;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MaterialInstance;
	float VisualRadius = 99.0f;
	float FadeInSeconds = 0.0f;
	float FadeElapsed = 0.0f;
	UPROPERTY(EditDefaultsOnly, Category="Shield|Spawn", meta=(ClampMin="0.0", Units="s"))
	float SpawnRevealSeconds = 0.45f;
	bool bRevealing = false;
	bool bEmitterActive = false;
};

