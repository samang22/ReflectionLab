#include "Framework/RLLinearChamberComponent.h"
#include "Player/Components/RLRunRewardComponent.h"
#include "Framework/RLCampaignVera.h"
#include "Framework/RLPlaytest.h"
#include "Enemies/RLEnemySpawner.h"
#include "Enemies/Components/RLAssaultEnemyComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLMirrorEnemyComponent.h"
#include "Enemies/Components/RLBossSummonVisualComponent.h"
#include "Materials/MaterialInterface.h"
#include "Combat/RLImpactMarks.h"
#include "Combat/RLBreakableWall.h"
#include "Combat/RLEnergyCanister.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Data/RLBossLaserDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Enemies/RLOverloadRallyBoss.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Enemies/RLFixedTurret.h"
#include "Framework/RLRoomCameraBounds.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/TriggerBox.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Player/Components/RLHealthComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"

namespace
{
	constexpr float BeatSeconds = 1.0f;
	constexpr float RhythmSpeed = 1500.0f;
	constexpr float NormalSourceX = 850.0f;
	constexpr float DangerSourceY = -640.0f;
	const FName DeployableMirrorTag(TEXT("DeployableMirror"));
	const FName EarlyMirrorTag(TEXT("DeployableMirrorEarly"));
	const FName ExitMirrorTag(TEXT("DeployableMirrorExit"));
	const FName MirrorGuideTag(TEXT("DeployableMirrorGuide"));
	constexpr float MirrorLift = 200.0f;
	constexpr float MirrorGuideLead = 1.1f;
	constexpr float EarlyMirrorStart = 0.85f;
	constexpr float LateMirrorStart = 0.65f;
	constexpr float MirrorTravel = 0.6f;
	constexpr float ChamberMirrorLowerDuration = 0.45f;

	// Only the lamps and emissive inserts switch. The housings stay in the level.
	void SetTwinBayLights(const ULevel* Level, FName ActiveBank)
	{
		if (!Level) { return; }
		static const FName LightTag(TEXT("RL.TwinBayLight"));
		for (AActor* Actor : Level->Actors)
		{
			if (IsValid(Actor) && Actor->ActorHasTag(LightTag))
			{
				Actor->SetActorHiddenInGame(ActiveBank.IsNone() || !Actor->ActorHasTag(ActiveBank));
			}
		}
	}
}

