#include "Framework/GameMode/RLGameModeBase.h"

bool ARLGameModeBase::IsRoomPreview() const
{
#if WITH_EDITOR
	return PIEStartingRoundIndex != INDEX_NONE;
#else
	return false;
#endif
}

#if WITH_EDITOR
#include "Enemies/RLEnemySpawner.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Level.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "Framework/RLLinearChamberComponent.h"
#include "TimerManager.h"

void ARLGameModeBase::StartRoomPreview()
{
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::PIE || !IsLinearCampaign() || IsRoomPreview()) { return; }

	const FString PackageName = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	PIEStartingRoundIndex = RunDefinition->Rounds.IndexOfByPredicate([&PackageName](const FRLRoundDefinition& Round)
	{
		return Round.RoomLevel.ToSoftObjectPath().GetLongPackageName() == PackageName;
	});
	if (!IsRoomPreview()) { return; }

	SetupRoomPreviewActors();
	LinearChamber->UsePreviewRoom(RunDefinition->Rounds, PIEStartingRoundIndex);
	if (!GetWorldTimerManager().TimerExists(CountdownTimerHandle))
	{
		CountdownTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartRun);
	}
}

void ARLGameModeBase::SetupRoomPreviewActors()
{
	const UWorld* MainWorld = LoadObject<UWorld>(nullptr, TEXT("/Game/ReflectionLab/Maps/Main.Main"));
	if (!MainWorld || !MainWorld->PersistentLevel) { return; }

	UWorld* World = GetWorld();
	const UClass* SharedActorTypes[] = {
		ARLEnemySpawner::StaticClass(), ADirectionalLight::StaticClass(),
		ASkyLight::StaticClass(), APostProcessVolume::StaticClass()
	};
	for (const UClass* SharedType : SharedActorTypes)
	{
		const bool bAlreadyPlaced = World->PersistentLevel->Actors.ContainsByPredicate([SharedType](const AActor* Actor)
		{
			return IsValid(Actor) && Actor->IsA(SharedType);
		});
		if (bAlreadyPlaced) { continue; }

		for (AActor* Template : MainWorld->PersistentLevel->Actors)
		{
			if (!IsValid(Template) || !Template->IsA(SharedType)) { continue; }
			FActorSpawnParameters Params;
			Params.Template = Template;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			World->SpawnActor<AActor>(Template->GetClass(), Template->GetActorTransform(), Params);
		}
	}
}
#endif
