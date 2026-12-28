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
#include "Engine/SkeletalMesh.h"
#include "KismetAnimationLibrary.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "GameFramework/CharacterMovementComponent.h"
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
	}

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

void URLEnemyAnimInstance::ResetCombatAnimation()
{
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
		Enemy->ReturnToPool();
		TestFalse(TEXT("Returned enemy is inactive"), Enemy->IsPoolActive());
		TestFalse(TEXT("Pool return clears Shoot"), Instance->IsShooting());
		TestFalse(TEXT("Pool return clears locomotion"), Instance->IsMoving());
		ARLEnemyCharacter* ReusedEnemy = World->GetSubsystem<URLEnemyPoolSubsystem>()
			->AcquireEnemy(EnemyClass, FTransform::Identity);
		TestTrue(TEXT("Pool reuses the same enemy"), ReusedEnemy == Enemy);
		TestFalse(TEXT("Pool reuse clears shot preparation"), Enemy->IsPreparingShot());
		TestFalse(TEXT("Reused enemy starts in Idle"), Instance->IsShooting());
		Enemy->Destroy();
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