URLLinearChamberComponent::URLLinearChamberComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FClassFinder<ARLProjectile> Projectile(
		TEXT("/Game/ReflectionLab/Gameplay/Projectiles/BP_RLProjectile"));
	static ConstructorHelpers::FObjectFinder<URLProjectileDefinitionDataAsset> Normal(
		TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_Normal.DA_Projectile_Normal"));
	static ConstructorHelpers::FObjectFinder<URLProjectileDefinitionDataAsset> Explosive(
		TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_Explosive.DA_Projectile_Explosive"));
	static ConstructorHelpers::FObjectFinder<URLProjectileDefinitionDataAsset> Danger(
		TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_DelayedExplosive.DA_Projectile_DelayedExplosive"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Warning(TEXT("/Game/ReflectionLab/Art/Materials/Enemies/M_RobotSummonMarker"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Charge(TEXT("/Game/ReflectionLab/Art/Materials/Enemies/M_BossChargeDecal"));
	WarningMaterial = Warning.Object;
	ChargeMaterial = Charge.Object;
	ProjectileClass = Projectile.Class;
	NormalShot = Normal.Object;
	ExplosiveShot = Explosive.Object;
	DangerShot = Danger.Object;
}

AStaticMeshActor* URLLinearChamberComponent::AddPanel(const FVector& Offset, const FVector& Size, bool bBlock,
	UMaterialInterface* Material)
{
	auto* Panel = GetWorld()->SpawnActor<AStaticMeshActor>(Origin + Offset, FRotator::ZeroRotator);
	if (!Panel) { return nullptr; }
	auto* Mesh = Panel->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	if (!Material)
	{
		Material = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/ReflectionLab/Art/Materials/World/M_LabWallPanels.M_LabWallPanels"));
	}
	if (Material) { Mesh->SetMaterial(0, Material); }
	Mesh->SetVisibility(true);
	Mesh->SetCollisionProfileName(bBlock ? TEXT("BlockAll") : TEXT("NoCollision"));
	Mesh->SetCanEverAffectNavigation(false);
	Panel->SetActorScale3D(Size / 100.0f);
	return Panel;
}

namespace
{
	AActor* FindTaggedActor(const ULevel* Level, FName Tag)
	{
		if (!Level) { return nullptr; }
		for (AActor* Actor : Level->Actors)
		{
			if (IsValid(Actor) && Actor->ActorHasTag(Tag)) { return Actor; }
		}
		return nullptr;
	}

	bool IsInsideChamberEntry(const AActor* Actor, const APawn* Player)
	{
		const auto* Entry = Cast<ATriggerBox>(Actor);
		const auto* Box = Entry ? Cast<UBoxComponent>(Entry->GetCollisionComponent()) : nullptr;
		if (!Player || !Box) { return false; }
		const FVector Position = Box->GetComponentTransform().InverseTransformPosition(Player->GetActorLocation()).GetAbs();
		const FVector Extent = Box->GetUnscaledBoxExtent();
		return Position.X <= Extent.X && Position.Y <= Extent.Y && Position.Z <= Extent.Z;
	}

	// Read authored transforms before streaming registers components in the game world.
	bool ReadConnectionFrame(const ULevel* Level, FName Tag, bool bDoor, FTransform& Out)
	{
		const AActor* Anchor = nullptr;
		if (!Level) { return false; }
		for (const AActor* Actor : Level->Actors)
		{
			if (!IsValid(Actor) || !Actor->ActorHasTag(Tag)) { continue; }
			if (Anchor) { UE_LOG(LogTemp, Error, TEXT("Duplicate %s in %s"), *Tag.ToString(), *Level->GetPathName()); return false; }
			Anchor = Actor;
		}
		if (!Anchor || !Anchor->GetRootComponent())
		{
			UE_LOG(LogTemp, Error, TEXT("Missing %s in %s"), *Tag.ToString(), *Level->GetPathName());
			return false;
		}
		const USceneComponent* Root = Anchor->GetRootComponent();
		FTransform Frame = Root->GetRelativeTransform();
		for (const USceneComponent* Parent = Root->GetAttachParent(); Parent; Parent = Parent->GetAttachParent())
		{
			Frame *= Parent->GetRelativeTransform();
		}
		FVector Location = Frame.GetLocation();
		if (bDoor)
		{
			const auto* Mesh = Cast<UStaticMeshComponent>(Root);
			if (!Mesh || !Mesh->GetStaticMesh()) { return false; }
			const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
			const FVector Center = Box.GetCenter();
			Location = Frame.TransformPosition(FVector(Center.X, Center.Y, Box.Min.Z));
		}
		Out = FTransform(FRotator(0, Frame.Rotator().Yaw, 0), Location);
		return true;
	}

#if WITH_EDITOR
	bool CombatAreasOverlap(const AActor& A, const AActor& B)
	{
		const auto RadiusOnAxis = [](const AActor& Bounds, const FVector& Axis)
		{
			const FVector Extent = Bounds.GetActorScale3D().GetAbs() * 100;
			return Extent.X * FMath::Abs(Bounds.GetActorForwardVector().Dot(Axis))
				+ Extent.Y * FMath::Abs(Bounds.GetActorRightVector().Dot(Axis));
		};
		const FVector Delta = A.GetActorLocation() - B.GetActorLocation();
		for (const FVector& Axis : {A.GetActorForwardVector(), A.GetActorRightVector(),
			B.GetActorForwardVector(), B.GetActorRightVector()})
		{
			if (FMath::Abs(Delta.Dot(Axis)) + 1 >= RadiusOnAxis(A, Axis) + RadiusOnAxis(B, Axis)) { return false; }
		}
		return true;
	}
#endif
}

ERLCampaignRoomLoad URLLinearChamberComponent::LoadRooms(const TArray<FRLRoundDefinition>& Rounds)
{
	if (Rounds.IsEmpty()) { return ERLCampaignRoomLoad::Failed; }
	const bool bPreview = Rounds.IsValidIndex(PreviewRoomIndex);
	const int32 FirstIndex = bPreview ? PreviewRoomIndex : 0;
	if (RoomLevels.IsEmpty())
	{
		UWorld* World = GetWorld();
		const auto LoadHidden = [World](const TSoftObjectPtr<UWorld>& Asset, bool& bLoaded)
		{
			ULevelStreamingDynamic::FLoadLevelInstanceParams Params(World,
				Asset.ToSoftObjectPath().GetLongPackageName(), FTransform::Identity);
			Params.bInitiallyVisible = false;
			return ULevelStreamingDynamic::LoadLevelInstance(Params, bLoaded);
		};
		RoomLevels.SetNum(Rounds.Num());
		ConnectorLevels.SetNum(Rounds.Num());
		RoomStates.Init(ERLCampaignRoomState::Inactive, Rounds.Num());
		RoomCameraLengths.SetNumZeroed(Rounds.Num());
		for (int32 Index = FirstIndex; Index < Rounds.Num(); ++Index)
		{
			const auto& Round = Rounds[Index];
			bool bRoomLoaded = Index == PreviewRoomIndex;
			if (!bRoomLoaded)
			{
				RoomLevels[Index] = LoadHidden(Round.RoomLevel, bRoomLoaded);
			}
			RoomCameraLengths[Index] = Round.RoomCameraArmLength;
			bool bConnectorLoaded = Index == Rounds.Num() - 1;
			if (!bConnectorLoaded)
			{
				ConnectorLevels[Index] = LoadHidden(Round.ExitConnectorLevel, bConnectorLoaded);
			}
			if (!bRoomLoaded || !bConnectorLoaded)
			{
				UE_LOG(LogTemp, Error, TEXT("Cannot load campaign room or connector for round %d."), Index + 1);
			}
		}
		World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
		FTransform RoomPlacement(bPreview ? FVector::ZeroVector : Rounds[FirstIndex].RoomWorldOffset);
		for (int32 Index = FirstIndex; Index < Rounds.Num(); ++Index)
		{
			const ULevel* Room = GetRoomLevel(Index);
			if (!Room) { return ERLCampaignRoomLoad::Failed; }
			if (auto* Stream = RoomLevels[Index].Get()) { Stream->LevelTransform = RoomPlacement; }
			if (Index + 1 == Rounds.Num()) { break; }
			auto* Corridor = ConnectorLevels[Index].Get();
			FTransform Exit, Start, End, Entrance;
			if (!Corridor || !ReadConnectionFrame(Room, TEXT("CampaignExit"), true, Exit) ||
				!ReadConnectionFrame(Corridor->GetLoadedLevel(), TEXT("ConnectorStart"), false, Start) ||
				!ReadConnectionFrame(Corridor->GetLoadedLevel(), TEXT("ConnectorEnd"), false, End) ||
				!ReadConnectionFrame(GetRoomLevel(Index + 1), TEXT("CampaignEntrance"), true, Entrance))
			{
				return ERLCampaignRoomLoad::Failed;
			}
			Corridor->LevelTransform = Start.Inverse() * Exit * RoomPlacement;
			RoomPlacement = Entrance.Inverse() * End * Corridor->LevelTransform;
		}
		for (auto& Room : RoomLevels) { if (Room) { Room->SetShouldBeVisible(true); } }
		for (auto& Connector : ConnectorLevels) { if (Connector) { Connector->SetShouldBeVisible(true); } }
		World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
	}
	if (RoomLevels.Num() != Rounds.Num()) { return ERLCampaignRoomLoad::Failed; }
	const auto IsFailed = [](const ULevelStreamingDynamic* Level)
	{
		return !Level || Level->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad;
	};
	bool bVisible = true;
	for (int32 Index = FirstIndex; Index < RoomLevels.Num(); ++Index)
	{
		const bool bStreamedRoom = Index != PreviewRoomIndex;
		const bool bHasNext = Index + 1 < RoomLevels.Num();
		if ((bStreamedRoom && IsFailed(RoomLevels[Index])) || (bHasNext && IsFailed(ConnectorLevels[Index])))
		{
			UE_LOG(LogTemp, Error, TEXT("Campaign streaming failed for round %d."), Index + 1);
			return ERLCampaignRoomLoad::Failed;
		}
		bVisible &= (!bStreamedRoom || RoomLevels[Index]->IsLevelVisible()) &&
			(!bHasNext || ConnectorLevels[Index]->IsLevelVisible());
	}
	// Actor registration can continue on later frames when rendering is active.
	if (!bVisible) { return ERLCampaignRoomLoad::Loading; }

#if WITH_EDITOR
	TArray<const AActor*> PreviousCombatAreas;
#endif
	for (int32 Index = FirstIndex; Index < RoomLevels.Num(); ++Index)
	{
		const ULevel* Room = GetRoomLevel(Index);
		const bool bHasNext = Index + 1 < RoomLevels.Num();
		if (!FindTaggedActor(Room, TEXT("RoomRoot")) || !FindTaggedActor(Room, TEXT("RoomBounds")) ||
			!FindTaggedActor(Room, TEXT("PlayerSpawnPoint")) || !FindTaggedActor(Room, TEXT("BossSpawnPoint")) ||
			!FindTaggedActor(Room, TEXT("EntrancePoint")) || !FindTaggedActor(Room, TEXT("EntranceDoor")) ||
			(bHasNext && (!FindTaggedActor(Room, TEXT("ExitPoint")) || !FindTaggedActor(Room, TEXT("ExitDoor")))))
		{
			UE_LOG(LogTemp, Error, TEXT("Missing authored room markers, door or connector in campaign round %d."), Index + 1);
			return ERLCampaignRoomLoad::Failed;
		}
#if WITH_EDITOR
		TArray<const AActor*> Areas{FindTaggedActor(Room, TEXT("RoomBounds"))};
		for (int32 Stage = 0; Stage < Rounds[Index].GetChamberApproachCount(); ++Stage)
		{
			const FName Tag = Rounds[Index].GetChamberApproach(Stage).GetRoomTag(TEXT("Bounds"));
			if (const AActor* Area = FindTaggedActor(Room, Tag)) { Areas.Add(Area); }
		}
		for (const AActor* Area : Areas)
		{
			for (const AActor* Other : PreviousCombatAreas)
			{
				if (CombatAreasOverlap(*Area, *Other))
				{
					UE_LOG(LogTemp, Warning, TEXT("Campaign combat areas overlap: %s and %s"), *Other->GetPathName(), *Area->GetPathName());
				}
			}
		}
		PreviousCombatAreas.Append(Areas);
#endif
		SetDoor(Index, TEXT("EntranceDoor"), false);
		SetDoor(Index, TEXT("ExitDoor"), false);
		for (AActor* Actor : Room->Actors)
		{
			if (IsValid(Actor) && (Actor->ActorHasTag(DeployableMirrorTag) || Actor->ActorHasTag(MirrorGuideTag)))
			{
				Actor->SetActorEnableCollision(false);
				Actor->SetActorHiddenInGame(true);
			}
		}
		RoomStates[Index] = ERLCampaignRoomState::Inactive;
	}
	// Main also hosts the old standalone arena. It must not obstruct streamed rooms
	// as the route grows back towards the world origin. Keep preview rooms untouched.
	if (!bPreview)
	{
		static const FName LegacyArenaTag(TEXT("RL.LegacyArena"));
		for (AActor* Actor : GetWorld()->PersistentLevel->Actors)
		{
			if (IsValid(Actor) && Actor->ActorHasTag(LegacyArenaTag))
			{
				Actor->SetActorEnableCollision(false);
				Actor->SetActorHiddenInGame(true);
			}
		}
	}
	ActiveRoomIndex = INDEX_NONE;
	ProjectilePlayArea = FBox2D(ForceInit);
	return ERLCampaignRoomLoad::Ready;
}

ULevel* URLLinearChamberComponent::GetRoomLevel(int32 Index) const
{
	if (PreviewRoomIndex != INDEX_NONE && Index == PreviewRoomIndex) { return GetWorld()->PersistentLevel; }
	return RoomLevels.IsValidIndex(Index) && RoomLevels[Index] ? RoomLevels[Index]->GetLoadedLevel() : nullptr;
}

ULevel* URLLinearChamberComponent::GetActiveLevel() const
{
	return GetRoomLevel(ActiveRoomIndex);
}

const AActor* URLLinearChamberComponent::FindRoomMarker(FName Tag) const
{
	return FindTaggedActor(GetActiveLevel(), Tag);
}

AActor* URLLinearChamberComponent::FindMutableRoomMarker(FName Tag)
{
	return FindTaggedActor(GetActiveLevel(), Tag);
}

bool URLLinearChamberComponent::PrepareRoom(int32 Index, bool bArrivedOnFoot)
{
	if (!RoomStates.IsValidIndex(Index) || (bArrivedOnFoot && RoomStates[Index] != ERLCampaignRoomState::Ready))
	{
		return false;
	}
	if (RoomStates.IsValidIndex(ActiveRoomIndex) && ActiveRoomIndex != Index)
	{
		RoomStates[ActiveRoomIndex] = ERLCampaignRoomState::Completed;
	}

	ResetMirrorDeployment();
	ActiveRoomIndex = Index;
	BossRoomEntry.Reset();
	const AActor* Root = FindRoomMarker(TEXT("RoomRoot"));
	const AActor* Bounds = FindRoomMarker(TEXT("RoomBounds"));
	if (!Root || !Bounds) { return false; }
	Origin = Root->GetActorLocation();
	ApplyProjectileBounds(*Bounds);
	SetDoor(Index, TEXT("EntranceDoor"), false, bArrivedOnFoot);
	SetDoor(Index, TEXT("ExitDoor"), false);
	RoomStates[Index] = ERLCampaignRoomState::Ready;
	ApplyRoomCamera(RoomCameraLengths[Index], FindRoomMarker(TEXT("CameraBounds")));
	for (AActor* Actor : GetActiveLevel()->Actors)
	{
		if (!IsValid(Actor)) { continue; }
		if (auto* Wall = Cast<ARLProjectileMirrorWall>(Actor); Wall && Wall->ActorHasTag(DeployableMirrorTag))
		{
			ChamberMirrors.Add({Wall, Wall->GetActorLocation()});
			Wall->SetActorEnableCollision(false);
			Wall->SetActorHiddenInGame(true);
		}
		if (Actor->ActorHasTag(MirrorGuideTag))
		{
			ChamberMirrorGuides.Add(Actor);
			Actor->SetActorHiddenInGame(true);
		}
	}
	// Cycle around the arena independently of the level's actor serialization order.
	ChamberMirrors.Sort([this](const FChamberMirror& A, const FChamberMirror& B)
	{
		const FVector First = A.RaisedLocation - Origin;
		const FVector Second = B.RaisedLocation - Origin;
		return FMath::Atan2(First.Y, First.X) < FMath::Atan2(Second.Y, Second.X);
	});
	UE_LOG(LogTemp, Display, TEXT("Campaign room ready: round %d at %s."), Index + 1, *Origin.ToCompactString());
	return true;
}

void URLLinearChamberComponent::ApplyProjectileBounds(const AActor& Bounds)
{
	GetWorld()->GetSubsystem<URLImpactMarks>()->BeginRoom(Bounds.GetLevel());
	const FVector2D Center(Bounds.GetActorLocation());
	const FVector2D Extent = FVector2D(Bounds.GetActorScale3D().GetAbs()) * 100.0;
	ProjectilePlayArea = FBox2D(Center - Extent, Center + Extent).ExpandBy(160.0);
}

bool URLLinearChamberComponent::PrepareApproachRoom(const FRLRoundDefinition& Round, int32 Index, bool bStartAtBoss, bool bResetRoute)
{
	const auto& Approach = Round.GetChamberApproach(Index);
	const AActor* Bounds = FindRoomMarker(Approach.GetRoomTag(TEXT("Bounds")));
	auto* Entry = Cast<ATriggerBox>(FindTaggedActor(GetActiveLevel(), TEXT("BossRoomEntry")));
	const ULevel* Level = GetActiveLevel();
	if (!Level || !Bounds || !FindRoomMarker(Approach.GetRoomTag(TEXT("ExitDoor"))) || !Entry ||
		(Index == 0 && !FindRoomMarker(Approach.GetRoomTag(TEXT("PlayerSpawn")))))
	{
		UE_LOG(LogTemp, Error, TEXT("Approach %s is missing its bounds, exit, player spawn, or boss entry."),
			*Approach.RoomTagPrefix.ToString());
		return false;
	}
	BossRoomEntry = Entry;
	if (Index == 0 || bResetRoute)
	{
		for (int32 Room = 0; Room < Round.GetChamberApproachCount(); ++Room)
		{
			const auto& Stage = Round.GetChamberApproach(Room);
			if (Room > 0 && !Cast<ATriggerBox>(GetApproachRoomEntry(Stage)))
			{
				UE_LOG(LogTemp, Error, TEXT("Approach %s is missing its entry trigger."), *Stage.RoomTagPrefix.ToString());
				return false;
			}
			SetDoor(ActiveRoomIndex, Stage.GetRoomTag(TEXT("ExitDoor")), false);
			SetDoor(ActiveRoomIndex, Stage.GetRoomTag(TEXT("CorridorEndDoor")), false);
			SetApproachCombatEnabled(Stage, false);
			if (auto* Wall = Cast<ARLBreakableWall>(FindMutableRoomMarker(Stage.GetRoomTag(TEXT("RequiredWall")))))
			{
				Wall->RestoreHealth();
			}
		}
	}
	if (bStartAtBoss) { return PrepareBossRoom(false); }
	VeraWall = Cast<ARLBreakableWall>(FindMutableRoomMarker(Approach.GetRoomTag(TEXT("RequiredWall"))));
	SetDoor(ActiveRoomIndex, TEXT("BossRoomDoor"), false);
	ApplyProjectileBounds(*Bounds);
	RoomCamera.SetRallyApproach(Approach.Rule == ERLChamberApproachRule::Rally);
	const float* DistanceMultiplier = ApproachCameraDistanceMultipliers.Find(Approach.RoomTagPrefix);
	ApplyRoomCamera(0.0f, FindRoomMarker(Approach.GetRoomTag(TEXT("CameraBounds"))), DistanceMultiplier ? *DistanceMultiplier : 1.0f,
		FindRoomMarker(Approach.GetRoomTag(TEXT("CombatCameraFrame"))));
	return true;
}

bool URLLinearChamberComponent::GatherApproachSpawns(const FRLChamberApproachDefinition& Approach,
	TArray<FRLChamberApproachSpawn>& OutSpawns) const
{
	if (Approach.Rule == ERLChamberApproachRule::CrossReturnRelay)
	{
		auto Opening = Approach;
		Opening.Rule = ERLChamberApproachRule::CrossReturn;
		Opening.RoomTagPrefix = Approach.GetRoomTag(TEXT("Relay"));
		return GatherApproachSpawns(Opening, OutSpawns);
	}
	const ULevel* Level = GetActiveLevel();
	if (!Level) { return false; }
	const FName EnemyTag = Approach.GetSpawnTag(TEXT("EnemySpawn"));
	const FName RobotTag = Approach.GetSpawnTag(TEXT("RobotSpawn"));
	const FName ReceiverTag = Approach.GetSpawnTag(TEXT("CrossReceiver"));
	const FName SourceTag = Approach.GetSpawnTag(TEXT("CrossSource"));
	const bool bCrossReturn = Approach.bEnabled && Approach.Rule == ERLChamberApproachRule::CrossReturn;
	const bool bHasSpecialClass = Approach.bEnabled && Approach.SpecialEnemyClass;
	const AActor* Receiver = nullptr;
	const AActor* Source = nullptr;
	TArray<const AActor*> Regular;
	TArray<const AActor*> Special;
	for (const AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor)) { continue; }
		const bool bReceiver = bCrossReturn && Actor->ActorHasTag(ReceiverTag);
		const bool bSource = bCrossReturn && Actor->ActorHasTag(SourceTag);
		if (bReceiver || bSource)
		{
			const AActor*& Role = bReceiver ? Receiver : Source;
			if (Role || (bReceiver && bSource))
			{
				UE_LOG(LogTemp, Error, TEXT("Approach %s needs distinct CrossReceiver and CrossSource points, one per role."),
					*Approach.RoomTagPrefix.ToString());
				return false;
			}
			Role = Actor;
		}
		else if (bHasSpecialClass && Actor->ActorHasTag(RobotTag)) { Special.Add(Actor); }
		else if (Actor->ActorHasTag(EnemyTag)) { Regular.Add(Actor); }
	}

	OutSpawns.Reset();
	if (bCrossReturn && (Receiver || Source || !Regular.IsEmpty() || !Special.IsEmpty()))
	{
		if (!Receiver || !Source)
		{
			UE_LOG(LogTemp, Error, TEXT("Approach %s is missing a CrossReceiver or CrossSource spawn point."),
				*Approach.RoomTagPrefix.ToString());
			return false;
		}
		OutSpawns.Add({Receiver->GetActorTransform()});
		OutSpawns.Add({Source->GetActorTransform()});
	}
	const auto ByName = [](const AActor& A, const AActor& B) { return A.GetFName().LexicalLess(B.GetFName()); };
	Special.Sort(ByName);
	Regular.Sort(ByName);
	for (const AActor* Actor : Special) { OutSpawns.Add({Actor->GetActorTransform(), true, Actor}); }
	for (const AActor* Actor : Regular) { OutSpawns.Add({Actor->GetActorTransform(), false, Actor}); }
	return true;
}

