// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Data/RLDifficultyScheduleDataAsset.h"
#include "Engine/DataTable.h"
#include "GameFramework/Character.h"
#include "RLEnemyCharacter.generated.h"

class USceneComponent;
class USoundBase;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class USphereComponent;
class ARLProjectile;
class ARLExpandingRingAttack;
class URLEnemyPoolSubsystem;
class URLEnemyKitComponent;
class URLHealthComponent;
class URLEnemyAttackComponent;
class URLEnemyMovementComponent;
class URLEnemyShieldComponent;
class URLEnemyFeedbackComponent;
class URLEnemySpawnVisualComponent;

UCLASS()
class REFLECTIONLAB_API ARLEnemyCharacter : public ACharacter
{
	GENERATED_BODY()
	friend class URLAssaultEnemyComponent;
	friend class URLChamberPracticeComponent;
	friend class URLMirrorEnemyComponent;
	friend class URLEnemyKitComponent;

public:
	uint64 GetPoolActivationSerial() const { return PoolActivationSerial; }
	ARLEnemyCharacter();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Presentation")
	TObjectPtr<URLEnemyKitComponent> TrialKit;

	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		class AController* EventInstigator,
		AActor* DamageCauser) override;

	UFUNCTION(BlueprintPure, Category = "Enemy|Pool")
	bool IsPoolActive() const { return bIsPoolActive; }
	bool IsSpawning() const;
	virtual bool IsPreparingShot() const;

	UFUNCTION(BlueprintCallable, Category = "Enemy|Pool")
	void ReturnToPool();

	UFUNCTION(BlueprintCallable, Category = "Enemy|Difficulty")
	void ApplyDifficultyPhase(const FRLDifficultyPhase& DifficultyPhase);

	UFUNCTION(BlueprintCallable, Category = "Enemy|Wave")
	void ApplyWaveDefinition(const FRLWaveDefinition& WaveDefinition);

	UFUNCTION(BlueprintCallable, Category = "Enemy|Shield")
	void SetShieldEmitter(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Enemy|Shield")
	bool IsShieldEmitterActive() const;

	UFUNCTION(BlueprintCallable, Category = "Enemy|Tutorial")
	void SetTutorialMovementLocked(bool bLocked);

	UFUNCTION(BlueprintCallable, Category = "Enemy|Tutorial")
	void SetTutorialCombatControlled(bool bControlled);

	UFUNCTION(BlueprintCallable, Category = "Enemy|Tutorial")
	void SetTutorialInvulnerable(bool bInvulnerable);
	void SetTutorialShieldPractice(bool bEnabled);
	uint32 GetTutorialAimHits() const { return TutorialAimHits; }
	bool IsTutorialShieldPracticeActive() const { return bTutorialShieldPractice; }

	UFUNCTION(BlueprintCallable, Category = "Enemy|Tutorial")
	bool FireTutorialProjectile(URLProjectileDefinitionDataAsset* ProjectileDefinition);

	ARLExpandingRingAttack* PrepareScriptedRingAttack();

	virtual bool TryAbsorbReflectedProjectile(const FVector& Incoming = FVector::ZeroVector, const ARLProjectile* Shot = nullptr);
	void SetRequiresBatHit(bool bRequired) { bRequiresBatHit = bRequired; }
	bool RequiresBatHit() const { return bRequiresBatHit; }
	static constexpr float BatStrikeRange = 240.0f;
	float GetBatTargetRadius() const;
	bool TryGetBatHit(const APawn& Attacker, FHitResult& OutHit, bool bAllowCounter = false, bool* OutBlocked = nullptr) const;
	bool ProvokeBatCounter();
	virtual float TakeBatHit(float DamageAmount, APawn* Attacker);
	virtual float GetFacingTurnDegreesPerSecond() const { return 0.0f; }
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile);
	virtual bool GetProjectileOriginTint(FLinearColor& OutTint) const;
	virtual FText GetProjectileOriginIcon() const;

