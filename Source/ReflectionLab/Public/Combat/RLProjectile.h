// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/RLProjectileReflectionTypes.h"
#include "RLProjectile.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;
class UNiagaraComponent;
class URLProjectilePoolSubsystem;
class URLProjectileFeedbackComponent;
class ARLProjectileMirrorWall;
class URLProjectileVisualComponent;
class URLProjectileSpecialComponent;
class URLProjectileExplosionComponent;
class URLProjectileRallyComponent;
class URLProjectileContactComponent;
class URLProjectileFieldResponseComponent;
class URLProjectileDefinitionDataAsset;

UCLASS()
class REFLECTIONLAB_API ARLProjectile : public AActor
{
	GENERATED_BODY()

public:
	URLProjectileFieldResponseComponent* GetFieldResponse() const { return FieldResponse; }
	ARLProjectile();
	virtual void Tick(float DeltaTime) override;

	void ActivateProjectile(
		const FTransform& SpawnTransform,
		AActor* NewOwner,
		APawn* NewInstigator);

	void InitializeFromDefinition(
		URLProjectileDefinitionDataAsset* Definition,
		AActor* TargetActor,
		bool bConfigureBehavior = true);

	URLProjectileDefinitionDataAsset* GetProjectileDefinition() const
	{
		return ActiveDefinition;
	}

	UFUNCTION(BlueprintCallable, Category = "Projectile")
	bool Reflect(
		AActor* NewOwner,
		APawn* NewInstigator,
		const FVector& NewDirection,
		const FRLProjectileReflectionParams& ReflectionParams);

	UFUNCTION(BlueprintPure, Category = "Projectile")
	bool IsReflected() const { return bIsReflected; }

	UFUNCTION(BlueprintPure, Category = "Projectile")
	bool CanBeReflected() const { return bCanBeReflected; }

	UFUNCTION(BlueprintPure, Category = "Projectile|Guard")
	bool IsGuardProjectile() const;

	UFUNCTION(BlueprintPure, Category = "Projectile|Explosive")
	bool IsExplosive() const;

	UFUNCTION(BlueprintPure, Category = "Projectile|Rally")
	bool IsRallyProjectile() const;

	UFUNCTION(BlueprintPure, Category = "Projectile")
	bool IsPoolActive() const { return bIsActive; }

	UFUNCTION(BlueprintPure, Category = "Projectile|Explosive")
	float GetExplosiveFuseRemainingSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Projectile|Explosive")
	float GetExplosionRadius() const;

	UFUNCTION(BlueprintCallable, Category = "Projectile|Explosive")
	bool Detonate();

	UFUNCTION(BlueprintCallable, Category = "Projectile|Explosive")
	void ConfigureAsExplosive();

	UFUNCTION(BlueprintCallable, Category = "Projectile|Delayed Explosive")
	void ConfigureAsDelayedExplosive(AActor* TargetActor);

	UFUNCTION(BlueprintCallable, Category = "Projectile|Fake")
	void ConfigureAsFake(AActor* TargetActor);

	UFUNCTION(BlueprintCallable, Category = "Projectile|Guard")
	void ConfigureAsGuard();

	UFUNCTION(BlueprintCallable, Category = "Projectile|Parry Split")
	void ConfigureAsParrySplit();

	UFUNCTION(BlueprintCallable, Category = "Projectile|Rally")
	void ConfigureAsRally(AActor* FinalTarget, int32 InMaxRallies, float InSpeedMultiplierPerRally);

	UFUNCTION(BlueprintPure, Category = "Projectile|Reflection")
	float GetBaseReflectedSpeedMultiplier() const { return ReflectedSpeedMultiplier; }

	UFUNCTION(BlueprintPure, Category = "Projectile|Reflection")
	int32 GetRemainingPierces() const { return ReflectionState.RemainingPierces; }

	UFUNCTION(BlueprintPure, Category = "Projectile|Reflection")
	int32 GetReflectionChain() const { return ReflectionState.ReflectionChain; }

	UFUNCTION(BlueprintPure, Category = "Projectile|Reflection")
	bool WasPerfectParried() const { return ReflectionState.bWasPerfectParried; }