void URLLinearChamberComponent::ResetReinforcements()
{
	LastBankGroup.Reset();
	GridCells.Reset();
	FinalGridReserve.Reset();
	GridWave = INDEX_NONE;
	GridStage = 0;
	CrossfireAttacks.Reset();
	NextCrossfireStart = 0.;
	BankStage = 0;
	LastBlockingGuard.Reset();
	LastBankAttempt.Invalidate();
	MissedBanks = 0;
	BankSniperIndex = 0;
	BreachGroup.Reset();
	ReserveGroup.Reset();
	SpawnAt = -1;
	NextCharge = 0;
	if (IsValid(SpawnWarnings)) { SpawnWarnings->GetOwner()->Destroy(); }
	SpawnWarnings = nullptr;
}

void URLLinearChamberComponent::PrepareBankRoom(TArray<FRLChamberApproachSpawn>& Spawns)
{
	ResetReinforcements();
	BankStage = 1;
	Spawns.RemoveAll([this](const FRLChamberApproachSpawn& Spawn)
	{
		const auto* Marker = Spawn.Marker.Get();
		if (!Marker) { return false; }
		if (Marker->ActorHasTag(TEXT("RL.BankReserve1"))) { ReserveGroup.Add(Spawn); }
		else if (Marker->ActorHasTag(TEXT("RL.BankReserve2"))) { LastBankGroup.Add(Spawn); }
		else { return false; }
		return true;
	});
}

void URLLinearChamberComponent::ObserveBankAttempt(const FGuid& Attempt, const ARLProjectile& Shot,
	APawn* Target, APawn* BlockingGuard)
{
	if (!BankStage || !Attempt.IsValid()) { return; }
	if (Target)
	{
		// A successful pellet takes precedence over misses from the same swing.
		LastBankAttempt = Attempt;
		LastBlockingGuard.Reset();
		MissedBanks = 0;
		if (Shot.GetPlayerRicochets() > 0 && Shot.GetVelocity().Dot(Target->GetActorForwardVector()) > 0. &&
			Target->FindComponentByTag<UStaticMeshComponent>(TEXT("RL.FixedGuard")))
		{
			URLCampaignVera::Cue(this, TEXT("R02Bank"));
		}
		return;
	}
	if (LastBankAttempt == Attempt) { return; }
	LastBankAttempt = Attempt;
	if (BlockingGuard && LastBlockingGuard.Get() == BlockingGuard)
	{
		URLCampaignVera::Cue(this, TEXT("R02Front"));
	}
	LastBlockingGuard = BlockingGuard;
	if (Shot.WasAimedReturn() || BlockingGuard || !Shot.GetPlayerRicochets()) { MissedBanks = 0; }
	else if (++MissedBanks == 2) { URLCampaignVera::Cue(this, TEXT("R02Precision")); }
}

void URLLinearChamberComponent::ConfigureBankEnemy(ARLEnemyCharacter& Enemy, const AActor* Marker,
	URLProjectileDefinitionDataAsset* Shot, int32 ReserveIndex)
{
	const bool bCrossfire = Marker && (Marker->ActorHasTag(TEXT("BankCrossfireEnemySpawn")) ||
		URLMirrorEnemyComponent::IsControlSpawn(*Marker));
	if (bCrossfire)
	{
		// Pool reuse must not inherit a previous role's timing.
		CrossfireAttacks.RemoveAll([&Enemy](const FCrossfireAttack& Entry)
		{
			return !Entry.Enemy.IsValid() || Entry.Enemy.Get() == &Enemy || !Entry.Enemy->IsPoolActive();
		});
		auto& Entry = CrossfireAttacks.AddDefaulted_GetRef();
		Entry.Enemy = &Enemy;
		if (ReserveIndex >= 0) { Entry.AvailableAt = GetWorld()->GetTimeSeconds() + 0.8 + 0.30 * ReserveIndex; }
		Enemy.FindComponentByClass<URLEnemyAttackComponent>()->SetCrossfireRoom(this);
	}
	if (Marker && Marker->ActorHasTag(TEXT("RL.BankCharger")))
	{
		ConfigureAssaultEnemy(Enemy, Marker, 0);
	}
	else if (Marker && URLMirrorEnemyComponent::WantsRole(*Marker))
	{
		auto* Role = NewObject<URLMirrorEnemyComponent>(&Enemy);
		Role->RegisterComponent();
		Role->Configure(*Marker, Shot, BankSniperIndex % 2, this);
		if (Role->IsBankSniper()) { ++BankSniperIndex; }
	}
	else
	{
		Enemy.FindComponentByClass<URLEnemyMovementComponent>()->EnablePracticeStrafe();
		if (Marker && !bCrossfire)
		{
			Enemy.FindComponentByClass<URLEnemyAttackComponent>()->EnableBankRings();
		}
	}
}

void URLLinearChamberComponent::SplitReinforcements(TArray<FRLChamberApproachSpawn>& Spawns, int32 GridWaveIndex)
{
	ResetReinforcements();
	GridWave = GridWaveIndex;
	Spawns.RemoveAll([this](const FRLChamberApproachSpawn& Spawn)
	{
		const AActor* Marker = Spawn.Marker.Get();
		if (!Marker) { return false; }
		if (Marker->ActorHasTag(TEXT("RL.Breach"))) { BreachGroup.Add(Spawn); }
		else if (GridWave == 3 && Marker->ActorHasTag(TEXT("RL.GridFinal"))) { FinalGridReserve.Add(Spawn); }
		else if (Marker->ActorHasTag(TEXT("RL.Reinforce"))) { ReserveGroup.Add(Spawn); }
		else { return false; }
		return true;
	});
}

bool URLLinearChamberComponent::ReserveCrossfireAttack(ARLEnemyCharacter& Enemy, bool bSniper)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextCrossfireStart) { return false; }
	FCrossfireAttack* Request = nullptr;
	int32 Busy = 0;
	for (auto& Entry : CrossfireAttacks)
	{
		auto* Other = Entry.Enemy.Get();
		if (!Other || !Other->IsPoolActive()) { continue; }
		if (Other == &Enemy) { Request = &Entry; }
		if (Entry.bSniper != bSniper) { continue; }
		const auto* Charge = Other->FindComponentByClass<URLBossChargeComponent>();
		if (Now < Entry.BusyUntil || (Charge && Charge->IsActive()) ||
			Other->FindComponentByClass<URLEnemyAttackComponent>()->HasPendingBurstShots())
		{
			if (Other == &Enemy || ++Busy >= (bSniper ? 1 : 2)) { return false; }
		}
	}
	if (!Request || Now < Request->AvailableAt) { return false; }
	// Keep single shots from freeing a slot immediately. Snipers warn for 0.65s
	// and the seed travels for up to one second before splitting.
	Request->bSniper = bSniper;
	Request->BusyUntil = Now + (bSniper ? 1.65 : 0.85);
	NextCrossfireStart = Now + 0.30;
	return true;
}

bool URLLinearChamberComponent::ReserveCharge(ARLEnemyCharacter& Enemy)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextCharge || (!CrossfireAttacks.IsEmpty() && !ReserveCrossfireAttack(Enemy, false))) { return false; }
	NextCharge = Now + 1.35;
	return true;
}

void URLLinearChamberComponent::ConfigureAssaultEnemy(ARLEnemyCharacter& Enemy, const AActor* Marker, int32 Index)
{
	auto* Role = NewObject<URLAssaultEnemyComponent>(&Enemy);
	Role->RegisterComponent();
	Role->Configure(this, Marker, Index, ExplosiveShot, ChargeMaterial);
}

void URLLinearChamberComponent::PreviewTwinRelay(const FRLChamberApproachDefinition& Approach, float Delay)
{
	TArray<FRLChamberApproachSpawn> Opening;
	if (GatherApproachSpawns(Approach, Opening))
	{
		SetTwinBayLights(GetActiveLevel(), Approach.GetRoomTag(TEXT("RelayLight")));
		ShowSpawnWarnings(Opening, Delay);
	}
}

