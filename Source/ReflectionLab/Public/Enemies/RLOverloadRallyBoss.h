#pragma once

#include "Enemies/RLEnemyCharacter.h"
#include "RLOverloadRallyBoss.generated.h"

class URLExplosiveBossPresentationComponent;

UCLASS()
class REFLECTIONLAB_API ARLOverloadRallyBoss : public ARLEnemyCharacter
{
	GENERATED_BODY()

public:
	ARLOverloadRallyBoss();
	void StartRallyEncounter(URLProjectileDefinitionDataAsset* Definition);
	void StopRallyEncounter();
	bool IsExposed() const { return bRallyActive && bExposed; }
	int32 GetOverloadCount() const { return OverloadCount; }
	int32 GetRequiredReturns() const { return FMath::Max(1, RequiredReturns); }
	virtual void Tick(float DeltaSeconds) override;
	virtual bool TryHandleReflectedProjectile(ARLProjectile& Projectile) override;

protected:
	virtual void Die() override;

private:
	void LaunchRallyShot(APawn& Player);
	bool HasLiveRallyShot() const;
	void RefreshShieldTint();

	UPROPERTY(VisibleAnywhere, Category="Rally")
	TObjectPtr<URLExplosiveBossPresentationComponent> StaggerPresentation;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	int32 RequiredReturns = 3;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float OpeningSpeed = 680.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float MaximumReturnSpeed = 1350.0f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="1"))
	float ReturnSpeedMultiplier = 1.25f;
	UPROPERTY(EditDefaultsOnly, Category="Rally", meta=(ClampMin="0.1"))
	float ExposedSeconds = 4.5f;
	UPROPERTY(Transient)
	TObjectPtr<URLProjectileDefinitionDataAsset> RallyDefinition;
	TWeakObjectPtr<ARLProjectile> RallyShot;
	uint64 RallyShotSerial = 0;
	float NextActionTime = 0.0f;
	float PendingSpeed = 0.0f;
	int32 OverloadCount = 0;
	bool bRallyActive = false;
	bool bExposed = false;
};
