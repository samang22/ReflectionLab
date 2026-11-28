#pragma once

#include "Engine/LevelScriptActor.h"
#include "RLRoomLevelScriptActor.generated.h"

UCLASS(Blueprintable)
class REFLECTIONLAB_API ARLRoomLevelScriptActor : public ALevelScriptActor
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
};
