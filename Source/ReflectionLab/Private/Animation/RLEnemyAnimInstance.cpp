#include "Animation/RLEnemyAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "AnimNodes/AnimNode_BlendSpacePlayer.h"
#include "AnimNodes/AnimNode_LayeredBoneBlend.h"
#include "AnimNodes/AnimNode_TwoWayBlend.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLRobotMinionCharacter.h"
#include "Enemies/Components/RLBossLaserComponent.h"
#include "Engine/SkeletalMesh.h"
#include "KismetAnimationLibrary.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "GameFramework/CharacterMovementComponent.h"
#include "Enemies/Components/RLEnemyFeedbackComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#endif

namespace
{
	struct FRLEnemyBlendNode : FAnimNode_TwoWayBlend
	{
		FRLEnemyBlendNode()
		{
			AlphaInputType = EAnimAlphaInputType::Bool;
			bAlphaBoolEnabled = false;
			bResetChildOnActivation = true;
		}

		float GetMovementWeight() const { return InternalBlendAlpha; }
	};

	struct FRLEnemyShootLayer : FAnimNode_LayeredBoneBlend
	{
		explicit FRLEnemyShootLayer(FRLEnemyBlendNode& InLocomotion)
			: Locomotion(InLocomotion)
		{
			BasePose.SetLinkNode(&Locomotion);
			AddPose();
			auto& Spine = LayerSetup[0].BranchFilters.AddDefaulted_GetRef();
			Spine.BoneName = TEXT("spine_01");
			Spine.BlendDepth = 1;
			bMeshSpaceRotationBlend = true;
		}

		virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override
		{
			BlendWeights[0] = ShotBlend.ApplyTo(bShooting, Context.GetDeltaTime());
			FAnimNode_LayeredBoneBlend::Update_AnyThread(Context);
			if (!bHasRelevantPoses) { return; }

			// Keep the authored stance at rest. Fade only the non-spine bones
			// out of the shot as the locomotion graph blends into its stride.
			const float Stance = BlendWeights[0] * (1.f - Locomotion.GetMovementWeight());
			for (int32 Index = 0; Index < CurrentBoneBlendWeights.Num(); ++Index)
			{
				if (DesiredBoneBlendWeights[Index].BlendWeight == 0.f)
				{
					CurrentBoneBlendWeights[Index].BlendWeight = Stance;
				}
			}
		}

		FRLEnemyBlendNode& Locomotion;
		FInputAlphaBoolBlend ShotBlend;
		bool bShooting = false;
	};
}

// Native pose graph: locomotion plus a one-shot shooting overlay. UObject data is
// copied on the game thread; pose evaluation only touches the proxy's nodes.
struct FRLEnemyAnimInstanceProxy : FAnimInstanceProxy
{
	explicit FRLEnemyAnimInstanceProxy(UAnimInstance* Instance)
		: FAnimInstanceProxy(Instance)
	{
		LocomotionBlend.A.SetLinkNode(&IdlePlayer);
		LocomotionBlend.B.SetLinkNode(&MovementPlayer);
		Blend.A.SetLinkNode(&LocomotionBlend);
		Blend.B.SetLinkNode(&ShootPlayer);
		ShootLayer.BlendPoses[0].SetLinkNode(&ShootPlayer);
	}