	UFUNCTION(BlueprintPure, Category = "Projectile|Reflection")
	bool WasCloseRangeParried() const { return ReflectionState.bWasCloseRangeParried; }

	UFUNCTION(BlueprintPure, Category = "Projectile|Reflection")
	bool WasOverdriveReflected() const { return ReflectionState.bWasOverdriveReflected; }

	void ReturnToPool();
	// Scripted removal is not a collision. Preserve the normal fade and particles.
	void ReturnForCleanup();

	// Component-facing queries and lifecycle commands. No mutable state is exposed.
	bool IsFadingOut() const { return bIsFadingOut; }
	float GetBaseSpeed() const { return ProjectileSpeed; }
	float GetTravelSpeed() const;
	float GetLifetimeSeconds() const { return LifeSeconds; }
	int32 GetPlayerRicochets() const;
	UProjectileMovementComponent* GetProjectileMovement() const { return ProjectileMovement; }
	float GetMirrorGrowthMultiplier() const;
	void NotifyPracticeRicochetHit(APawn& Target) const;
	bool CanArmCore() const;
	void ArmCore();
	bool HasCoreBlast() const { return bCoreBlast; }
	float GetDamageAmount() const { return DamageAmount * GetReflectionDamageMultiplier() * GetMirrorGrowthMultiplier() * (bCoreBlast ? 2.f : 1.f); }
	float GetReflectionDamageMultiplier() const { return bIsReflected ? ReflectionState.DamageMultiplier : 1.0f; }
	const FVector& GetDefaultVisualScale() const { return DefaultProjectileMeshScale; }
	float GetDefaultCollisionRadius() const { return DefaultCollisionRadius; }
	USphereComponent* GetCollisionSphere() const { return CollisionComponent; }
	UStaticMeshComponent* GetVisualMesh() const { return ProjectileMesh; }
	UNiagaraComponent* GetTrailComponent() const { return ReflectedTrailComponent; }
	URLProjectileVisualComponent* GetVisualComponent() const { return VisualComponent; }
	URLProjectileExplosionComponent* GetExplosionComponent() const { return ExplosionComponent; }
	URLProjectileSpecialComponent* GetSpecialComponent() const { return SpecialComponent; }
	URLProjectileRallyComponent* GetRallyComponent() const { return RallyComponent; }
	URLProjectileContactComponent* GetContactComponent() const { return ContactComponent; }
	void SetParryEnabled(bool bEnabled) { bCanBeReflected = bEnabled; }
	void ExcludeParryAttempt(const FGuid& AttemptId) { ReflectionState.BlockedParryAttemptId = AttemptId; }
	bool IsExcludedFromParryAttempt(const FGuid& AttemptId) const
	{
		return AttemptId.IsValid() && ReflectionState.BlockedParryAttemptId == AttemptId;
	}
	void SetProjectileOwnerAndIgnore(AActor* NewOwner);
	DECLARE_DELEGATE_RetVal_TwoParams(bool, FMirrorSeed, ARLProjectileMirrorWall&, const FHitResult&);
	FMirrorSeed OnMirrorSeed;
	DECLARE_DELEGATE_OneParam(FFanCounter, APawn&);
	void SetFanCounter(const TSharedPtr<FFanCounter>& Counter) { FanCounter = Counter; }
	void SetProjectileSpeed(float NewSpeed, const FVector& Direction);
	void SetAimHeld(bool bHeld);
	void MarkAimedReturn() { ReflectionState.bAimedReturn = true; }
	bool WasAimedReturn() const { return ReflectionState.bAimedReturn; }
	bool WasTakenByBossMirror() const { return bTakenByBossMirror; }
	void CopyLaunchOrigin(ARLProjectile& Source);
	bool TrySpendTwinHit();
	bool WasLaunchedBy(const AActor* Shooter) const;
	bool GetLaunchOriginPresentation(FLinearColor& OutTint, FText& OutIcon) const;
	uint64 GetLaunchSerial() const { return LaunchSerial; }
	uint32 GetPairedVolley() const { return PairedVolley; }
	void SetPairedVolley(uint32 Id) { PairedVolley = Id; }
	bool IsBossRallyShot() const { return bBossRallyShot; }
	void Overcharge();
	bool IsEscortCounter() const { return bEscortCounter; }
	void HoldEscortCounter(class ARLEnemyCharacter& Shooter);
	void LaunchEscortCounter(const FVector& Direction, float Speed);
	void MarkBossRallyShot();
	void HoldForBossReturn();
	void ReleaseBossRallyShot(const FVector& Direction, float Speed);
	bool ReturnFromBossRally(APawn& Boss, const FVector& Direction, float Speed);
	void PauseMotion();
	void RestartLifetime(float Duration);
	void NotifyExplosion(const FVector& Location, float Radius);
	bool TryConsumePierce(float AppliedDamage);
	// Pool lifecycle endpoint; the pool owns bucket bookkeeping.
	void DeactivateForPool();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void HandleProjectileHit(
		UPrimitiveComponent* HitComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		FVector NormalImpulse,
		const FHitResult& Hit);

