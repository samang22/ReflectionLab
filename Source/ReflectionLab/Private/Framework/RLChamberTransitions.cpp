#include "Framework/RLChamberTransitions.h"
#include "Framework/RLUserOptions.h"

#include "Combat/RLImpactMarks.h"
#include "RLApproachCamera.h"
#include "Enemies/RLOverloadRallyBoss.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Framework/RLRoomCameraBounds.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "SceneView.h"

namespace
{
	constexpr float DoorMotionDuration = 0.4f;
	constexpr float MirrorCameraKickSeconds = 0.22f;
}

void FRLChamberDoors::FinishAll()
{
	while (IsMoving()) { FinishDoorMotion(DoorMotions.Num() - 1); }
}

void FRLChamberDoors::Set(AActor* Door, bool bOpen, bool bAnimate)
{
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
	if (!bAnimate || bWasOpen == bOpen || !Mesh || !Mesh->GetStaticMesh())
	{
		if (Mesh && bOpen) { URLImpactMarks::TransferSurfaceMarks(*Mesh, nullptr); }
		return;
	}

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
	URLImpactMarks::TransferSurfaceMarks(*Mesh, Panel);
	Mesh->SetVisibility(false);
	DoorMotions.Add({Mesh, Panel, Height, bOpen});
}

void FRLChamberDoors::Update(float DeltaTime)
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

void FRLChamberDoors::FinishDoorMotion(int32 Index)
{
	const auto& Motion = DoorMotions[Index];
	if (auto* Mesh = Motion.DoorMesh.Get())
	{
		if (auto* Door = Mesh->GetOwner()) { Door->SetActorHiddenInGame(Motion.bOpening); }
		Mesh->SetVisibility(true);
	}
	if (auto* Visual = Motion.Panel.Get())
	{
		URLImpactMarks::TransferSurfaceMarks(*Visual, Motion.bOpening ? nullptr : Motion.DoorMesh.Get());
		Visual->DestroyComponent();
	}
	DoorMotions.RemoveAtSwap(Index);
}

void FRLChamberCamera::Apply(USpringArmComponent& Arm, float Length, const AActor* Bounds, float DistanceMultiplier, const AActor* Frame)
{
	auto* Boom = &Arm;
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
}

