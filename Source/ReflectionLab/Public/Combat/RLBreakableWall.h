#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLBreakableWall.generated.h"

class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;

DECLARE_MULTICAST_DELEGATE(FRLBreakableWallBroken);

UCLASS(Blueprintable, meta = (DisplayName = "RL Breakable Wall"))
class REFLECTIONLAB_API ARLBreakableWall : public AActor
{
	GENERATED_BODY()

public:
	ARLBreakableWall();
	void HitByNormalProjectile(const FVector& ImpactLocation);
	virtual void HitByExplosion(const FVector& ExplosionLocation);
	void RestoreHealth();
	void RecordBombResult();
	int32 GetRemainingHealth() const { return RemainingHealth; }
	UStaticMeshComponent* GetWallMesh() const { return WallMesh; }
	virtual UPrimitiveComponent* GetCollisionComponent() const;
	void SetRequiresExplosion(bool bRequired) { bRequiresExplosion = bRequired; }
	bool RequiresExplosion() const { return bRequiresExplosion; }
	FRLBreakableWallBroken OnBroken;

protected:
	virtual void BeginPlay() override;
	virtual int32 GetMaxHealth() const { return BlastDamage; }

private:
	void ApplyHit(int32 Damage, const FVector& HitLocation);
	void PlayDebris(const FVector& Location, bool bBroken);

	static constexpr int32 BlastDamage = 10;

	UPROPERTY(VisibleAnywhere, Category = "Wall")
	TObjectPtr<UStaticMeshComponent> WallMesh;

	UPROPERTY(VisibleAnywhere, Category = "Wall")
	TObjectPtr<UInstancedStaticMeshComponent> DamageCracks;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Wall")
	int32 RemainingHealth = BlastDamage;
	int32 MissedBombs = 0;

	UPROPERTY(EditAnywhere, Category = "Wall")
	bool bRequiresExplosion = false;

};
