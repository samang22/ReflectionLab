#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLFixedTurret.generated.h"

class ARLProjectile;
class ARLGameModeBase;
class URLProjectileDefinitionDataAsset;
class UBoxComponent;
class UStaticMeshComponent;
class USceneComponent;
enum class ERLRunState : uint8;

UENUM(BlueprintType)
enum class ERLWallTurretDirection : uint8
{
	UpperLeft,
	UpperRight,
	LowerLeft,
	LowerRight,
};

UCLASS(Abstract, Blueprintable)
class REFLECTIONLAB_API ARLFixedTurret : public AActor
{
	GENERATED_BODY()

public:
	ARLFixedTurret();

	UFUNCTION(BlueprintCallable, Category = "Turret")
	void SetTurretEnabled(bool bEnabled);
	void ConfigureTelegraphedFire(float Interval, float Delay);
	void SetManualWarning(bool bWarning);
	bool FireManualVolley(URLProjectileDefinitionDataAsset* Definition, float LaunchSpeed = 0);
	bool TryGetMuzzleTransform(FTransform& OutTransform, int32 BarrelIndex = 0) const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual int32 GetBarrelCount() const { return 1; }
	virtual FVector GetBarrelDirection(int32 Index) const { return FVector::ForwardVector; }
	virtual float GetDeploymentDepth() const { return 0.0f; }

	UPROPERTY(EditAnywhere, Category = "Turret", meta = (ClampMin = "0.1"))
	float ShotInterval = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Turret", meta = (ClampMin = "0"))
	float FirstShotDelay = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Turret", meta = (ClampMin = "0"))
	float MuzzleHeight = 100.0f;

	UPROPERTY(EditAnywhere, Category = "Turret")
	bool bStartsEnabled = true;

	UPROPERTY(VisibleAnywhere, Category = "Turret")
	TObjectPtr<UBoxComponent> BodyBlocker;

	float GetFootprintScale() const { return BodyBlocker && BodyMesh ? 0.4f : 1.0f; }

private:
	UFUNCTION()
	void HandleRunStateChanged(ERLRunState NewState, int32 RoundIndex);
	void RefreshActivation();
	void BuildLaneGuide();
	void SetDeploymentHeight(float Height);
	void FireVolley();
	bool SpawnVolley(URLProjectileDefinitionDataAsset* Definition, bool bConfigureBehavior, float LaunchSpeed = 0);
	void WarnBeforeVolley();
	void ClearWarning();
	void ApplyPresentation();
	void SetIndicator(bool bOn, bool bFlash);

	UPROPERTY(EditDefaultsOnly, Category = "Turret|Presentation")
	TObjectPtr<UStaticMesh> BodyMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Turret|Presentation")
	TObjectPtr<UStaticMesh> MountMesh;

	UPROPERTY(VisibleAnywhere, Category = "Turret")
	TObjectPtr<UStaticMeshComponent> Mount;

	UPROPERTY(VisibleAnywhere, Category = "Turret")
	TObjectPtr<USceneComponent> Assembly;

	UPROPERTY(VisibleAnywhere, Category = "Turret")
	TObjectPtr<UStaticMeshComponent> Housing;

	UPROPERTY(VisibleAnywhere, Category = "Turret")
	TArray<TObjectPtr<UStaticMeshComponent>> Barrels;

	UPROPERTY(EditDefaultsOnly, Category = "Turret")
	TSubclassOf<ARLProjectile> ProjectileClass;

	UPROPERTY(EditAnywhere, Category = "Turret")
	TObjectPtr<URLProjectileDefinitionDataAsset> ProjectileDefinition;

	UPROPERTY(EditAnywhere, Category = "Turret")
	bool bUseProjectileBehavior = false;

	UPROPERTY(EditAnywhere, Category = "Turret")
	bool bShowLaneGuide = false;

	TWeakObjectPtr<ARLGameModeBase> RunMode;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LaneGuide;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BarrelMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WarningMaterial;
	FTimerHandle FireTimer;
	FTimerHandle WarningTimer;
	bool bEnabledByLevel = false;
	bool bFiringAllowed = false;
	bool bFlashing = false;
	float FlashAge = 0.0f;
	float Slide = 0.0f;
	float DeploymentHeight = 0.0f;
};

UCLASS(Blueprintable)
class REFLECTIONLAB_API ARLWallTurret : public ARLFixedTurret
{
	GENERATED_BODY()
public:
	ARLWallTurret();

protected:
	virtual FVector GetBarrelDirection(int32 Index) const override;
	// Screen directions with the default gameplay camera and zero actor yaw.
	UPROPERTY(EditAnywhere, Category = "Turret")
	ERLWallTurretDirection FireDirection = ERLWallTurretDirection::UpperLeft;
};

UCLASS(Blueprintable)
class REFLECTIONLAB_API ARLFloorTurret : public ARLFixedTurret
{
	GENERATED_BODY()
protected:
	virtual int32 GetBarrelCount() const override { return 4; }
	virtual FVector GetBarrelDirection(int32 Index) const override;
	virtual float GetDeploymentDepth() const override { return 155.0f; }
};