	virtual void Initialize(UAnimInstance* Instance) override
	{
		const URLEnemyAnimInstance* EnemyInstance = CastChecked<URLEnemyAnimInstance>(Instance);
		const USkeletalMeshComponent* Mesh = Instance->GetSkelMeshComponent();
		const UClass* EnemyType = Mesh && Mesh->GetOwner() ? Mesh->GetOwner()->GetClass() : nullptr;
		while (EnemyType && !EnemyType->HasAnyClassFlags(CLASS_Native)) { EnemyType = EnemyType->GetSuperClass(); }
		bUseShootLayer = EnemyType == ARLEnemyCharacter::StaticClass() && EnemyInstance->MovementBlendSpace
			&& Mesh->GetBoneIndex(TEXT("spine_01")) != INDEX_NONE;
		bRobotMinion = EnemyType == ARLRobotMinionCharacter::StaticClass();
		if (bRobotMinion)
		{
			Laser = Mesh->GetOwner()->FindComponentByClass<URLBossLaserComponent>();
			const FName Parts[] = {TEXT("body_13"), TEXT("head_0"), TEXT("arml_6"), TEXT("armr_9"), TEXT("wheel_12")};
			for (int32 I = 0; I < UE_ARRAY_COUNT(Parts); ++I) { RobotBones[I] = Mesh->GetBoneIndex(Parts[I]); }
		}
		const FName Joints[] = {TEXT("spine_01"), TEXT("spine_03"), TEXT("head"), TEXT("upperarm_l"), TEXT("upperarm_r")};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Joints); ++I)
		{
			ImpactBones[I] = Mesh ? Mesh->GetBoneIndex(Joints[I]) : INDEX_NONE;
		}
		FAnimInstanceProxy::Initialize(Instance);
		IdlePlayer.SetSequence(EnemyInstance->IdleAnimation);
		IdlePlayer.SetLoopAnimation(true);
		MovementPlayer.SetBlendSpace(EnemyInstance->MovementBlendSpace);
		MovementPlayer.SetLoop(true);
		MovementSequencePlayer.SetSequence(EnemyInstance->MovementAnimation);
		MovementSequencePlayer.SetLoopAnimation(true);
		LocomotionBlend.B.SetLinkNode(EnemyInstance->MovementBlendSpace
			? static_cast<FAnimNode_Base*>(&MovementPlayer)
			: static_cast<FAnimNode_Base*>(&MovementSequencePlayer));
		LocomotionBlend.AlphaBoolBlend.BlendInTime = EnemyInstance->BlendTime;
		LocomotionBlend.AlphaBoolBlend.BlendOutTime = EnemyInstance->BlendTime;
		ShootPlayer.SetSequence(EnemyInstance->ShootAnimation);
		ShootPlayer.SetLoopAnimation(false);
		ShootPlayer.SetPlayRate(EnemyInstance->ShootPlayRate);
		Blend.AlphaBoolBlend.BlendInTime = EnemyInstance->BlendTime;
		Blend.AlphaBoolBlend.BlendOutTime = EnemyInstance->BlendTime;
		ShootLayer.ShotBlend.BlendInTime = EnemyInstance->BlendTime;
		ShootLayer.ShotBlend.BlendOutTime = EnemyInstance->BlendTime;
		ShootLayer.ShotBlend.Reinitialize();
	}

	virtual FAnimNode_Base* GetCustomRootNode() override
	{
		if (bUseShootLayer) { return &ShootLayer; }
		return &Blend;
	}

	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override
	{
		OutNodes.Add(&IdlePlayer);
		OutNodes.Add(&MovementPlayer);
		OutNodes.Add(&MovementSequencePlayer);
		OutNodes.Add(&LocomotionBlend);
		OutNodes.Add(&ShootPlayer);
		OutNodes.Add(GetCustomRootNode());
	}

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
		const URLEnemyAnimInstance* EnemyInstance = CastChecked<URLEnemyAnimInstance>(Instance);
		if (LastResetSerial != EnemyInstance->ResetSerial)
		{
			IdlePlayer.SetAccumulatedTime(0.0f);
			MovementSequencePlayer.SetAccumulatedTime(0.0f);
			ShootPlayer.SetAccumulatedTime(0.0f);
			ShootLayer.ShotBlend.Reinitialize();
			bSpinningUp = false;
			LastResetSerial = EnemyInstance->ResetSerial;
		}
		// Dummies hold the first arms-up frame. Minions spin up the barrel and continue into the shot.
		const auto* Enemy = (bUseShootLayer || bRobotMinion) ? Cast<ARLEnemyCharacter>(EnemyInstance->TryGetPawnOwner()) : nullptr;
		const bool bAiming = Enemy && Enemy->IsPreparingShot();
		ShutdownAge = bRobotMinion && Laser.IsValid() ? Laser->GetShutdownAge() : -1.f;
		const bool bSpinUp = bRobotMinion && bAiming;
		const bool bNewShot = LastShotSerial != EnemyInstance->ShotSerial;
		const bool bHoldAim = bUseShootLayer && bAiming && !bNewShot;
		if (bHoldAim || (!bSpinningUp && (bSpinUp || bNewShot)))
		{
			ShootPlayer.SetAccumulatedTime(0.0f);
		}
		LastShotSerial = EnemyInstance->ShotSerial;
		bSpinningUp = bSpinUp;
		Blend.bAlphaBoolEnabled = bSpinUp || EnemyInstance->bIsShooting;
		ShootLayer.bShooting = bHoldAim || EnemyInstance->bIsShooting;
		LocomotionBlend.bAlphaBoolEnabled = (EnemyInstance->MovementBlendSpace || EnemyInstance->MovementAnimation)
			&& EnemyInstance->IsMoving();
		MovementPlayer.SetPosition(FVector(EnemyInstance->Direction, EnemyInstance->GroundSpeed, 0.0f));
		ShootPlayer.SetPlayRate(bHoldAim ? 0.f : EnemyInstance->ShootPlayRate);
		// PreUpdate runs before NativeUpdateAnimation advances this frame's pose clock.
		HitAge = EnemyInstance->ImpactAge + DeltaSeconds;
		if (HitAge < .30f && Instance->GetSkelMeshComponent())
		{
			const FQuat ToMesh = Instance->GetSkelMeshComponent()->GetComponentQuat().Inverse();
			BendAxis = ToMesh.RotateVector(FVector::CrossProduct(FVector::UpVector, EnemyInstance->ImpactDirection));
			TwistAxis = ToMesh.RotateVector(FVector::UpVector);
			Bend = FMath::DegreesToRadians(EnemyInstance->ImpactDegrees);
			Twist = FMath::DegreesToRadians(EnemyInstance->ImpactTwist);
		}
	}

	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override
	{
		if (ShutdownAge >= 0.f && InRootNode == GetCustomRootNode())
		{
			EvaluateAnimationNode_WithRoot(Output, InRootNode);
			ApplyShutdown(Output);
			return true;
		}
		if (HitAge >= .30f || ImpactBones[0] == INDEX_NONE || InRootNode != GetCustomRootNode()) { return false; }
		EvaluateAnimationNode_WithRoot(Output, InRootNode);
		// Compose over the current aim and stride. Work entirely in compact-pose space on the worker.
		const auto Kick = [&](int32 Joint, float Delay, float Weight)
		{
			if (HitAge <= Delay || ImpactBones[Joint] == INDEX_NONE) { return; }
			const auto Bone = Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(ImpactBones[Joint]));
			if (!Output.Pose.IsValidIndex(Bone)) { return; }
			const float T = HitAge - Delay;
			const float Amount = Weight * FMath::Sin(T * 33.f) * FMath::Exp(-T * 15.f) * 1.85f *
				(1.f - FMath::SmoothStep(.22f, .30f, HitAge));
			FQuat Parent = FQuat::Identity;
			for (auto I = Output.Pose.GetParentBoneIndex(Bone); I.IsValid(); I = Output.Pose.GetParentBoneIndex(I))
			{
				Parent = Output.Pose[I].GetRotation() * Parent;
			}
			const FQuat Rotation = FQuat(TwistAxis, Twist * Amount) * FQuat(BendAxis, Bend * Amount);
			auto& Local = Output.Pose[Bone];
			Local.SetRotation((Parent.Inverse() * Rotation * Parent * Local.GetRotation()).GetNormalized());
		};
		Kick(0, 0.f, .64f);
		Kick(1, .009f, .36f);
		Kick(2, .036f, .62f);
		Kick(3, .022f, .76f);
		Kick(4, .029f, .76f);
		return true;
	}

	void ApplyShutdown(FPoseContext& Output) const
	{
		const auto Part = [&](int32 Index) -> FTransform*
		{
			if (RobotBones[Index] == INDEX_NONE) { return nullptr; }
			const auto Bone = Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(RobotBones[Index]));
			return Output.Pose.IsValidIndex(Bone) ? &Output.Pose[Bone] : nullptr;
		};
		FTransform* Body = Part(0);
		if (!Body) { return; }
		const float T = ShutdownAge;
		const float Weight = 1.f - FMath::SmoothStep(1.8f, 2.28f, T);
		const float Kick = FMath::Sin(PI*FMath::Clamp(T/.18f, 0.f, 1.f));
		const float Drop = FMath::SmoothStep(.09f,.33f,T);
		const float Settle = FMath::Max(0.f,T-.33f);
		const float Bounce = FMath::Sin(Settle*30.f)*FMath::Exp(-Settle*10.f);
		// The imported chassis faces -Y. Keep the wheel grounded as the housing tips.
		const FQuat Old = Body->GetRotation();
		const FQuat Pitch(FVector::ForwardVector, FMath::DegreesToRadians(Weight*(25.f*Drop - 13.f*Kick - 8.f*Bounce)));
		const FQuat Roll(FVector::RightVector, FMath::DegreesToRadians(Weight*(7.f*Drop + 4.f*Bounce)));
		Body->SetRotation((Roll*Pitch*Old).GetNormalized());
		const FQuat Inverse = Body->GetRotation().Inverse();
		if (auto* Wheel = Part(4))
		{
			Wheel->SetRotation((Inverse*Old*Wheel->GetRotation()).GetNormalized());
			Wheel->SetTranslation(Inverse.RotateVector(Old.RotateVector(Wheel->GetTranslation())));
		}
		for (int32 I=1; I<=3; ++I)
		{
			auto* Joint = Part(I);
			if (!Joint) { continue; }
			const float Lag = FMath::SmoothStep(.1f + I*.035f, .36f + I*.035f, T);
			const FVector Axis = I == 1 ? FVector::ForwardVector : FVector::RightVector;
			const float Degrees = I == 1 ? 20.f : (I == 2 ? 29.f : -34.f);
			const FQuat Swing(Axis, FMath::DegreesToRadians(Degrees*Weight*Lag));
			Joint->SetRotation((Inverse*Swing*Body->GetRotation()*Joint->GetRotation()).GetNormalized());
		}
	}

	TWeakObjectPtr<URLBossLaserComponent> Laser;
	int32 RobotBones[5] = {};
	float ShutdownAge = -1.f;
	int32 ImpactBones[5] = {};
	FVector BendAxis = FVector::RightVector;
	FVector TwistAxis = FVector::UpVector;
	float Bend = 0.f, Twist = 0.f, HitAge = 1.f;

	FAnimNode_SequencePlayer_Standalone IdlePlayer;
	FAnimNode_SequencePlayer_Standalone ShootPlayer;
	FAnimNode_BlendSpacePlayer_Standalone MovementPlayer;
	FAnimNode_SequencePlayer_Standalone MovementSequencePlayer;
	FRLEnemyBlendNode LocomotionBlend;
	FRLEnemyShootLayer ShootLayer{LocomotionBlend};
	bool bUseShootLayer = false;
	bool bRobotMinion = false;
	bool bSpinningUp = false;
	FRLEnemyBlendNode Blend;
	uint32 LastShotSerial = 0;
	uint32 LastResetSerial = 0;
};

