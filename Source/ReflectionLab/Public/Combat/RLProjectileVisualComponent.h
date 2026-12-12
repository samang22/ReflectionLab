#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/RLProjectileVisualSettings.h"
#include "RLProjectileVisualComponent.generated.h"

class UStaticMeshComponent;
class UTextRenderComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class URLProjectileDefinitionDataAsset;

// Owns visual settings and state. ARLProjectile drives the update order.
UCLASS(ClassGroup = (ReflectionLab), meta = (BlueprintSpawnableComponent))
class REFLECTIONLAB_API URLProjectileVisualComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLProjectileVisualComponent();
	void ApplyDefinitionSettings(const URLProjectileDefinitionDataAsset& Definition);
	void ResetRuntimeState();
	UMaterialInterface* GetReflectedMaterial() const { return Settings.ReflectedMaterial; }
	void BeginFadeOut();
	bool UpdateFadeOut(float DeltaTime);
	bool HasImmediateFadeOut() const { return Settings.FadeOutDuration <= KINDA_SMALL_NUMBER; }
	void CreateReflectedAfterimages();
	void ResetReflectedAfterimages();
	void UpdateReflectedAfterimages(float DeltaTime);
	void UpdateProjectileMaterial();
	void ActivateReflectedTrail(float VisualScaleMultiplier);
	void UpdateReflectedTrailLocation();
	void DeactivateReflectedTrail();
	void ApplySpecialColor(
		const FLinearColor& Color,
		float EmissiveIntensity,
		float Opacity = 1.0f);

private:
	void UpdateOriginMarker(const FText& Icon, const FLinearColor& Color);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Visual", meta = (AllowPrivateAccess = "true"))
	FRLProjectileVisualSettings Settings;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Energy")
	TObjectPtr<UStaticMesh> CoreMesh;
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Energy")
	TObjectPtr<UStaticMesh> CapsuleMesh;
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Energy")
	TObjectPtr<UMaterialInterface> HostileCore;
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Energy")
	TObjectPtr<UMaterialInterface> ReturnedCore;

	bool UsesEnergyVisuals() const { return CoreMesh && CapsuleMesh && HostileCore && ReturnedCore; }

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ReflectedAfterimageMeshes;
	TArray<FTransform> ReflectedAfterimageHistory;
	float ReflectedAfterimageSampleAccumulator = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FadeMaterialInstance;
	float FadeOutElapsedTime = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SpecialMaterialInstance;
	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> OriginMarker;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> ReflectedTrailVFX;
	float ReflectedTrailScale = 1.0f;
};