	UFUNCTION()
	void HandleProjectileBounce(const FHitResult& Hit, const FVector& ImpactVelocity);

	UFUNCTION()
	void HandleProjectileOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USphereComponent> CollisionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> ProjectileMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile|Feedback")
	TObjectPtr<URLProjectileFeedbackComponent> FeedbackComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile|Components")
	TObjectPtr<URLProjectileVisualComponent> VisualComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile|Components")
	TObjectPtr<URLProjectileSpecialComponent> SpecialComponent;
	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<URLProjectileExplosionComponent> ExplosionComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile|Components")
	TObjectPtr<URLProjectileRallyComponent> RallyComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile|Components")
	TObjectPtr<URLProjectileContactComponent> ContactComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile|Visuals|VFX")
	TObjectPtr<UNiagaraComponent> ReflectedTrailComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0.0"))
	float DamageAmount = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Movement", meta = (ClampMin = "1.0"))
	float ProjectileSpeed = 400.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Movement", meta = (ClampMin = "1.0"))
	float ReflectedSpeedMultiplier = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0.1"))
	float LifeSeconds = 999.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Bounds")
	FVector2D PlayAreaCenter = FVector2D::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Bounds", meta = (ClampMin = "1.0"))
	FVector2D PlayAreaHalfExtent = FVector2D(2200.0f, 2200.0f);
	FBox2D CampaignPlayArea = FBox2D(ForceInit);

	UFUNCTION(BlueprintImplementableEvent, Category = "Projectile|Explosive")
	void OnExploded(const FVector& ExplosionLocation, float BlastRadius);

private:
	float GetDefinitionScale() const;
	static constexpr float BossRallyMeshMultiplier = 1.4f;
	void RestoreHostileOwnership(APawn& NewOwner);
	TWeakObjectPtr<AActor> LaunchOrigin;
	uint64 LaunchOriginSerial = 0;
	uint64 LaunchSerial = 0;
	uint32 PairedVolley = 0;
	// Shared only by a twin round and its children. The source may return to the pool first.
	TSharedPtr<bool> TwinHitSpent;
	TSharedPtr<FFanCounter> FanCounter;
	bool bOvercharged = false;
	bool bEscortCounter = false;
	bool bBossRallyShot = false;
	bool bCoreBlast = false;
	bool bTakenByBossMirror = false;
	void ReportBankAttempt(APawn* Target, APawn* BlockingGuard) const;
	FGuid LastPlayerParryAttempt;
	UPROPERTY(VisibleAnywhere, Category="Projectile|Components")
	TObjectPtr<URLProjectileFieldResponseComponent> FieldResponse;

	void CompleteReturnToPool();
	bool IsOutsidePlayArea() const;
	void ApplyDefinitionStats(const URLProjectileDefinitionDataAsset& Definition);

	FTimerHandle LifetimeTimerHandle;
	FVector DefaultProjectileMeshScale = FVector::OneVector;
	float DefaultCollisionRadius = 16.0f;
	bool bIsActive = false;
	bool bAimHeld = false;
	bool bIsFadingOut = false;
	bool bIsReflected = false;
	bool bCanBeReflected = true;
	FRLProjectileReflectionState ReflectionState;

	UPROPERTY(Transient)
	TObjectPtr<URLProjectileDefinitionDataAsset> ActiveDefinition;
};