int32 URLLinearChamberComponent::PrepareTwinRelay(const FRLChamberApproachDefinition& Approach)
{
	ResetReinforcements();
	auto Reserve = Approach;
	Reserve.Rule = ERLChamberApproachRule::CrossReturn;
	Reserve.RoomTagPrefix = Approach.GetRoomTag(TEXT("Reserve"));
	return GatherApproachSpawns(Reserve, ReserveGroup) ? ReserveGroup.Num() : 0;
}

void URLLinearChamberComponent::ShowSpawnWarnings(TConstArrayView<FRLChamberApproachSpawn> Spawns, float Duration)
{
	if (!SpawnWarnings)
	{
		// The game mode is hidden in play. Give its world decals a visible, room-scoped owner.
		AActor* WarningOwner = GetWorld()->SpawnActor<AActor>();
		if (!WarningOwner) { return; }
		SpawnWarnings = NewObject<URLBossSummonVisualComponent>(WarningOwner);
		SpawnWarnings->RegisterComponent();
	}
	for (const auto& Spawn : Spawns)
	{
		SpawnWarnings->ShowMarker(Spawn.Transform.GetLocation() - FVector(0,0,94), Duration, 115.f, WarningMaterial, true);
	}
}

bool URLLinearChamberComponent::AwaitReinforcements(const FRLChamberApproachDefinition& Approach, int32 Alive,
	const TArray<TWeakObjectPtr<ARLEnemySpawner>>& Spawners)
{
	if (GridWave != INDEX_NONE) { UpdateGrid(Alive); }
	if (BankStage == 1 && ReserveGroup.IsEmpty())
	{
		ReserveGroup = MoveTemp(LastBankGroup);
		BankStage = 2;
	}
	const int32 Threshold = BankStage == 1 ? 4 : (BankStage == 2 ? 3 : 2);
	const bool bBreach = !BreachGroup.IsEmpty();
	auto& Group = bBreach ? BreachGroup : ReserveGroup;
	if (Group.IsEmpty()) { return false; }
	const bool bRelay = Approach.Rule == ERLChamberApproachRule::CrossReturnRelay;
	const double Now = GetWorld()->GetTimeSeconds();
	if (SpawnAt < 0)
	{
		if (bRelay)
		{
			// A surviving enraged twin still counts. Escorts alone cannot delay the handoff.
			for (const auto& Weak : ApproachEnemies)
			{
				const auto* Enemy = Weak.Get();
				if (Enemy && Enemy->IsPoolActive() && Enemy->FindComponentByClass<URLChamberPracticeComponent>()) { return true; }
			}
		}
		else if (GridWave != INDEX_NONE)
		{
			const int32 Limit = GridWave == 0 ? 3 : GridWave == 1 ? 4 : GridWave == 2 ? 5 : 6;
			if (!GridStage && Alive > Limit) { return true; }
			GridStage = FMath::Max(1, GridStage);
			UE_LOG(LogTemp, Display, TEXT("R05 reserve wave=%d stage=%d count=%d alive=%d"), GridWave+1, GridStage, Group.Num(), Alive);
		}
		else if (bBreach ? HasIntactApproachBarrier(Approach) : Alive > Threshold) { return true; }
		if (bBreach && GetActiveLevel())
		{
			const FName Tag = Approach.GetRoomTag(TEXT("Turret"));
			for (AActor* Actor : GetActiveLevel()->Actors)
			{
				if (auto* Turret = Cast<ARLFixedTurret>(Actor); IsValid(Turret) && Turret->ActorHasTag(Tag))
				{
					Turret->SetTurretEnabled(false);
				}
			}
		}
		if (bRelay) { SetTwinBayLights(GetActiveLevel(), Approach.GetRoomTag(TEXT("ReserveLight"))); }
		const float Lead = GridWave >= 2 ? 1.2f : .8f;
		ShowSpawnWarnings(Group, Lead);
		SpawnAt = Now + Lead;
		return true;
	}
	if (Now < SpawnAt) { return true; }
	const auto SpawnAtPoint = [&Spawners](const FTransform& Transform) -> ARLEnemyCharacter*
	{
		for (const auto& Weak : Spawners)
		{
			auto* Spawner = Weak.Get();
			if (!Spawner) { continue; }
			Spawner->SetNextSpawnTransform(Transform);
			if (auto* Enemy = Spawner->SpawnEnemy()) { return Enemy; }
		}
		return nullptr;
	};
	if (bRelay)
	{
		// Preserve role order and include still-living escorts in the new pair's ceasefire.
		TArray<ARLEnemyCharacter*> Squad;
		for (const auto& Spawn : Group)
		{
			auto* Unit = SpawnAtPoint(Spawn.Transform);
			if (!Unit)
			{
				for (auto* Pending : Squad) { Pending->ReturnToPool(); }
				SpawnAt = Now + .25;
				return true;
			}
			Squad.Add(Unit);
		}
		for (const auto& Weak : ApproachEnemies)
		{
			if (auto* Enemy = Weak.Get(); Enemy && Enemy->IsPoolActive()) { Squad.AddUnique(Enemy); }
		}
		if (!URLChamberPracticeComponent::StartCrossReturn(*Squad[0], *Squad[1], true, ChargeMaterial, Squad,
			URLChamberPracticeComponent::ECrossGroup::RelayReserve))
		{
			UE_LOG(LogTemp, Error, TEXT("Failed to configure twin relay reserves."));
		}
		TrackApproachEnemies(Squad);
		Group.Reset();
		SpawnAt = -1;
		return true;
	}
	for (int32 Index = Group.Num()-1; Index >= 0; --Index)
	{
		const auto& Spawn = Group[Index];
		if (auto* Enemy = SpawnAtPoint(Spawn.Transform))
		{
			if (GridWave != INDEX_NONE && Spawn.Marker.IsValid() && Spawn.Marker->ActorHasTag(TEXT("RL.Armored")))
			{
				Enemy->FindComponentByClass<URLEnemyShieldComponent>()->Reinforce();
			}
			if (BankStage != 0)
			{
				ConfigureBankEnemy(*Enemy, Spawn.Marker.Get(), Approach.Wave.DefaultProjectileDefinition, Index);
				MirrorPressureCount = INDEX_NONE;
			}
			else if (!Spawn.Marker.IsValid() || !Spawn.Marker->ActorHasTag(TEXT("RL.GridReserve")))
			{
				ConfigureAssaultEnemy(*Enemy, Spawn.Marker.Get(), Index);
				RoomCamera.OnAssaultReinforced();
			}
			Enemy->FindComponentByClass<URLEnemyAttackComponent>()->EnableBatCounter();
			ApproachEnemies.AddUnique(Enemy);
			Group.RemoveAt(Index);
		}
	}
	if (Group.IsEmpty()) { SpawnAt = -1; }
	return true;
}

void URLLinearChamberComponent::UpdateGrid(int32 Alive)
{
	int32 North = 0, South = 0;
	for (const auto& Weak : GridCells)
	{
		if (auto* Cell = Weak.Get(); Cell && Cell->IsArmed())
		{
			if (Cell->ActorHasTag(TEXT("RL.North"))) { ++North; } else { ++South; }
		}
	}
	const bool bEmergency = UsesSplitGrid() && (North == 0 || South == 0);
	if (GridStage == 0 && (bEmergency || (GridWave == 3 && North + South <= 2)))
	{
		GridStage = 1;
	}
	if (GridWave == 3 && ReserveGroup.IsEmpty() && !FinalGridReserve.IsEmpty() &&
		(Alive <= 4 || North + South == 0))
	{
		GridStage = 2;
		ReserveGroup = MoveTemp(FinalGridReserve);
	}
	bool bHasRobots = false;
	for (const auto& Weak : ApproachEnemies)
	{
		auto* Enemy = Weak.Get();
		if (!Enemy || !Enemy->IsPoolActive()) { continue; }
		if (auto* Laser = Enemy->FindComponentByClass<URLBossLaserComponent>(); Laser && Laser->IsPractice())
		{
			bHasRobots = true;
			if (GridWave == 0) { Laser->UpdateHub(ApproachEnemies); }
			Laser->AdvanceGrid(bEmergency, GridWave == 3 && GridStage >= 1, GridStage == 2);
		}
	}
	for (const auto& Weak : ApproachEnemies)
	{
		if (auto* Unit = Weak.Get(); Unit && Unit->IsPoolActive())
		{
			Unit->FindComponentByClass<URLEnemyShieldComponent>()->SetGridState(bHasRobots, bEmergency);
		}
	}
	if (bEmergency)
	{
		for (const auto& Weak : GridCells)
		{
			if (auto* Cell = Weak.Get()) { Cell->EnterEmergency(); }
		}
	}
}

void URLLinearChamberComponent::SetApproachCombatEnabled(const FRLChamberApproachDefinition& Approach, bool bEnabled)
{
	if (!bEnabled) { ApproachEnemies.Reset(); ResetReinforcements(); }
	const ULevel* Level = GetActiveLevel();
	if (!Level) { return; }
	const bool bRelay = Approach.Rule == ERLChamberApproachRule::CrossReturnRelay;
	if (bRelay || Approach.Rule == ERLChamberApproachRule::CrossReturn)
	{
		SetTwinBayLights(Level, bEnabled ? Approach.GetSpawnTag(bRelay ? TEXT("RelayLight") : TEXT("Light")) : NAME_None);
	}
	const FName Tag = Approach.GetRoomTag(TEXT("Turret"));
	const FName PracticeTag = Approach.GetRoomTag(TEXT("PossessionMirror"));
	const FName CanisterTag = Approach.GetRoomTag(TEXT("Canister"));
	for (AActor* Actor : Level->Actors)
	{
		if (auto* Canister = Cast<ARLEnergyCanister>(Actor); IsValid(Canister) && Canister->ActorHasTag(CanisterTag))
		{
			if (bEnabled && Canister->IsSupply()) { GridCells.AddUnique(Canister); }
			Canister->SetEncounterActive(bEnabled && (!Canister->IsSupply() || Canister->ActorHasTag(Approach.GetSpawnTag(TEXT("Supply")))));
		}
		if (auto* Wall = Cast<ARLProjectileMirrorWall>(Actor); IsValid(Wall) && Wall->ActorHasTag(PracticeTag))
		{
			if (bEnabled && Wall->ActorHasTag(TEXT("RL.CrossTarget")))
			{
				Wall->OnPracticeHit.Unbind();
				continue;
			}
			Wall->SetPossession(nullptr);
			if (bEnabled) { Wall->OnPracticeHit.BindUObject(this, &ThisClass::TriggerPracticePossession); }
			else
			{
				Wall->OnPracticeHit.Unbind();
				if (TriggeredPracticeWall.Get() == Wall) { StopPracticePossession(); }
			}
		}
		if (auto* Turret = Cast<ARLFixedTurret>(Actor); IsValid(Turret) && Turret->ActorHasTag(Tag))
		{
			Turret->SetTurretEnabled(bEnabled);
		}
	}
}

