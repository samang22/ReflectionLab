#include "Framework/RLLinearChamberComponent.h"
#include "Combat/RLBreakableWall.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Components/BoxComponent.h"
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
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "SceneView.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/TriggerBox.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/CharacterMovementComponent.h"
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
	constexpr float DoorMotionDuration = 0.4f;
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
	constexpr float MirrorCameraKickSeconds = 0.22f;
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
	UE_LOG(LogTemp, Display, TEXT("Campaign room ready: round %d at %s."), Index + 1, *Origin.ToCompactString());
	return true;
}

void URLLinearChamberComponent::ApplyProjectileBounds(const AActor& Bounds)
{
	const FVector2D Center(Bounds.GetActorLocation());
	const FVector2D Extent = FVector2D(Bounds.GetActorScale3D().GetAbs()) * 100.0;
	ProjectilePlayArea = FBox2D(Center - Extent, Center + Extent).ExpandBy(160.0);
}

bool URLLinearChamberComponent::PrepareApproachRoom(const FRLRoundDefinition& Round, int32 Index)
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
	if (Index == 0)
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
	SetDoor(ActiveRoomIndex, TEXT("BossRoomDoor"), false);
	ApplyProjectileBounds(*Bounds);
	const float* DistanceMultiplier = ApproachCameraDistanceMultipliers.Find(Approach.RoomTagPrefix);
	ApplyRoomCamera(0.0f, FindRoomMarker(Approach.GetRoomTag(TEXT("CameraBounds"))), DistanceMultiplier ? *DistanceMultiplier : 1.0f,
		FindRoomMarker(Approach.GetRoomTag(TEXT("CombatCameraFrame"))));
	return true;
}

bool URLLinearChamberComponent::GatherApproachSpawns(const FRLChamberApproachDefinition& Approach,
	TArray<FRLChamberApproachSpawn>& OutSpawns) const
{
	const ULevel* Level = GetActiveLevel();
	if (!Level) { return false; }
	const FName EnemyTag = Approach.GetRoomTag(TEXT("EnemySpawn"));
	const FName RobotTag = Approach.GetRoomTag(TEXT("RobotSpawn"));
	const FName ReceiverTag = Approach.GetRoomTag(TEXT("CrossReceiver"));
	const FName SourceTag = Approach.GetRoomTag(TEXT("CrossSource"));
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
	for (const AActor* Actor : Special) { OutSpawns.Add({Actor->GetActorTransform(), true}); }
	for (const AActor* Actor : Regular) { OutSpawns.Add({Actor->GetActorTransform()}); }
	return true;
}