protected:
	void PlayOverloadShieldHit(APawn* Player, const FVector& Impact, float Pitch);
	virtual void BeginPlay() override;

	// Keep authored blueprint defaults on the character until an explicit asset migration.
	// Runtime behavior and state live in the role-specific components below.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Config", meta = (RowType = "/Script/ReflectionLab.RLEnemyCombatRow"))
	FDataTableRowHandle CombatConfig;

	UFUNCTION(BlueprintCallable, Category = "Enemy|Combat")
	void StartFiring();

	UFUNCTION(BlueprintCallable, Category = "Enemy|Combat")
	void StopFiring();

	virtual void Fire();
	virtual void Die();
	virtual bool UsesPersonalBarrier() const { return true; }
	virtual bool CanReceiveCombatHit(const ARLProjectile* Projectile, const APawn* MeleeAttacker) const { return true; }
	virtual void ApplyCombatDamage(float DamageAmount);

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Health")
	float CurrentHealth = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Combat")
	TObjectPtr<USceneComponent> MuzzlePoint;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Combat")
	TSubclassOf<ARLProjectile> ProjectileClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Combat")
	bool bAutoStartFiring = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Shield")
	TObjectPtr<UStaticMeshComponent> ShieldVisual;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Shield")
	TObjectPtr<USphereComponent> ShieldCollision;

	// Retained for asset compatibility; personal shields do not protect nearby enemies.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deprecated", meta = (DeprecatedProperty, DeprecationMessage = "Shields now protect only their owner; this radius is unused."))
	float ShieldProtectionRadius = 500.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Shield", meta = (ClampMin = "1.0"))
	float ShieldVisualRadius = 99.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Shield")
	FLinearColor ShieldColor = FLinearColor(0.05f, 0.55f, 1.0f, 1.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback")
	TObjectPtr<USoundBase> HitSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback", meta = (ClampMin = "0.0"))
	float HitSoundVolume = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback", meta = (ClampMin = "0.1"))
	float HitSoundPitchMin = 0.94f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback", meta = (ClampMin = "0.1"))
	float HitSoundPitchMax = 1.06f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback")
	TObjectPtr<UMaterialInterface> ShotChargeMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	TObjectPtr<UStaticMesh> DeathEffectShardMesh;

	// Each piece has its pivot at the matching bone, in reference mesh axes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	TMap<FName, TObjectPtr<UStaticMesh>> DeathParts;

	FVector DeathDirection = FVector::ZeroVector;
	bool bBatFinisher = false;
	friend class ARLDummyDebris;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	TObjectPtr<UMaterialInterface> DeathEffectShardMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	FVector DeathEffectShardScale = FVector(0.22f, 0.07f, 0.07f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death", meta = (ClampMin = "1.0"))
	float DeathEffectRadius = 75.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Feedback|Death")
	FLinearColor DeathEffectColor = FLinearColor(1.0f, 0.015f, 0.005f, 1.0f);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Components")
	TObjectPtr<URLHealthComponent> HealthComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Components")
	TObjectPtr<URLEnemyAttackComponent> AttackComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Components")
	TObjectPtr<URLEnemyMovementComponent> EnemyMovementComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Components")
	TObjectPtr<URLEnemyShieldComponent> ShieldComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Components")
	TObjectPtr<URLEnemyFeedbackComponent> FeedbackComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Components")
	TObjectPtr<URLEnemySpawnVisualComponent> SpawnVisualComponent;

private:
	void ResetOptionalCombatComponents();
	uint64 PoolActivationSerial = 0;
	friend class URLEnemyPoolSubsystem;

	void ConfigureEnemyComponents();
	void BeginSpawnPresentation();
	void HandleSpawnFinished();
	void ActivateFromPool(const FTransform& SpawnTransform);
	void DeactivateForPool();
	float ReceiveDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser, bool bBatHit);

	UFUNCTION()
	void HandleHealthChanged(float NewHealth, float NewMaxHealth);
	UFUNCTION()
	void HandleDeath();

	bool bIsPoolActive = true;
	uint32 TutorialAimHits = 0;
	bool bTutorialInvulnerable = false;
	bool bTutorialShieldPractice = false;
	bool bRequiresBatHit = false;
};
