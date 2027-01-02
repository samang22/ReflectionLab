#pragma once

#include "CoreMinimal.h"

class ARLPlayerCharacter;
class ARLProjectile;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

namespace RLRallyLane
{
	// Checks the two paths separately. Reaching a marker must also let the player intercept the shot.
	TOptional<FVector> FindTarget(const ARLPlayerCharacter& Hero, const ARLProjectile& Shot,
		const FVector& Origin, double Offset, double FirstSide);
	void Show(AActor& Owner, UStaticMesh& Mesh, UMaterialInterface& Material,
		const FVector& From, const FVector& Target, TObjectPtr<UInstancedStaticMeshComponent>& Guide);
}
