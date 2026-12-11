#pragma once

#include "Engine/TargetPoint.h"
#include "RLRoomCameraBounds.generated.h"

class UBoxComponent;

UCLASS()
class REFLECTIONLAB_API ARLRoomCameraBounds : public ATargetPoint
{
	GENERATED_BODY()

public:
	explicit ARLRoomCameraBounds(const FObjectInitializer& ObjectInitializer);

	static constexpr float HalfExtentPerScale = 100.0f;

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBoxComponent> BoundsPreview;
#endif
};
