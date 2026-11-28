#include "Framework/RLRoomLevelScriptActor.h"

#if WITH_EDITOR
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#endif

void ARLRoomLevelScriptActor::BeginPlay()
{
	Super::BeginPlay();
#if WITH_EDITOR
	UWorld* World = GetWorld();
	if (World && World->WorldType == EWorldType::PIE && GetLevel() == World->PersistentLevel)
	{
		if (auto* Mode = World->GetAuthGameMode<ARLGameModeBase>()) { Mode->StartRoomPreview(); }
	}
#endif
}