void FRLChamberCamera::Update(float DeltaTime, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Enemies)
{
	auto* Boom = CameraBoom.Get();
	if (!Boom || !Boom->GetOwner()) { return; }
	const FRLUserOptions& Options = FRLUserOptions::Get(Boom);
	// Manual zoom must keep the player visible even at the closest setting.
	const bool bPlayerCentered = !Options.bAutoZoom || (!Enemies.IsEmpty() &&
		!(Enemies.Num() == 1 && Enemies[0].IsValid() && Enemies[0]->IsA<ARLOverloadRallyBoss>()));
	const FVector Player = Boom->GetOwner()->GetActorLocation();
	const FVector Socket = Boom->GetTargetRotation().RotateVector(Boom->SocketOffset);
	FVector Offset = bPlayerCentered ? Player - Boom->GetComponentLocation() - Socket : DefaultCameraOffset;
	if (!bPlayerCentered && CameraBounds.IsValid)
	{
		const FVector Clamped = CameraBounds.GetClosestPointTo(Player);
		Offset += FVector(Clamped.X - Player.X, Clamped.Y - Player.Y, 0.0);
	}
	float DesiredLength = TargetArmLength;
	float ZoomSpeed = 4.f;
	float SafetyLength = 0.f;
	const FVector PreviousOffset = Boom->TargetOffset - MirrorCameraKick;
	const auto SmoothOffset = [&]() { return bPlayerCentered ? Offset : FMath::VInterpTo(PreviousOffset, Offset, DeltaTime, 6.f); };
	if (!Options.bAutoZoom)
	{
		ApproachZoom = TargetArmLength;
		ZoomInDelay = 0.f;
	}
	else if (!Enemies.IsEmpty() || CombatCameraFrame.IsValid)
	{
		auto* Controller = UGameplayStatics::GetPlayerController(Boom, 0);
		auto* Local = Controller ? Controller->GetLocalPlayer() : nullptr;
		FSceneViewProjectionData View;
		if (Local && Local->ViewportClient && Local->ViewportClient->Viewport &&
			Local->GetProjectionData(Local->ViewportClient->Viewport, View))
		{
			if (!Enemies.IsEmpty())
			{
				TArray<FVector, TInlineAllocator<16>> Points;
				for (const auto& Target : Enemies)
				{
					const auto* Enemy = Target.Get();
					if (!Enemy || !Enemy->IsPoolActive()) { continue; }
					if (Enemy->IsA<ARLOverloadRallyBoss>())
					{
						RLApproachCamera::AddDuelBounds(Points, Boom->GetOwner()->GetActorLocation(), Enemy->GetActorLocation());
						break;
					}
					if (bRallyApproach)
					{
						const auto* Practice = Enemy->FindComponentByClass<URLChamberPracticeComponent>();
						if (Practice && Practice->IsInRallyDuel())
						{
							Points.Reset();
							Points.Add(Enemy->GetActorLocation());
							break;
						}
					}
					RLApproachCamera::ConsiderNearest(Points, Player, Enemy->GetActorLocation());
				}
				FVector Center = bPlayerCentered ? FVector::ZeroVector : DefaultCameraOffset + Socket;
				const FVector2D Projection(View.ProjectionMatrix.M[0][0], View.ProjectionMatrix.M[1][1]);
				const bool bKeepDistance = bAssaultReinforced && !Points.IsEmpty() &&
					RLApproachCamera::PanSafetyLength(Player, Points, Boom->GetTargetRotation(), Projection, Player) <= Boom->TargetArmLength;
				float Required = RLApproachCamera::Fit(Player, Points, Boom->GetTargetRotation(),
					Projection, bPlayerCentered ? FBox(Player, Player) : CameraBounds, TargetArmLength, Center);
				if (!Points.IsEmpty())
				{
					if (!bPlayerCentered) { Offset = Center - Boom->GetComponentLocation() - Socket; }
					// New reserves may enter from outside the view. Only the player needs an edge correction.
					const TConstArrayView<FVector> SafetyPoints = bAssaultReinforced ? TConstArrayView<FVector>() : TConstArrayView<FVector>(Points);
					SafetyLength = RLApproachCamera::PanSafetyLength(Player, SafetyPoints, Boom->GetTargetRotation(),
						Projection, Boom->GetComponentLocation() + Socket + SmoothOffset());
				}
				if (bKeepDistance)
				{
					const float Limit = FMath::Max(TargetArmLength, Boom->TargetArmLength);
					Required = FMath::Min(Required, Limit);
					ApproachZoom = FMath::Min(ApproachZoom, Limit);
				}
				RLApproachCamera::UpdateZoom(Required, DeltaTime, ApproachZoom, ZoomInDelay, SafetyLength);
				DesiredLength = ApproachZoom;
				ZoomSpeed = DesiredLength > Boom->TargetArmLength ? 10.f : 3.f;
			}
			else
			{
				FBox Visible = CombatCameraFrame;
				Visible += FVector(Player.X, Player.Y, CombatCameraFrame.Min.Z);
				const FVector Center = Visible.GetCenter();
				// Reserve tracking slack so following the player inside the frame never changes zoom.
				constexpr double FollowFraction = 0.05;
				const FVector FollowTarget = CameraBounds.IsValid ? CameraBounds.GetClosestPointTo(Player) : Player;
				const FVector Follow = Visible.GetClosestPointTo(FollowTarget) - Center;
				// Aim at the combat floor. Account for depth variation across the tilted view.
				Offset = Center + Follow * FollowFraction - Boom->GetComponentLocation() - Socket;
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
	}
	Boom->TargetArmLength = Options.bAutoZoom
		? RLApproachCamera::StepZoom(Boom->TargetArmLength, DesiredLength, SafetyLength, DeltaTime, ZoomSpeed)
		: RLApproachCamera::StepManualZoom(Boom->TargetArmLength, Options.CameraDistance, Boom->GetWorld()->GetTime().GetDeltaRealTimeSeconds());
	const FVector Smoothed = SmoothOffset();
	MirrorCameraKick = FVector::ZeroVector;
	if (MirrorLockTime >= 0)
	{
		const float Age = static_cast<float>(Boom->GetWorld()->GetTimeSeconds() - MirrorLockTime);
		const float Progress = FMath::Clamp(Age / MirrorCameraKickSeconds, 0.0f, 1.0f);
		if (Progress >= 1.0f) { MirrorLockTime = -1; }
		else
		{
			const float Pulse = FMath::Sin(Progress * 4.0f * PI) * FMath::Square(1.0f - Progress);
			MirrorCameraKick = FVector(0.0f, 12.0f, 24.0f) * Pulse * Options.Shake;
		}
	}
	Boom->TargetOffset = Smoothed + MirrorCameraKick;
}

void FRLChamberCamera::Reset()
{
	if (auto* Boom = CameraBoom.Get())
	{
		Boom->TargetArmLength = DefaultArmLength;
		Boom->TargetOffset = DefaultCameraOffset;
	}
	CameraBounds = FBox(ForceInit);
	CombatCameraFrame = FBox(ForceInit);
	MirrorCameraKick = FVector::ZeroVector;
	CameraBoom.Reset();
}