void URLLinearChamberComponent::TriggerPracticePossession(ARLProjectileMirrorWall& Wall, APawn& Target)
{
	if (TriggeredPracticeWall.IsValid()) { return; }
	TriggeredPracticeWall = &Wall;
	Wall.SetPossession(nullptr, true);
	GetWorld()->GetTimerManager().SetTimer(PracticePossessionTimer, FTimerDelegate::CreateWeakLambda(this,
		[this, Enemy = TWeakObjectPtr<APawn>(&Target)]()
		{
			if (!TriggeredPracticeWall.IsValid()) { return; }
			TriggeredPracticeWall->SetPossession(Enemy.Get());
			GetWorld()->GetTimerManager().SetTimer(PracticePossessionTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (TriggeredPracticeWall.IsValid()) { TriggeredPracticeWall->SetPossession(nullptr); }
			}), 3.0f, false);
		}), 1.0f, false);
}

void URLLinearChamberComponent::StopPracticePossession()
{
	if (UWorld* World = GetWorld(); World && PracticePossessionTimer.IsValid())
	{
		World->GetTimerManager().ClearTimer(PracticePossessionTimer);
	}
	if (TriggeredPracticeWall.IsValid()) { TriggeredPracticeWall->SetPossession(nullptr); }
	TriggeredPracticeWall.Reset();
}

bool URLLinearChamberComponent::HasIntactApproachBarrier(const FRLChamberApproachDefinition& Approach) const
{
	const auto* Wall = Cast<ARLBreakableWall>(FindRoomMarker(Approach.GetRoomTag(TEXT("RequiredWall"))));
	return Wall && Wall->GetRemainingHealth() > 0;
}

void URLLinearChamberComponent::OpenApproachRoute(const FRLChamberApproachDefinition& Approach, bool bNextIsBoss)
{
	StopCrossfire();
	SetDoor(ActiveRoomIndex, Approach.GetRoomTag(TEXT("ExitDoor")), true, true);
	SetDoor(ActiveRoomIndex, Approach.GetRoomTag(TEXT("CorridorEndDoor")), true, true);
	if (const auto* Level = GetActiveLevel(); Level && !bNextIsBoss)
	{
		for (const AActor* Marker : Level->Actors)
		{
			if (IsValid(Marker) && Marker->ActorHasTag(TEXT("BankCrossfireEnemySpawn")) && Marker->ActorHasTag(TEXT("RL.BankSniper")))
			{
				URLCampaignVera::Cue(this, TEXT("R02Sniper"));
				break;
			}
		}
	}
	if (bNextIsBoss)
	{
		const FName Door = FindRoomMarker(TEXT("BossRoomDoor")) ? TEXT("BossRoomDoor") : TEXT("EntranceDoor");
		SetDoor(ActiveRoomIndex, Door, true, true);
	}
	ApplyRoomCamera(0.0f);
}

const AActor* URLLinearChamberComponent::GetApproachRoomEntry(const FRLChamberApproachDefinition& Approach) const
{
	return FindRoomMarker(Approach.GetRoomTag(TEXT("Entry")));
}

bool URLLinearChamberComponent::TryEnterApproachRoom(const FRLRoundDefinition& Round, int32 Index, const APawn* Player)
{
	if (!IsInsideChamberEntry(GetApproachRoomEntry(Round.GetChamberApproach(Index)), Player)) { return false; }
	const auto& Previous = Round.GetChamberApproach(Index - 1);
	SetDoor(ActiveRoomIndex, Previous.GetRoomTag(TEXT("ExitDoor")), false, true);
	SetDoor(ActiveRoomIndex, Previous.GetRoomTag(TEXT("CorridorEndDoor")), false, true);
	return true;
}

bool URLLinearChamberComponent::TryEnterBossRoom(const APawn* Player)
{
	return IsInsideChamberEntry(BossRoomEntry.Get(), Player) && PrepareBossRoom(true);
}

bool URLLinearChamberComponent::PrepareBossRoom(bool bAnimateDoor)
{
	const AActor* Bounds = FindRoomMarker(TEXT("RoomBounds"));
	if (!Bounds) { return false; }
	const FName Door = FindRoomMarker(TEXT("BossRoomDoor")) ? TEXT("BossRoomDoor") : TEXT("EntranceDoor");
	SetDoor(ActiveRoomIndex, Door, false, bAnimateDoor);
	VeraWall.Reset();
	ApplyProjectileBounds(*Bounds);
	ApplyRoomCamera(RoomCameraLengths[ActiveRoomIndex], FindRoomMarker(TEXT("CameraBounds")), 1.0f, FindRoomMarker(TEXT("CombatCameraFrame")));
	return true;
}

const AActor* URLLinearChamberComponent::GetBossRoomEntry() const
{
	return BossRoomEntry.Get();
}

void URLLinearChamberComponent::MarkActive(bool bDeployMirrors)
{
	if (bDeployMirrors) { SetMirrorsDeployed(); }
	if (RoomStates.IsValidIndex(ActiveRoomIndex)) { RoomStates[ActiveRoomIndex] = ERLCampaignRoomState::Active; }
}

void URLLinearChamberComponent::MarkCleared()
{
	UpdateMirrorPossession(nullptr);
	if (!RoomStates.IsValidIndex(ActiveRoomIndex) || RoomStates[ActiveRoomIndex] == ERLCampaignRoomState::Cleared) { return; }
	RoomStates[ActiveRoomIndex] = ERLCampaignRoomState::Cleared;
	if (ChamberMirrors.IsEmpty()) { return; }
	for (const FChamberMirror& Mirror : ChamberMirrors)
	{
		if (auto* Wall = Mirror.Wall.Get()) { Wall->SetActorEnableCollision(false); }
	}
	MirrorLowerEndTime = GetWorld()->GetTimeSeconds() + ChamberMirrorLowerDuration;
	SetComponentTickEnabled(true);
}

void URLLinearChamberComponent::MarkCompleted()
{
	if (RoomStates.IsValidIndex(ActiveRoomIndex)) { RoomStates[ActiveRoomIndex] = ERLCampaignRoomState::Completed; }
}

void URLLinearChamberComponent::OpenRoomExit()
{
	if (RoomStates.IsValidIndex(ActiveRoomIndex) && RoomStates[ActiveRoomIndex] == ERLCampaignRoomState::Cleared)
	{
		SetDoor(ActiveRoomIndex, TEXT("ExitDoor"), true, true);
	}
}

void URLLinearChamberComponent::BeginMirrorDeployment(float CountdownSeconds)
{
	if (ChamberMirrors.IsEmpty() || CountdownSeconds <= KINDA_SMALL_NUMBER) { return; }
	MirrorDeployEndTime = GetWorld()->GetTimeSeconds() + CountdownSeconds;
	SetComponentTickEnabled(true);
	UpdateMirrorDeployment();
}

void URLLinearChamberComponent::UpdateMirrorDeployment()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (MirrorDeployEndTime > 0)
	{
		const float Remaining = static_cast<float>(MirrorDeployEndTime - Now);
		SetMirrorGuidesVisible(Remaining <= MirrorGuideLead);
		for (const FChamberMirror& Mirror : ChamberMirrors)
		{
			if (auto* Wall = Mirror.Wall.Get())
			{
				const float Start = Wall->ActorHasTag(EarlyMirrorTag) ? EarlyMirrorStart : LateMirrorStart;
				const float Progress = FMath::Clamp((Start - Remaining) / MirrorTravel, 0.0f, 1.0f);
				const float Lift = FMath::SmoothStep(0.0f, 1.0f, Progress);
				if (Progress > 0.0f && Wall->IsHidden()) { Wall->PlayDeploymentSound(false); }
				Wall->SetActorLocation(Mirror.RaisedLocation - FVector::UpVector * MirrorLift * (1.0f - Lift));
				Wall->SetActorHiddenInGame(Progress <= 0.0f);
			}
		}
	}
	if (MirrorLowerEndTime > 0)
	{
		const float Remaining = static_cast<float>(MirrorLowerEndTime - Now);
		const float Lift = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(Remaining / ChamberMirrorLowerDuration, 0.0f, 1.0f));
		for (const FChamberMirror& Mirror : ChamberMirrors)
		{
			if (auto* Wall = Mirror.Wall.Get())
			{
				Wall->SetActorLocation(Mirror.RaisedLocation - FVector::UpVector * MirrorLift * (1.0f - Lift));
				Wall->SetActorHiddenInGame(Remaining <= 0);
			}
		}
		if (Remaining <= 0) { MirrorLowerEndTime = 0; }
	}
}

void URLLinearChamberComponent::SetMirrorGuidesVisible(bool bVisible)
{
	for (const auto& Guide : ChamberMirrorGuides)
	{
		if (auto* Actor = Guide.Get()) { Actor->SetActorHiddenInGame(!bVisible); }
	}
}

