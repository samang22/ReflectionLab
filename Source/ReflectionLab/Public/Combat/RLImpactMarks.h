#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RLImpactMarks.generated.h"

class UDecalComponent;
class UMaterialInterface;

UCLASS()
class REFLECTIONLAB_API URLImpactMarks : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void BeginRoom(ULevel* Level);
	void AddHit(const FHitResult& Hit, bool bReturned);
	void AddBlast(const FVector& Center, float Radius);
	static void TransferSurfaceMarks(USceneComponent& From, USceneComponent* To);
	virtual void Deinitialize() override;

private:
	struct FPool
	{
		TArray<TWeakObjectPtr<UDecalComponent>> Items;
		int32 Next = 0;
		void Clear(bool bDestroy);
	};
	UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Components;
	FPool Hits, Burns;
	TWeakObjectPtr<ULevel> Room;
	TWeakObjectPtr<UMaterialInterface> Material;
	FRandomStream Variation{7128};
	bool Accepts(const UPrimitiveComponent* Surface) const;
	void Place(UPrimitiveComponent& Surface, const FVector& Point, const FVector& Normal, bool bBlast, bool bReturned);
};