URLEnemyAnimInstance::URLEnemyAnimInstance()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleFinder(
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/Animations/A_Enemy_Idle.A_Enemy_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> ShootFinder(
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/Animations/A_Enemy_Shoot.A_Enemy_Shoot"));
	IdleAnimation = IdleFinder.Object;
	ShootAnimation = ShootFinder.Object;
	static ConstructorHelpers::FObjectFinder<UBlendSpace> MovementFinder(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
	MovementBlendSpace = MovementFinder.Object;
}

void URLEnemyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	ResetCombatAnimation();
}

void URLEnemyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (ImpactAge < .30f) { ImpactAge += DeltaSeconds; }
	const ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(TryGetPawnOwner());
	const FVector Velocity = Enemy && Enemy->IsPoolActive() ? Enemy->GetVelocity() : FVector::ZeroVector;
	GroundSpeed = Velocity.Size2D();
	Direction = Enemy ? UKismetAnimationLibrary::CalculateDirection(Velocity, Enemy->GetActorRotation()) : 0.0f;
	ShootTimeRemaining = Enemy && Enemy->IsPoolActive()
		? FMath::Max(0.0f, ShootTimeRemaining - DeltaSeconds) : 0.0f;
	bIsShooting = ShootTimeRemaining > 0.0f;
}

