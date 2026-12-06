#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLEnemyShieldComponent.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UMaterialInstanceDynamic;
class ARLEnemyCharacter;
class URLHealthComponent;

UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLEnemyShieldComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLEnemyShieldComponent();
	static constexpr ECollisionChannel CollisionChannel = ECC_GameTraceChannel1;
	void Configure(UStaticMeshComponent* NewVisual, USphereComponent* NewCollider, float NewVisualRadius, const FLinearColor& Color);
	void SetEmitter(bool bEnabled);
	void SetPersonalColor(FLinearColor Color) { PersonalColor = Color; UpdateVisual(); }
	void SetFadeInSeconds(float Seconds);
	void UpdateVisual();
	bool IsEmitterActive() const;
	bool TryAbsorbReflectedProjectile();
	void SetSupportSource(ARLEnemyCharacter* Source, const FLinearColor& Color = FLinearColor(0.65f,0.15f,1));
	bool IsSupportProtected() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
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
	bool bEmitterActive = false;
};

