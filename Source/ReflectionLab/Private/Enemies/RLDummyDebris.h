#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RLDummyDebris.generated.h"

enum class ERLEnemyKit : uint8;

// Detached from the enemy so a new pool lease can start while the pieces settle.
UCLASS(NotBlueprintable, Transient)
class ARLDummyDebris : public AActor
{
	GENERATED_BODY()

public:
	ARLDummyDebris();
	bool Scatter(USkeletalMeshComponent& Pose, const TMap<FName, TObjectPtr<UStaticMesh>>& Parts,
		const FVector& Direction);
	virtual void Tick(float DeltaSeconds) override;

private:
	UStaticMeshComponent* Place(UStaticMesh* Mesh, const FTransform& Start);
	void LaunchPieces();
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Afterglow;
	ERLEnemyKit Role{};
	int32 BodyCount = 0;
	FVector Forward = FVector::ForwardVector;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> FinishingFlash;
	FVector LaunchDirection = FVector::ZeroVector;
	FVector Origin = FVector::ZeroVector;
	double HitTime = -1.;
	bool bWaitingForImpact = false;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;

	TArray<FVector> InitialScales;
	float Age = 0.f;
};