void URLLinearChamberComponent::SetApproachCombatEnabled(const FRLChamberApproachDefinition& Approach, bool bEnabled)
{
	const ULevel* Level = GetActiveLevel();
	if (!Level) { return; }
	const FName Tag = Approach.GetRoomTag(TEXT("Turret"));
	const FName PracticeTag = Approach.GetRoomTag(TEXT("PossessionMirror"));
	for (AActor* Actor : Level->Actors)
	{
		if (auto* Wall = Cast<ARLProjectileMirrorWall>(Actor); IsValid(Wall) && Wall->ActorHasTag(PracticeTag))
		{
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
	GetWorld()->GetTimerManager().ClearTimer(PracticePossessionTimer);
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
	if (!IsInsideChamberEntry(BossRoomEntry.Get(), Player)) { return false; }

	const AActor* Bounds = FindRoomMarker(TEXT("RoomBounds"));
	if (!Bounds) { return false; }
	const FName Door = FindRoomMarker(TEXT("BossRoomDoor")) ? TEXT("BossRoomDoor") : TEXT("EntranceDoor");
	SetDoor(ActiveRoomIndex, Door, false, true);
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
	if (bPlayLockFeedback) { MirrorLockTime = GetWorld()->GetTimeSeconds(); }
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
	constexpr float Rest = 5.0f;
	constexpr float Warning = 1.0f;
	constexpr float Cycle = Rest + Warning + 3.0f;
	const int32 CycleIndex = FMath::FloorToInt(Elapsed / Cycle);
	const float Time = FMath::Fmod(Elapsed, Cycle);
	const bool bWarning = Time >= Rest && Time < Rest + Warning;
	const bool bOccupied = Time >= Rest + Warning;
	const bool bEarlyPair = CycleIndex % 2 == 0;
	const int32 Phase = Boss && (bWarning || bOccupied) ? (bEarlyPair ? 0 : 2) + int32(bOccupied) : INDEX_NONE;
	if (Phase == MirrorPossessionPhase) { return; }
	MirrorPossessionPhase = Phase;
	for (const FChamberMirror& Mirror : ChamberMirrors)
	{
		if (auto* Wall = Mirror.Wall.Get())
		{
			const bool bSelected = Boss && Wall->ActorHasTag(EarlyMirrorTag) == bEarlyPair;
			Wall->SetPossession(bSelected && bOccupied ? Boss : nullptr, bSelected && bWarning);
		}
	}
}

void URLLinearChamberComponent::ResetMirrorDeployment()
{
	UpdateMirrorPossession(nullptr);
	MirrorDeployEndTime = 0;
	MirrorLowerEndTime = 0;
	MirrorLockTime = -1;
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
	auto* Door = FindTaggedActor(GetRoomLevel(Index), Tag);
	if (!Door) { return; }
	auto* MeshDoor = Cast<AStaticMeshActor>(Door);
	auto* Mesh = MeshDoor ? MeshDoor->GetStaticMeshComponent() : nullptr;
	const int32 ExistingMotion = Mesh ? DoorMotions.IndexOfByPredicate([Mesh](const FDoorMotion& Motion)
	{
		return Motion.DoorMesh.Get() == Mesh;
	}) : INDEX_NONE;
	if (ExistingMotion != INDEX_NONE)
	{
		if (bAnimate && DoorMotions[ExistingMotion].bOpening == bOpen) { return; }
		FinishDoorMotion(ExistingMotion);
	}

	const bool bWasOpen = !Door->GetActorEnableCollision();
	if (Mesh)
	{
		Mesh->ComponentTags.AddUnique(TEXT("RLChamberDoor"));
		Mesh->SetCollisionObjectType(ECC_WorldStatic);
		Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		if (!Mesh->IsQueryCollisionEnabled()) { Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly); }
	}
	Door->SetActorHiddenInGame(bOpen);
	Door->SetActorEnableCollision(!bOpen);
	if (!bAnimate || bWasOpen == bOpen || !Mesh || !Mesh->GetStaticMesh()) { return; }

	const float Height = Mesh->Bounds.BoxExtent.Z * 2.0f;
	if (Height <= KINDA_SMALL_NUMBER) { return; }
	// Collision switches immediately. Only the transient panel moves.
	Door->SetActorHiddenInGame(false);
	auto* Panel = NewObject<UStaticMeshComponent>(Door, NAME_None, RF_Transient, Mesh);
	Panel->SetMobility(EComponentMobility::Movable);
	Panel->SetCollisionProfileName(TEXT("NoCollision"));
	Panel->SetGenerateOverlapEvents(false);
	Panel->SetCanEverAffectNavigation(false);
	Panel->SetupAttachment(Mesh);
	Panel->SetRelativeTransform(FTransform::Identity);
	Panel->RegisterComponent();
	Panel->SetWorldLocation(Mesh->GetComponentLocation() - FVector(0, 0, bOpen ? 0.0f : Height));
	Mesh->SetVisibility(false);
	DoorMotions.Add({Mesh, Panel, Height, bOpen});
	SetComponentTickEnabled(true);
}

void URLLinearChamberComponent::UpdateDoorMotions(float DeltaTime)
{
	for (int32 Index = DoorMotions.Num() - 1; Index >= 0; --Index)
	{
		auto& Motion = DoorMotions[Index];
		auto* Mesh = Motion.DoorMesh.Get();
		auto* Visual = Motion.Panel.Get();
		Motion.Elapsed += DeltaTime;
		if (!Mesh || !Visual || Motion.Elapsed >= DoorMotionDuration)
		{
			FinishDoorMotion(Index);
			continue;
		}
		const float Alpha = FMath::SmoothStep(0.0f, 1.0f, Motion.Elapsed / DoorMotionDuration);
		Visual->SetWorldLocation(Mesh->GetComponentLocation() - FVector(0, 0, Motion.Height * (Motion.bOpening ? Alpha : 1.0f - Alpha)));
	}
}

void URLLinearChamberComponent::FinishDoorMotion(int32 Index)
{
	const auto& Motion = DoorMotions[Index];
	if (auto* Mesh = Motion.DoorMesh.Get())
	{
		if (auto* Door = Mesh->GetOwner()) { Door->SetActorHiddenInGame(Motion.bOpening); }
		Mesh->SetVisibility(true);
	}
	if (auto* Visual = Motion.Panel.Get()) { Visual->DestroyComponent(); }
	DoorMotions.RemoveAtSwap(Index);
}

void URLLinearChamberComponent::ApplyRoomCamera(float Length, const AActor* Bounds, float DistanceMultiplier, const AActor* Frame)
{
	auto* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	auto* Boom = Pawn ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
	if (!Boom) { return; }
	if (CameraBoom.Get() != Boom)
	{
		CameraBoom = Boom;
		DefaultArmLength = Boom->TargetArmLength;
		DefaultCameraOffset = Boom->TargetOffset;
	}
	TargetArmLength = (Length > 0 ? Length : DefaultArmLength) * FMath::Max(0.1f, DistanceMultiplier);
	CombatCameraFrame = Frame ? FBox::BuildAABB(Frame->GetActorLocation(),
		Frame->GetActorScale3D().GetAbs() * FVector(100, 100, 0)) : FBox(ForceInit);
	CameraBounds = Bounds
		? FBox::BuildAABB(Bounds->GetActorLocation(), Bounds->GetActorScale3D().GetAbs() * ARLRoomCameraBounds::HalfExtentPerScale)
		: FBox(ForceInit);
	SetComponentTickEnabled(true);
}

void URLLinearChamberComponent::UpdateRoomCamera(float DeltaTime)
{
	auto* Boom = CameraBoom.Get();
	if (!Boom || !Boom->GetOwner()) { return; }
	FVector Offset = DefaultCameraOffset;
	if (CameraBounds.IsValid)
	{
		const FVector Position = Boom->GetOwner()->GetActorLocation();
		const FVector Clamped = CameraBounds.GetClosestPointTo(Position);
		Offset += FVector(Clamped.X - Position.X, Clamped.Y - Position.Y, 0.0);
	}
	float DesiredLength = TargetArmLength;
	if (CombatCameraFrame.IsValid)
	{
		auto* Controller = UGameplayStatics::GetPlayerController(this, 0);
		auto* Local = Controller ? Controller->GetLocalPlayer() : nullptr;
		FSceneViewProjectionData View;
		if (Local && Local->ViewportClient && Local->ViewportClient->Viewport &&
			Local->GetProjectionData(Local->ViewportClient->Viewport, View))
		{
			FBox Visible = CombatCameraFrame;
			const FVector Pawn = Boom->GetOwner()->GetActorLocation();
			Visible += FVector(Pawn.X, Pawn.Y, CombatCameraFrame.Min.Z);
			const FVector Center = Visible.GetCenter();
			// Reserve tracking slack so following the player inside the frame never changes zoom.
			constexpr double FollowFraction = 0.05;
			const FVector FollowTarget = CameraBounds.IsValid ? CameraBounds.GetClosestPointTo(Pawn) : Pawn;
			const FVector Follow = Visible.GetClosestPointTo(FollowTarget) - Center;
			// Aim at the combat floor. Account for depth variation across the tilted view.
			Offset = Center + Follow * FollowFraction - Boom->GetComponentLocation() - Boom->GetTargetRotation().RotateVector(Boom->SocketOffset);
			const FRotationMatrix Axes(Boom->GetTargetRotation());
			const double Horizontal = View.ProjectionMatrix.M[0][0] / 0.90;
			const double Vertical = View.ProjectionMatrix.M[1][1] / 0.90;
			double Length = 1.0;
			for (int32 X : {-1, 1})
			{
				for (int32 Y : {-1, 1})
				{
					const FVector Corner = Visible.GetExtent() * (1.0 + FollowFraction) * FVector(X, Y, 0);
					const FVector Relative = Axes.InverseTransformVector(Corner);
					Length = FMath::Max(Length, FMath::Max(FMath::Abs(Relative.Y)*Horizontal,
						FMath::Abs(Relative.Z)*Vertical) - Relative.X);
				}
			}
			DesiredLength = Length;
		}
	}
	Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, DesiredLength, DeltaTime, 4.0f);
	const FVector Smoothed = FMath::VInterpTo(Boom->TargetOffset - MirrorCameraKick, Offset, DeltaTime, 6.0f);
	MirrorCameraKick = FVector::ZeroVector;
	if (MirrorLockTime >= 0)
	{
		const float Age = static_cast<float>(GetWorld()->GetTimeSeconds() - MirrorLockTime);
		const float Progress = FMath::Clamp(Age / MirrorCameraKickSeconds, 0.0f, 1.0f);
		if (Progress >= 1.0f) { MirrorLockTime = -1; }
		else
		{
			const float Pulse = FMath::Sin(Progress * 4.0f * PI) * FMath::Square(1.0f - Progress);
			MirrorCameraKick = FVector(0.0f, 12.0f, 24.0f) * Pulse;
		}
	}
	Boom->TargetOffset = Smoothed + MirrorCameraKick;
}