void URLLinearChamberComponent::SetMirrorsDeployed()
{
	const bool bPlayLockFeedback = MirrorDeployEndTime > 0 && !ChamberMirrors.IsEmpty();
	MirrorDeployEndTime = 0;
	if (bPlayLockFeedback) { RoomCamera.OnMirrorLock(GetWorld()->GetTimeSeconds()); }
	SetMirrorGuidesVisible(false);
	// The panels are non-colliding during the countdown. Make room for the
	// player's capsule before enabling collision if they ran across a panel line.
	if (!ChamberMirrors.IsEmpty())
	{
		if (auto* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			const FVector CurrentLocation = Player->GetActorLocation();
			FVector InsideLocation = CurrentLocation;
			for (const FChamberMirror& Mirror : ChamberMirrors)
			{
				const auto* Wall = Mirror.Wall.Get();
				if (!Wall) { continue; }
				FVector Inward = Wall->GetActorRightVector().GetSafeNormal2D();
				if (FVector::DotProduct(Origin - Mirror.RaisedLocation, Inward) < 0) { Inward *= -1; }
				const double Clearance = Player->GetCapsuleComponent()->GetScaledCapsuleRadius() +
					FMath::Abs(Wall->GetActorScale3D().Y) * 50.0 + 6.0;
				const double DistanceInside = FVector::DotProduct(InsideLocation - Mirror.RaisedLocation, Inward);
				if (DistanceInside < Clearance) { InsideLocation += Inward * (Clearance - DistanceInside); }
			}
			if (!InsideLocation.Equals(CurrentLocation))
			{
				Player->GetCharacterMovement()->StopMovementImmediately();
				Player->SetActorLocation(InsideLocation, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}
	for (const FChamberMirror& Mirror : ChamberMirrors)
	{
		if (auto* Wall = Mirror.Wall.Get())
		{
			Wall->SetActorLocation(Mirror.RaisedLocation);
			Wall->SetActorHiddenInGame(false);
			Wall->SetActorEnableCollision(true);
			if (bPlayLockFeedback && Wall->ActorHasTag(ExitMirrorTag)) { Wall->PlayDeploymentSound(true); }
		}
	}
}

void URLLinearChamberComponent::UpdateMirrorPossession(APawn* Boss)
{
	if (!Boss)
	{
		MirrorControl = EMirrorControl::Rest;
		if (auto* ShieldBoss = Cast<ARLDirectionalShieldBoss>(ActiveBoss.Get()))
		{
			BankVolley.Stop(*ShieldBoss, false, Elapsed);
			if (bCompressing) { ShieldBoss->FindComponentByClass<URLEnemyAttackComponent>()->SetSupportAttackRate(1.f); }
		}
		bCompressing = false;
		BankVolley.ReadyAt(0.f);
		for (auto& Panel : ChamberMirrors)
		{
			if (Panel.Inset > 0.f && Panel.Wall.IsValid()) { Panel.Wall->SetActorLocation(Panel.RaisedLocation); }
			Panel.Inset = 0.f;
		}
		MirrorWarningAt = 0.f;
		PossessionIndex = 0;
		bFirstMirrorReleased = false;
	}
	else
	{
		if (MirrorControl == EMirrorControl::Occupied) { return; }
		if (MirrorControl == EMirrorControl::Stagger)
		{
			if (CastChecked<ARLDirectionalShieldBoss>(Boss)->IsShieldDisabled()) { return; }
			MirrorWarningAt = Elapsed;
		}
		// Ownership advances independently of the attack. Only the bank shot needs a free boss.
		const auto Next = Elapsed < MirrorWarningAt + MirrorWarningDuration ? EMirrorControl::Warning : EMirrorControl::Occupied;
		if (MirrorControl == Next) { return; }
		MirrorControl = Next;
		if (Next == EMirrorControl::Occupied) { BankVolley.ReadyAt(Elapsed); }
	}
	for (int32 Index = 0; Index < ChamberMirrors.Num(); ++Index)
	{
		if (auto* Wall = ChamberMirrors[Index].Wall.Get())
		{
			// Preserve the release pulse on the previous wall during the next warning.
			if (Boss && Index != PossessionIndex) { continue; }
			const bool bClaimed = MirrorControl == EMirrorControl::Occupied && Wall->GetPossessor() != Boss;
			Wall->SetPossession(MirrorControl == EMirrorControl::Occupied ? Boss : nullptr,
				MirrorControl == EMirrorControl::Warning);
			if (bClaimed)
			{
				CastChecked<ARLDirectionalShieldBoss>(Boss)->PlayMirrorClaimSound();
				URLCampaignVera::Cue(this, bFirstMirrorReleased ? TEXT("R02Reclaim") : TEXT("R02Possession"));
			}
		}
	}
}

void URLLinearChamberComponent::UpdateMirrorCombat(ARLDirectionalShieldBoss& Boss, float DeltaTime)
{
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	auto* Attack = Boss.FindComponentByClass<URLEnemyAttackComponent>();
	auto* BossMovement = Boss.FindComponentByClass<URLEnemyMovementComponent>();
	const bool bOccupied = MirrorControl == EMirrorControl::Occupied;
	const float Age = Elapsed - (MirrorWarningAt + MirrorWarningDuration);
	const float Progress = FMath::Clamp((Age - 3.f) / 8.f, 0.f, 1.f);
	bool bAdvancing = false;
	ARLProjectileMirrorWall* Candidate = nullptr;
	double BestDistance = -1.;
	for (auto& Panel : ChamberMirrors)
	{
		auto* Wall = Panel.Wall.Get();
		if (!Wall) { continue; }
		const bool bRed = bOccupied && Wall->GetPossessor() == &Boss;
		if (!bRed && Panel.Inset <= 0.f) { continue; }

		// Use the authored plane, not the wall's animated position. Slide only along its normal.
		FVector Inward = Wall->GetActorRightVector().GetSafeNormal2D();
		if ((Origin - Panel.RaisedLocation).Dot(Inward) < 0.) { Inward *= -1.; }
		const double HalfThickness = FMath::Abs(Wall->GetActorScale3D().Y) * 50.;
		const float MaxInset = 0.4f * FMath::Max(0., (Origin - Panel.RaisedLocation).Dot(Inward) - HalfThickness);
		const float Goal = bRed ? Progress * MaxInset : 0.f;
		float Inset = FMath::FInterpConstantTo(Panel.Inset, Goal, DeltaTime, MaxInset / (bRed ? 8.f : 0.75f));
		if (Inset > Panel.Inset)
		{
			bAdvancing = true;
			// Push with swept movement. If a pawn is pinned, stop the panel at its capsule.
			for (APawn* Pawn : {Player, static_cast<APawn*>(&Boss)})
			{
				if (!Pawn) { continue; }
				const double Margin = HalfThickness + Pawn->GetSimpleCollisionRadius() + 3.;
				const double Gap = (Pawn->GetActorLocation() - Panel.RaisedLocation).Dot(Inward) - Margin;
				if (Gap >= Inset) { continue; }
				Pawn->AddActorWorldOffset(Inward * (Inset - Gap), true);
				const double Clearance = (Pawn->GetActorLocation() - Panel.RaisedLocation).Dot(Inward) - Margin;
				Inset = FMath::Clamp(static_cast<float>(Clearance), Panel.Inset, Inset);
			}
		}
		if (Panel.Inset != Inset)
		{
			Panel.Inset = Inset;
			Wall->SetActorLocation(Panel.RaisedLocation + Inward * Inset);
		}
		const double Distance = (Boss.GetActorLocation() - Wall->GetActorLocation()).Dot(Inward);
		if (bRed && Distance > BestDistance) { Candidate = Wall; BestDistance = Distance; }
	}
	// Project the four live inner faces into arena space, including asymmetric compression.
	if (ChamberMirrors.Num() == 4 && ChamberMirrors[0].Wall.IsValid())
	{
		const FVector Axis = ChamberMirrors[0].Wall->GetActorRightVector().GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Axis);
		FBox2D Interior(ForceInit);
		for (const auto& Panel : ChamberMirrors)
		{
			const auto* Surface = Panel.Wall.Get();
			if (!Surface) { continue; }
			FVector Offset = Surface->GetActorLocation() - Origin;
			const FVector Normal = Surface->GetActorRightVector().GetSafeNormal2D();
			Offset -= Normal * FMath::Sign(Offset.Dot(Normal)) * (50. * FMath::Abs(Surface->GetActorScale3D().Y));
			Interior += FVector2D(Offset.Dot(Axis), Offset.Dot(Side));
		}
		const FVector2D Center = Interior.GetCenter();
		BossMovement->SetShieldArena(Origin + Axis * Center.X + Side * Center.Y, Axis, Interior.GetExtent() * 0.6);
	}
	if (bAdvancing != bCompressing)
	{
		bCompressing = bAdvancing;
		Attack->SetSupportAttackRate(bCompressing ? 0.8f : 1.f);
	}

	const auto MakeGuide = [this]() -> AStaticMeshActor*
	{
		auto* Line = AddPanel(FVector::ZeroVector, FVector(1), false,
			LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/ReflectionLab/Art/Materials/Projectiles/MI_Projectile_Hostile.MI_Projectile_Hostile")));
		if (Line)
		{
			Line->GetStaticMeshComponent()->SetCastShadow(false);
			EncounterPanels.Add(Line);
		}
		return Line;
	};
	const auto Radius = [this]()
	{
		return ProjectileClass->GetDefaultObject<ARLProjectile>()->GetCollisionSphere()->GetUnscaledSphereRadius()
			* FMath::Max(0.1f, NormalShot->VisualScale);
	};
	const auto Fire = [this](const FVector& Start, const FVector& Direction)
	{
		FireShot(Start - Origin, Direction, true, 2400.f);
	};
	BankVolley.Update({Boss, *Attack, *BossMovement, Candidate, Player, ProjectileClass ? NormalShot.Get() : nullptr,
		Elapsed, Age, Progress, bAdvancing, [this]() { return BossPhase(); }, Radius, MakeGuide, Fire});
}

#if WITH_EDITOR
void URLLinearChamberComponent::DebugApproachWall(const FRLChamberApproachDefinition& Stage, bool bRestore)
{
	if (auto* Wall = Cast<ARLBreakableWall>(FindMutableRoomMarker(Stage.GetRoomTag(TEXT("RequiredWall")))))
	{
		if (bRestore) { Wall->RestoreHealth(); }
		else { Wall->HitByExplosion(Wall->GetActorLocation()); }
	}
}

bool URLLinearChamberComponent::CanDebugStagger() const
{
	const auto* Boss = ActiveBoss.Get();
	if (!Boss || !Boss->IsPoolActive() || Boss->IsSpawning()) { return false; }
	if (ActiveEncounter == ERLChamberEncounter::Explosion) { return CoreState == ECoreState::Active; }
	if (const auto* Mirror = Cast<ARLDirectionalShieldBoss>(Boss)) { return !Mirror->IsShieldDisabled(); }
	if (const auto* Rally = Cast<ARLOverloadRallyBoss>(Boss)) { return !Rally->IsExposed(); }
	return false;
}

void URLLinearChamberComponent::DebugStaggerBoss()
{
	if (!CanDebugStagger()) { return; }
	if (ActiveEncounter == ERLChamberEncounter::Explosion)
	{
		// No real part was broken, so do not assign a new laser lane.
		HandleExplosivePartBroken(nullptr);
	}
	else if (auto* Mirror = Cast<ARLDirectionalShieldBoss>(ActiveBoss.Get()))
	{
		ForceMirrorStagger(*Mirror);
	}
	else if (auto* Rally = Cast<ARLOverloadRallyBoss>(ActiveBoss.Get())) { Rally->DebugExpose(); }
}
#endif

void URLLinearChamberComponent::ForceMirrorStagger(ARLDirectionalShieldBoss& Boss)
{
	UpdateMirrorPossession(nullptr);
	MirrorControl = EMirrorControl::Stagger;
	Boss.DisableShield(MirrorStaggerSeconds, true);
}

void URLLinearChamberComponent::HandleMirrorCounter()
{
	auto* Boss = Cast<ARLDirectionalShieldBoss>(ActiveBoss.Get());
	if (!Boss || !Boss->IsPoolActive() || Boss->IsShieldDisabled()) { return; }

	// Preserve the release cue and wall rotation when there is a claim to interrupt.
	FRLPlaytest::Event(this, TEXT("stagger_shield_return"));
	ReleaseOccupiedMirror(true);
	if (MirrorControl != EMirrorControl::Stagger) { ForceMirrorStagger(*Boss); }
	URLCampaignVera::Cue(this, TEXT("R02Return"));
}

void URLLinearChamberComponent::ReleaseOccupiedMirror(bool bAimedDoubleBank)
{
	auto* Boss = Cast<ARLDirectionalShieldBoss>(ActiveBoss.Get());
	const bool bInterruptWarning = bAimedDoubleBank && MirrorControl == EMirrorControl::Warning;
	if (!Boss || (!bInterruptWarning && MirrorControl != EMirrorControl::Occupied) ||
		!ChamberMirrors.IsValidIndex(PossessionIndex)) { return; }
	auto* Wall = ChamberMirrors[PossessionIndex].Wall.Get();
	if (!Wall || (!bInterruptWarning && Wall->GetPossessor() != Boss)) { return; }

	MirrorControl = EMirrorControl::Rest;
	PossessionIndex = (PossessionIndex + 1) % ChamberMirrors.Num();
	const bool bStagger = bFirstMirrorReleased || bAimedDoubleBank;
	bFirstMirrorReleased = !bStagger;
	BankVolley.Stop(*Boss, false, Elapsed);
	FRLPlaytest::Event(this, bInterruptWarning ? TEXT("mirror_warning_interrupted") : TEXT("mirror_reclaimed"));
	Boss->ReleaseMirror(*Wall);
	if (bStagger)
	{
		MirrorControl = EMirrorControl::Stagger;
		Boss->DisableShield(MirrorStaggerSeconds, true);
	}
	else
	{
		Boss->BeginCaptureCounter();
		MirrorWarningAt = Elapsed;
		UpdateMirrorPossession(Boss);
	}
}

void URLLinearChamberComponent::ResetMirrorDeployment()
{
	UpdateMirrorPossession(nullptr);
	MirrorDeployEndTime = 0;
	MirrorLowerEndTime = 0;
	RoomCamera.CancelMirrorLock();
	SetMirrorGuidesVisible(false);
	for (const FChamberMirror& Mirror : ChamberMirrors)
	{
		if (auto* Wall = Mirror.Wall.Get())
		{
			Wall->SetActorEnableCollision(false);
			Wall->SetActorHiddenInGame(true);
			Wall->SetActorLocation(Mirror.RaisedLocation);
		}
	}
	ChamberMirrors.Reset();
	ChamberMirrorGuides.Reset();
}

bool URLLinearChamberComponent::BeginConnector(int32 NextIndex)
{
	if (!RoomStates.IsValidIndex(ActiveRoomIndex) || !RoomStates.IsValidIndex(NextIndex) ||
		RoomStates[ActiveRoomIndex] != ERLCampaignRoomState::Cleared ||
		RoomStates[NextIndex] != ERLCampaignRoomState::Inactive || !GetEntranceThreshold(NextIndex))
	{
		return false;
	}
	SetDoor(ActiveRoomIndex, TEXT("ExitDoor"), false, true);
	SetDoor(NextIndex, TEXT("EntranceDoor"), true);
	RoomStates[ActiveRoomIndex] = ERLCampaignRoomState::Exiting;
	RoomStates[NextIndex] = ERLCampaignRoomState::Ready;
	ApplyRoomCamera(0);
	return true;
}

void URLLinearChamberComponent::SetDoor(int32 Index, FName Tag, bool bOpen, bool bAnimate)
{
	Doors.Set(FindTaggedActor(GetRoomLevel(Index), Tag), bOpen, bAnimate);
	if (Doors.IsMoving()) { SetComponentTickEnabled(true); }
}

void URLLinearChamberComponent::ApplyRoomCamera(float Length, const AActor* Bounds, float DistanceMultiplier, const AActor* Frame)
{
	ApproachEnemies.Reset();
	auto* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	auto* Boom = Pawn ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
	if (!Boom) { return; }
	RoomCamera.Apply(*Boom, Length, Bounds, DistanceMultiplier, Frame);
	SetComponentTickEnabled(true);
}

void URLLinearChamberComponent::TrackApproachEnemies(TConstArrayView<ARLEnemyCharacter*> Enemies)
{
	MirrorPressureCount = INDEX_NONE;
	ApproachEnemies.Reset(Enemies.Num());
	for (auto* Enemy : Enemies)
	{
		if (!IsValid(Enemy)) { continue; }
		Enemy->FindComponentByClass<URLEnemyAttackComponent>()->EnableBatCounter();
		ApproachEnemies.Add(Enemy);
	}
	RoomCamera.StartTracking();
}

void URLLinearChamberComponent::UpdateMirrorPressure(int32 Alive)
{
	if (Alive <= 0 || MirrorPressureCount == Alive) { return; }
	MirrorPressureCount = Alive;
	const float Rate = Alive <= 2 ? 1.5f : (Alive <= 4 ? 1.2f : 1.f);
	const float Speed = Alive <= 2 ? 1.25f : (Alive <= 4 ? 1.1f : 1.f);
	AActor* LeadGuard = nullptr;
	int32 Side = 1;
	for (const auto& Entry : ApproachEnemies)
	{
		auto* Enemy = Entry.Get();
		if (!Enemy || !Enemy->IsPoolActive()) { continue; }
		if (auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>())
		{
			if (Rate > 1.f) { Attack->SetCleanupPressure(Rate, false, 3.f, 0.15f); }
			else { Attack->ClearCleanupPressure(); }
		}
		if (auto* Movement = Enemy->FindComponentByClass<URLEnemyMovementComponent>())
		{
			Movement->SetMirrorMoveRate(Speed);
			if (Movement->IsShieldGuard())
			{
				Movement->SetFlankLeader(LeadGuard, Side);
				if (!LeadGuard) { LeadGuard = Enemy; }
				else { Side = -Side; }
			}
		}
	}
}

void URLLinearChamberComponent::ResetRoomCamera()
{
	ApproachEnemies.Reset();
	Doors.FinishAll();
	RoomCamera.Reset();
	SetComponentTickEnabled(ActiveBoss.IsValid());
}

FTransform URLLinearChamberComponent::GetSpawnTransform(FName Tag, int32 Index) const
{
	const ULevel* Level = GetActiveLevel();
	TArray<const AActor*> Markers;
	if (Level)
	{
		for (const AActor* Actor : Level->Actors)
		{
			if (IsValid(Actor) && Actor->ActorHasTag(Tag)) { Markers.Add(Actor); }
		}
	}
	Markers.Sort([](const AActor& A, const AActor& B) { return A.GetFName().LexicalLess(B.GetFName()); });
	if (Markers.IsValidIndex(Index))
	{
		const AActor* Marker = Markers[Index];
		return FTransform(Marker->GetActorRotation(), Marker->GetActorLocation());
	}
	return FTransform(FRotator(0, 180, 0), Origin + FVector(0, 0, 96));
}

const AActor* URLLinearChamberComponent::GetExitThreshold() const
{
	return FindRoomMarker(TEXT("ExitPoint"));
}

const AActor* URLLinearChamberComponent::GetEntranceThreshold(int32 Index) const
{
	return FindTaggedActor(GetRoomLevel(Index), TEXT("EntrancePoint"));
}

float URLLinearChamberComponent::GetGateHalfWidth(const AActor* Threshold) const
{
	return Threshold ? Threshold->GetActorScale3D().Y * 100.0f : 200.0f;
}

FVector URLLinearChamberComponent::GetExitGuideTarget(const FVector& PlayerLocation) const
{
	const AActor* Target = GetExitThreshold();
	if (RoomStates.IsValidIndex(ActiveRoomIndex) && RoomStates[ActiveRoomIndex] == ERLCampaignRoomState::Exiting)
	{
		Target = GetEntranceThreshold(ActiveRoomIndex + 1);
		for (int32 Index = 1; Index <= 3; ++Index)
		{
			const FName Tag(*FString::Printf(TEXT("ConnectorWaypoint%d"), Index));
			const auto* Connector = ConnectorLevels[ActiveRoomIndex].Get();
			const AActor* Waypoint = FindTaggedActor(Connector ? Connector->GetLoadedLevel() : nullptr, Tag);
			if (Waypoint && FVector::DotProduct(Waypoint->GetActorLocation() - PlayerLocation,
				Connector->LevelTransform.GetUnitAxis(EAxis::X)) > 35.0f)
			{
				Target = Waypoint;
				break;
			}
		}
	}
	return (Target ? Target->GetActorLocation() : Origin) + FVector(0, 0, 150);
}

void URLLinearChamberComponent::BeginEncounter(ERLChamberEncounter Encounter, ARLEnemyCharacter* Boss)
{
	ClearEncounter();
	ActiveEncounter = Encounter;
	ActiveBoss = Boss;
	if (!Boss) { return; }
	if (Encounter == ERLChamberEncounter::OverloadRally)
	{
		RoomCamera.StartTracking();
		if (auto* RallyBoss = Cast<ARLOverloadRallyBoss>(Boss)) { RallyBoss->StartRallyEncounter(NormalShot); }
	}
	if (Encounter == ERLChamberEncounter::Mirror)
	{
		if (auto* ShieldBoss = Cast<ARLDirectionalShieldBoss>(Boss))
		{
			ShieldBoss->ConfigureChamberStrafe(Origin);
			MirrorWarningAt = Elapsed;
			UpdateMirrorPossession(ShieldBoss);
			for (const auto& Panel : ChamberMirrors)
			{
				if (auto* Wall = Panel.Wall.Get()) { Wall->SetBankTarget(ShieldBoss); }
			}
			ShieldBoss->OnBankHit.BindUObject(this, &ThisClass::ReleaseOccupiedMirror);
			ShieldBoss->OnMirrorCounter.BindUObject(this, &ThisClass::HandleMirrorCounter);
			// Mirror arena registration locks its standard enemies in place.
			ShieldBoss->SetTutorialMovementLocked(false);
		}
	}
	if (Encounter == ERLChamberEncounter::Explosion || Encounter == ERLChamberEncounter::Rhythm)
	{
		Boss->SetTutorialCombatControlled(true);
		Boss->SetTutorialMovementLocked(true);
	}
	if (Encounter == ERLChamberEncounter::Explosion)
	{
		SetupExplosiveBoss();
	}
	if (Encounter == ERLChamberEncounter::FinalBoss)
	{
		const FTransform TurretSpawn = GetSpawnTransform(TEXT("TurretSpawnPoint"));
		EncounterTurret = GetWorld()->SpawnActor<ARLWallTurret>(
			WallTurretClass ? WallTurretClass.Get() : ARLWallTurret::StaticClass(), TurretSpawn);
		if (EncounterTurret) { EncounterTurret->ConfigureTelegraphedFire(1.8f, 1.0f); }
	}
	SetComponentTickEnabled(RoomCamera.IsActive() ||
		(Encounter != ERLChamberEncounter::Cover && Encounter != ERLChamberEncounter::Legacy));
}

void URLLinearChamberComponent::ClearEncounter()
{
	for (const auto& Panel : ChamberMirrors)
	{
		if (auto* Wall = Panel.Wall.Get()) { Wall->SetBankTarget(nullptr); }
	}
	UpdateMirrorPossession(nullptr);
	SetComponentTickEnabled(RoomCamera.IsActive() || MirrorLowerEndTime > 0 || Doors.IsMoving());
	StopCrossfire();
	ClearExplosiveBoss();
	if (auto* Boss = ActiveBoss.Get())
	{
		if (auto* ShieldBoss = Cast<ARLDirectionalShieldBoss>(Boss)) { ShieldBoss->StopMirrorFight(); }
		if (auto* Twin = Cast<ARLCrossReturnBoss>(Boss)) { Twin->StopTwins(); }
		if (auto* RallyBoss = Cast<ARLOverloadRallyBoss>(Boss)) { RallyBoss->StopRallyEncounter(); }
		if (auto* Laser = Boss->FindComponentByClass<URLBossLaserComponent>()) { Laser->SetBeatControlled(false); }
	}
	for (AStaticMeshActor* Panel : EncounterPanels) { if (IsValid(Panel)) { Panel->Destroy(); } }
	EncounterPanels.Reset();
	BankVolley.ForgetGuides();
	ResetReinforcements();
	if (IsValid(EncounterTurret)) { EncounterTurret->Destroy(); }
	EncounterTurret = nullptr;
	Cue = nullptr;
	ActiveBoss.Reset();
	ActiveEncounter = ERLChamberEncounter::Legacy;
	Elapsed = 0;
	NextBeat = 0;
	NextCue = 0;
	bFinalRearPosition = false;
}

void URLLinearChamberComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopPracticePossession();
	ResetMirrorDeployment();
	ClearEncounter();
	ResetRoomCamera();
	Super::EndPlay(Reason);
}

void URLLinearChamberComponent::FireShot(const FVector& Offset, const FVector& Direction, bool bParryable, float Speed)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	auto* Boss = ActiveBoss.Get();
	auto* Definition = bParryable || !DangerShot ? NormalShot.Get() : DangerShot.Get();
	if (!Pool || !Boss || !Definition || !ProjectileClass) { return; }
	auto* Projectile = Pool->AcquireProjectile(ProjectileClass, FTransform(Direction.Rotation(), Origin + Offset), Boss, Boss);
	if (!Projectile) { return; }
	Projectile->InitializeFromDefinition(Definition, nullptr, false);
	Projectile->SetParryEnabled(bParryable);
	if (Speed > 0) { Projectile->SetProjectileSpeed(Speed, Direction); }
}

void URLLinearChamberComponent::ShowCue(float Coordinate, bool bDanger)
{
	if (!Cue)
	{
		Cue = AddPanel(FVector::ZeroVector, FVector(1), false);
		if (!Cue) { return; }
		Cue->GetStaticMeshComponent()->SetCastShadow(false);
		EncounterPanels.Add(Cue);
	}
	Cue->SetActorLocation(Origin + (bDanger ? FVector(Coordinate, 0, 3) : FVector(0, Coordinate, 3)));
	Cue->SetActorScale3D(bDanger ? FVector(1.9, 6.4, 0.03) : FVector(13.0, 0.16, 0.03));
	Cue->GetStaticMeshComponent()->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, bDanger
		? TEXT("/Game/ReflectionLab/Art/Materials/Projectiles/MI_Projectile_Hostile.MI_Projectile_Hostile")
		: TEXT("/Game/ReflectionLab/Art/Materials/World/M_LabGuideCyan.M_LabGuideCyan")));
	Cue->SetActorHiddenInGame(false);
}