void URLEnemyAnimInstance::PlayShootAnimation()
{
	if (!ShootAnimation)
	{
		return;
	}
	ShootTimeRemaining = ShootAnimation->GetPlayLength() / FMath::Max(0.1f, ShootPlayRate);
	bIsShooting = ShootTimeRemaining > 0.0f;
	++ShotSerial;
}

void URLEnemyAnimInstance::ReactToHit(const FVector& WorldDirection, float Degrees, bool bBat)
{
	ImpactDirection = WorldDirection.GetSafeNormal2D();
	if (ImpactDirection.IsNearlyZero()) { ImpactDirection = -GetSkelMeshComponent()->GetRightVector().GetSafeNormal2D(); }
	ImpactDegrees = Degrees;
	ImpactTwist = bBat ? (ImpactTwist > 0.f && ImpactAge < .3f ? -14.f : 14.f) : 0.f;
	ImpactAge = 0.f;
}

void URLEnemyAnimInstance::ResetCombatAnimation()
{
	ImpactAge = 1.f;
	ImpactTwist = ImpactDegrees = 0.f;
	ShootTimeRemaining = 0.0f;
	bIsShooting = false;
	GroundSpeed = 0.0f;
	Direction = 0.0f;
	++ResetSerial;
}

FAnimInstanceProxy* URLEnemyAnimInstance::CreateAnimInstanceProxy()
{
	return new FRLEnemyAnimInstanceProxy(this);
}

void URLEnemyAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FRLEnemyAnimInstanceProxy*>(InProxy);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLEnemyAnimationTest,
	"ReflectionLab.Animation.Enemy.IdleShootAndReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLEnemyAnimationTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues WorldSettings = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr,
		true, ERHIFeatureLevel::Num, &WorldSettings);
	if (!TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);

	for (const TCHAR* Path : {
		TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLEnemyCharacter.BP_RLEnemyCharacter_C") })
	{
		UClass* EnemyClass = LoadClass<ARLEnemyCharacter>(nullptr, Path);
		if (!TestNotNull(TEXT("Enemy blueprint class"), EnemyClass))
		{
			continue;
		}
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARLEnemyCharacter* Enemy = World->SpawnActor<ARLEnemyCharacter>(
			EnemyClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
		if (!TestNotNull(TEXT("Spawned enemy"), Enemy))
		{
			continue;
		}
		USkeletalMeshComponent* Mesh = Enemy->GetMesh();
		URLEnemyAnimInstance* Instance = Cast<URLEnemyAnimInstance>(Mesh->GetAnimInstance());
		if (!TestNotNull(TEXT("Enemy uses the native anim instance"), Instance))
		{
			continue;
		}
		Mesh->TickAnimation(0.2f, false);
		Mesh->RefreshBoneTransforms();
		const int32 HandIndex = Mesh->GetBoneIndex(TEXT("hand_r"));
		TestTrue(TEXT("Manny hand bone exists"), HandIndex != INDEX_NONE);
		const FTransform IdleHand = Mesh->GetBoneTransform(HandIndex);
		TestFalse(TEXT("Enemy starts in Idle"), Instance->IsShooting());
		Instance->PlayShootAnimation();
		TestTrue(TEXT("Shot activates Shoot"), Instance->IsShooting());
		for (int32 Frame = 0; Frame < 3; ++Frame)
		{
			Mesh->TickAnimation(0.1f, false);
			Mesh->RefreshBoneTransforms();
		}
		TestFalse(TEXT("Shoot evaluates a different hand pose"),
			IdleHand.Equals(Mesh->GetBoneTransform(HandIndex), 0.001f));
		Instance->NativeUpdateAnimation(120.0f);
		TestFalse(TEXT("Completed shot returns to Idle"), Instance->IsShooting());
		Enemy->GetCharacterMovement()->Velocity = FVector(180.0f, 0.0f, 0.0f);
		Instance->NativeUpdateAnimation(0.1f);
		TestTrue(TEXT("Movement velocity activates locomotion"), Instance->IsMoving());
		auto* Walker = World->SpawnActor<ARLEnemyCharacter>(EnemyClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
		if (TestNotNull(TEXT("Walking reference"), Walker))
		{
			auto* WalkMesh = Walker->GetMesh();
			// Match the shooter's initial idle tick and movement update before comparing strides.
			WalkMesh->TickAnimation(.2f, false);
			WalkMesh->RefreshBoneTransforms();
			Walker->GetCharacterMovement()->Velocity = Enemy->GetVelocity();
			WalkMesh->GetAnimInstance()->NativeUpdateAnimation(.1f);
			const int32 Foot = Mesh->GetBoneIndex(TEXT("foot_r"));
			FTransform StrideStart;
			for (int32 Frame = 0; Frame < 10; ++Frame)
			{
				if (Frame == 5) { Instance->PlayShootAnimation(); }
				for (auto* Body : {Mesh, WalkMesh})
				{
					Body->TickAnimation(.05f, false);
					Body->RefreshBoneTransforms();
				}
				if (Frame == 4)
				{
					StrideStart = Mesh->GetBoneTransform(Foot);
					TestTrue(TEXT("Walk cycles start in sync"), StrideStart.Equals(WalkMesh->GetBoneTransform(Foot), .01f));
				}
			}
			TestTrue(TEXT("Shooting while moving"), Instance->IsMoving() && Instance->IsShooting());
			TestFalse(TEXT("Stride continues during the shot"), StrideStart.Equals(Mesh->GetBoneTransform(Foot), .01f));
			TestTrue(TEXT("Foot matches uninterrupted walking"), Mesh->GetBoneTransform(Foot).Equals(WalkMesh->GetBoneTransform(Foot), .01f));
			TestFalse(TEXT("Shooting overrides walking arm swing"), Mesh->GetBoneTransform(HandIndex).Equals(WalkMesh->GetBoneTransform(HandIndex), .01f));
			const FVector Before = Enemy->GetActorLocation();
			const int32 Head = Mesh->GetBoneIndex(TEXT("head"));
			const FVector BeforeHead = Mesh->GetBoneTransform(Head).GetLocation();
			auto* Feedback = Enemy->FindComponentByClass<URLEnemyFeedbackComponent>();
			Feedback->PlayBodyHit(FVector::RightVector, nullptr, true, false);
			TestNotNull(TEXT("A body hit flashes the actual dummy"), Mesh->GetOverlayMaterial());
			for (auto* Body : {Mesh, WalkMesh})
			{
				Body->TickAnimation(.045f, false);
				Body->RefreshBoneTransforms();
			}
			const double Recoil = Mesh->GetBoneTransform(Head).GetLocation().Y - BeforeHead.Y;
			TestTrue(FString::Printf(TEXT("Upper body recoils along the blow (%.2f cm)"), Recoil), Recoil > 4.);
			TestTrue(TEXT("Recoil leaves the moving foot on its stride"), Mesh->GetBoneTransform(Foot).Equals(WalkMesh->GetBoneTransform(Foot), .01f));
			TestTrue(TEXT("No actual knockback"), Before.Equals(Enemy->GetActorLocation()));
			Feedback->PlayBarrierBreak(FVector::ForwardVector);
			TestNull(TEXT("Barrier does not signal HP loss"), Mesh->GetOverlayMaterial());
			TestTrue(TEXT("Barrier break holds just the pose"), Mesh->bPauseAnims);
			Feedback->ResetCombatAnimation();
			Walker->Destroy();
		}
		Enemy->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		Instance->NativeUpdateAnimation(0.1f);
		TestFalse(TEXT("Stopped enemy returns to Idle"), Instance->IsMoving());
		auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
		Instance->ResetCombatAnimation();
		Attack->PrepareShot(.8f);
		TestFalse(TEXT("Keep walking until the final wind-up"), Enemy->IsPreparingShot());
		Attack->PrepareShot(.3f);
		Mesh->TickAnimation(.18f, false);
		Mesh->RefreshBoneTransforms();
		const auto AimHand = Mesh->GetBoneTransform(HandIndex);
		TestTrue(TEXT("The hand rises before any release"), Enemy->IsPreparingShot() &&
			!Instance->IsShooting() && AimHand.GetLocation().Z > IdleHand.GetLocation().Z + 15.);
		Mesh->TickAnimation(.08f, false);
		Mesh->RefreshBoneTransforms();
		TestTrue(TEXT("No recoil while aiming"), AimHand.Equals(Mesh->GetBoneTransform(HandIndex), .05f));
		Attack->StopFiring();
		TestFalse(TEXT("Interrupt drops the aim pose"), Enemy->IsPreparingShot());
		Attack->PrepareShot(.25f);
		Instance->PlayShootAnimation();
		const float ClockRate = UGameplayStatics::GetGlobalTimeDilation(World);
		auto* BodyFeedback = Enemy->FindComponentByClass<URLEnemyFeedbackComponent>();
		BodyFeedback->PlayBodyHit(FVector::ForwardVector, nullptr, false, false);
		TestTrue(TEXT("Ranged body hit freezes only target"), Mesh->bPauseAnims);
		TestEqual(TEXT("No global slowdown on ranged impact"), UGameplayStatics::GetGlobalTimeDilation(World), ClockRate);
		Enemy->ReturnToPool();
		TestFalse(TEXT("Pool release cancels local pose hold"), Mesh->bPauseAnims);
		TestNull(TEXT("Pool release removes overlay"), Mesh->GetOverlayMaterial());
		TestFalse(TEXT("Returned enemy is inactive"), Enemy->IsPoolActive());
		TestFalse(TEXT("Pool return clears Shoot"), Instance->IsShooting());
		TestFalse(TEXT("Pool return clears locomotion"), Instance->IsMoving());
		ARLEnemyCharacter* ReusedEnemy = World->GetSubsystem<URLEnemyPoolSubsystem>()
			->AcquireEnemy(EnemyClass, FTransform::Identity);
		TestTrue(TEXT("Pool reuses the same enemy"), ReusedEnemy == Enemy);
		BodyFeedback->PlayBodyHit(FVector::ForwardVector, nullptr, false, true);
		auto* Captured = BodyFeedback->DetachFinishingFlash();
		TestNotNull(TEXT("Lethal contact transfers flash to the detached pose"), Captured);
		BodyFeedback->PlayBodyHit(FVector::ForwardVector, nullptr, true, false);
		TestTrue(TEXT("New pool lease cannot change the debris flash"), Mesh->GetOverlayMaterial() != Captured);
		BodyFeedback->ResetCombatAnimation();
		TestFalse(TEXT("Pool reuse clears shot preparation"), Enemy->IsPreparingShot());
		TestFalse(TEXT("Reused enemy starts in Idle"), Instance->IsShooting());
		Enemy->Destroy();
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