void URLLinearChamberComponent::ResetRoomCamera()
{
	while (!DoorMotions.IsEmpty()) { FinishDoorMotion(DoorMotions.Num() - 1); }
	if (auto* Boom = CameraBoom.Get())
	{
		Boom->TargetArmLength = DefaultArmLength;
		Boom->TargetOffset = DefaultCameraOffset;
	}
	CameraBounds = FBox(ForceInit);
	CombatCameraFrame = FBox(ForceInit);
	MirrorCameraKick = FVector::ZeroVector;
	CameraBoom.Reset();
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
		if (auto* RallyBoss = Cast<ARLOverloadRallyBoss>(Boss)) { RallyBoss->StartRallyEncounter(NormalShot); }
	}
	if (Encounter == ERLChamberEncounter::Mirror)
	{
		if (auto* ShieldBoss = Cast<ARLDirectionalShieldBoss>(Boss))
		{
			ShieldBoss->ConfigureChamberStrafe(Origin);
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
	SetComponentTickEnabled(CameraBoom.IsValid() ||
		(Encounter != ERLChamberEncounter::Cover && Encounter != ERLChamberEncounter::Legacy));
}

void URLLinearChamberComponent::ClearEncounter()
{
	UpdateMirrorPossession(nullptr);
	SetComponentTickEnabled(CameraBoom.IsValid() || MirrorLowerEndTime > 0 || !DoorMotions.IsEmpty());
	StopCrossfire();
	ClearExplosiveBoss();
	RightTwin.Reset();
	if (auto* Boss = ActiveBoss.Get())
	{
		if (auto* RallyBoss = Cast<ARLOverloadRallyBoss>(Boss)) { RallyBoss->StopRallyEncounter(); }
		if (auto* Laser = Boss->FindComponentByClass<URLBossLaserComponent>()) { Laser->SetBeatControlled(false); }
	}
	for (AStaticMeshActor* Panel : EncounterPanels) { if (IsValid(Panel)) { Panel->Destroy(); } }
	EncounterPanels.Reset();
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
	UpdateDoorMotions(DeltaTime);
	UpdateMirrorDeployment();
	UpdateRoomCamera(DeltaTime);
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
	if (ActiveEncounter == ERLChamberEncounter::Mirror && Boss->IsA<ARLDirectionalShieldBoss>())
	{
		UpdateMirrorPossession(Boss);
	}
	if (ActiveEncounter == ERLChamberEncounter::CrossReturnTwins)
	{
		auto* Other = RightTwin.Get();
		if (Other && Other->IsPoolActive() && !Other->IsSpawning() && Elapsed >= NextTwinShotTime)
		{
			auto* Shooter = bFireRightTwinNext ? static_cast<ARLEnemyCharacter*>(Other) : Boss;
			if (Shooter->FireTutorialProjectile(NormalShot))
			{
				bFireRightTwinNext = !bFireRightTwinNext;
				NextTwinShotTime = Elapsed + 1.6f;
			}
		}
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
	RightTwin = &Right;
	Left.LinkTwin(Right, true);
	Right.LinkTwin(Left, false);
	NextTwinShotTime = 0.65f;
	bFireRightTwinNext = false;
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
	if (Boss && Boss->IsRallyOpportunity())
	{
		return NSLOCTEXT("ReflectionLab", "RallyOpeningCue", "PARRY THE PURPLE SHOT");
	}
	if (!Boss || !Boss->IsRallyInProgress())
	{
		return NSLOCTEXT("ReflectionLab", "RallyOrdinaryCombat", "PARRY THE SHOTS  /  ROLL THROUGH THE RING");
	}
	return FText::Format(NSLOCTEXT("ReflectionLab", "RallyOverloadProgress", "OVERLOAD {0}/{1}  /  RETURN THE SAME SHOT"),
		Boss ? Boss->GetOverloadCount() : 0, Boss ? Boss->GetRequiredReturns() : 3);
}

bool URLLinearChamberComponent::TryStrikeRallyBoss(APawn* Player, FHitResult& OutHit)
{
	auto* Boss = Cast<ARLOverloadRallyBoss>(ActiveBoss.Get());
	return Boss && Player && Boss->IsExposed() && Boss->TryGetBatHit(*Player, OutHit) && Boss->TakeBatHit(4.0f, Player) > 0.0f;
}