void URLLinearChamberComponent::FireRhythmBeat(int32 Beat, int32 Cycle)
{
	if (Beat <= 1)
	{
		const float Side = Beat == 0 ? -1.0f : 1.0f;
		FireShot(FVector(NormalSourceX * Side, Side * 135, 100), FVector(-Side, 0, 0), true, RhythmSpeed);
	}
	else if (Beat == 2 && Cycle > 0 && Cue)
	{
		const float X = Cue->GetActorLocation().X - Origin.X;
		for (float Offset : {-72.0f, 0.0f, 72.0f})
		{
			FireShot(FVector(X + Offset, DangerSourceY, 100), FVector::RightVector, false, RhythmSpeed);
		}
		if (DangerShot && DangerShot->LaunchSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, DangerShot->LaunchSound, Origin);
		}
	}
}

void URLLinearChamberComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function)
{
	Super::TickComponent(DeltaTime, TickType, Function);
	Doors.Update(DeltaTime);
	UpdateMirrorDeployment();
	if (ActiveEncounter == ERLChamberEncounter::OverloadRally && ActiveBoss.IsValid())
	{
		RoomCamera.Update(DeltaTime, MakeArrayView(&ActiveBoss, 1));
	}
	else
	{
		RoomCamera.Update(DeltaTime, ApproachEnemies);
	}
	UpdateCrossfire();
	auto* Boss = ActiveBoss.Get();
	if (!Boss || !Boss->IsPoolActive())
	{
		if (ActiveEncounter != ERLChamberEncounter::Legacy) { ClearEncounter(); }
		return;
	}
	if (Boss->IsSpawning()) { return; }
	const auto* Health = Boss->FindComponentByClass<URLHealthComponent>();
	if (Health && Health->IsDead()) { return; }
	Elapsed += DeltaTime;
	if (auto* ShieldBoss = Cast<ARLDirectionalShieldBoss>(Boss); ActiveEncounter == ERLChamberEncounter::Mirror && ShieldBoss)
	{
		ShieldBoss->UpdateShieldRecovery(DeltaTime);
		UpdateMirrorPossession(ShieldBoss);
		UpdateMirrorCombat(*ShieldBoss, DeltaTime);
		ShieldBoss->UpdateHoverPresentation(DeltaTime, MirrorControl == EMirrorControl::Occupied);
	}
	if (ActiveEncounter == ERLChamberEncounter::CrossReturnTwins)
	{
		if (auto* Twin = Cast<ARLCrossReturnBoss>(Boss)) { Twin->UpdateTwins(DeltaTime, NormalShot); }
		return;
	}
	if (ActiveEncounter == ERLChamberEncounter::Training && Elapsed >= 12.0f)
	{
		Boss->SetTutorialCombatControlled(true);
		if (auto* Ring = Boss->PrepareScriptedRingAttack()) { Ring->StartAttack(); }
		Boss->SetTutorialCombatControlled(false);
		Elapsed = 0;
	}
	else if (ActiveEncounter == ERLChamberEncounter::Explosion)
	{
		UpdateExplosiveBoss();
	}
	else if (ActiveEncounter == ERLChamberEncounter::Mirror && !Boss->IsA<ARLDirectionalShieldBoss>())
	{
		const bool bAlternate = FMath::Fmod(Elapsed, 10.0f) >= 5.0f;
		FVector Target = GetSpawnTransform(bAlternate ? TEXT("BossAlternatePoint") : TEXT("BossSpawnPoint")).GetLocation();
		Target.Z = Boss->GetActorLocation().Z;
		Boss->SetActorLocation(FMath::VInterpConstantTo(Boss->GetActorLocation(), Target, DeltaTime, 160), true);
	}
	else if (ActiveEncounter == ERLChamberEncounter::Rhythm)
	{
		const int32 CueBeat = NextCue % 4;
		if (Elapsed >= (NextCue + 1) * BeatSeconds - 0.8f)
		{
			if (CueBeat <= 1) { ShowCue(CueBeat == 0 ? -135.0f : 135.0f, false); }
			else if (CueBeat == 2 && NextCue >= 4)
			{
				const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
				ShowCue(Player ? FMath::Clamp(Player->GetActorLocation().X - Origin.X, -560.0, 560.0) : 0.0, true);
			}
			else if (Cue) { Cue->SetActorHiddenInGame(true); }
			++NextCue;
		}
		const int32 Beat = NextBeat % 4;
		const float Travel = Beat == 2 ? -DangerSourceY / RhythmSpeed : NormalSourceX / RhythmSpeed;
		if (Elapsed >= (NextBeat + 1) * BeatSeconds - Travel)
		{
			FireRhythmBeat(Beat, NextBeat / 4);
			++NextBeat;
		}
	}
	else if (ActiveEncounter == ERLChamberEncounter::FinalBoss &&
		Health && Health->GetCurrentHealth() <= Health->GetMaxHealth() * 0.5f)
	{
		if (!bFinalRearPosition)
		{
			FVector Rear = GetSpawnTransform(TEXT("BossAlternatePoint")).GetLocation();
			FCollisionQueryParams Query(SCENE_QUERY_STAT(FinalRoomBossPosition), false, Boss);
			FHitResult Ground;
			if (!GetWorld()->LineTraceSingleByChannel(Ground, Rear + FVector(0, 0, 300),
				Rear - FVector(0, 0, 300), ECC_WorldStatic, Query)) { return; }
			const UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
			Rear.Z = Ground.ImpactPoint.Z + Capsule->GetScaledCapsuleHalfHeight() + 2.0;
			if (GetWorld()->OverlapBlockingTestByChannel(Rear, FQuat::Identity, ECC_Pawn,
				Capsule->GetCollisionShape(), Query)) { return; }
			// Use the verified floor position; TeleportTo may adjust a large boss upwards.
			Boss->GetCharacterMovement()->StopMovementImmediately();
			bFinalRearPosition = Boss->SetActorLocation(Rear, false, nullptr, ETeleportType::TeleportPhysics);
			if (!bFinalRearPosition) { return; }
			Elapsed = 0;
			if (auto* Laser = Boss->FindComponentByClass<URLBossLaserComponent>()) { Laser->SetBeatControlled(true); }
		}
		const int32 Beat = NextBeat % 4;
		const float CycleStart = (NextBeat / 4) * 4.0f;
		auto* Laser = Boss->FindComponentByClass<URLBossLaserComponent>();
		const float Prep = Laser && Laser->Settings ? Laser->Settings->PreparationDuration : 2.0f;
		if (Elapsed >= CycleStart + FMath::Max(0.05f, 3.0f - Prep) && NextCue <= NextBeat / 4)
		{
			if (Laser) { Laser->TryPrepareOnBeat(); }
			++NextCue;
		}
		if (Elapsed >= CycleStart + Beat + 1.0f - NormalSourceX / RhythmSpeed)
		{
			if (Beat <= 1) { FireRhythmBeat(Beat, 0); }
			++NextBeat;
		}
	}
}

void URLLinearChamberComponent::BeginTwinEncounter(ARLCrossReturnBoss& Left, ARLCrossReturnBoss& Right)
{
	BeginEncounter(ERLChamberEncounter::CrossReturnTwins, &Left);
	Left.LinkTwin(Right, true, GetChargeMaterial());
	Right.LinkTwin(Left, false, GetChargeMaterial());
}

bool URLLinearChamberComponent::IsRallyBossExposed() const
{
	const auto* Boss = Cast<ARLOverloadRallyBoss>(ActiveBoss.Get());
	return Boss && Boss->IsExposed();
}

FText URLLinearChamberComponent::GetRallyBossStatus() const
{
	const auto* Boss = Cast<ARLOverloadRallyBoss>(ActiveBoss.Get());
	if (Boss && Boss->IsExposed())
	{
		return NSLOCTEXT("ReflectionLab", "RallyCoreExposed", "CORE EXPOSED  /  GET CLOSE AND SWING");
	}
	if (Boss && Boss->IsRecovering()) { return FText::GetEmpty(); }
	if (Boss && Boss->IsRallyOpportunity())
	{
		return NSLOCTEXT("ReflectionLab", "RallyOpeningCue", "PARRY THE PURPLE SHOT");
	}
	if (!Boss || !Boss->IsRallyInProgress())
	{
		const FText Hint = NSLOCTEXT("ReflectionLab", "RallyOrdinaryCombat", "PARRY THE SHOTS  /  ROLL THROUGH THE RING");
		if (!Boss) { return Hint; }
		return FText::Format(INVTEXT("{0}  [{1}/{2}]"), Hint,
			FText::AsNumber(Boss->GetRallyDamage()), FText::AsNumber(Boss->GetRallyDamageThreshold()));
	}
	return FText::Format(NSLOCTEXT("ReflectionLab", "RallyOverloadProgress", "OVERLOAD {0}/{1}  /  RETURN THE SAME SHOT"),
		Boss ? Boss->GetOverloadCount() : 0, Boss ? Boss->GetRequiredReturns() : 3);
}

bool URLLinearChamberComponent::TryStrikeRallyBoss(APawn* Player, FHitResult& OutHit)
{
	auto* Boss = Cast<ARLOverloadRallyBoss>(ActiveBoss.Get());
	if (!Boss || !Player || !Boss->IsExposed() || !Boss->TryGetBatHit(*Player, OutHit)) { return false; }
	const auto* Rewards = Player->FindComponentByClass<URLRunRewardComponent>();
	return Boss->TakeBatHit(4.f * (Rewards ? Rewards->GetBatMultiplier() : 1.f), Player) > 0.f;
}
