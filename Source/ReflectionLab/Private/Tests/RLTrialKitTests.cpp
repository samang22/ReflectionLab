#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/RLDummyDebris.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/Components/RLHealthComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLTrialKitTest, "ReflectionLab.Campaign.TrialKits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLTrialKitTest::RunTest(const FString& Parameters)
{
	const auto Settings = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true).SetTransactional(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL Url(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(Url);
	World->InitializeActorsForPlay(Url);
	World->BeginPlay();
	auto* Pool = World->GetSubsystem<URLEnemyPoolSubsystem>();
	auto* Dummy = LoadClass<ARLEnemyCharacter>(nullptr,TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLEnemyCharacter.BP_RLEnemyCharacter_C"));
	auto* Laser = LoadClass<ARLEnemyCharacter>(nullptr,TEXT("/Game/ReflectionLab/Gameplay/Enemies/BP_RLRobotMinion.BP_RLRobotMinion_C"));
	if (!Pool || !Dummy || !Laser) { AddError(TEXT("Missing enemy assets or pool")); return false; }
	const auto Advance = [World]()
	{
		// Each component may tick only once per engine frame, even in a test world.
		++GFrameCounter;
		World->Tick(LEVELTICK_All, .05f);
	};
	using K = ERLEnemyKit;
	const FTransform Start(FVector(0,0,800));
	ARLEnemyCharacter* Last = nullptr;
	for (K Role : {K::Bomber,K::Ram,K::Guard,K::Sniper,K::Link,K::Rebound,K::Battery,K::Duelist,K::Gunner,K::Runner,K::Escort,K::Laser})
	{
		auto* Unit = Pool->AcquireEnemy(Role == K::Laser ? Laser : Dummy,Start);
		if (!TestNotNull(TEXT("Spawn"),Unit)) { return false; }
		Unit->GetCharacterMovement()->GravityScale = 0;
		auto* Rig = Unit->TrialKit.Get();
		auto* Attack = Unit->FindComponentByClass<URLEnemyAttackComponent>();
		if (Role != K::Laser)
		{
			if (Last) { TestTrue(TEXT("Reused same dummy"),Last == Unit); }
			TestTrue(TEXT("No gear before role assignment"),Rig->ActiveParts().IsEmpty() && !Rig->IsComponentTickEnabled());
			if (Role == K::Battery)
			{
				Attack->EnableOvercharge(0, MakeShared<URLEnemyAttackComponent::FEscortCounters>());
				TestTrue(TEXT("Wait for transfer pulse"), Rig->ActiveParts().IsEmpty());
				Attack->ShowOvercharge();
				if (!TestTrue(TEXT("Transfer reveals three cells"), Rig->GetRole() == Role && Rig->ActiveParts().Num() == 4)) { return false; }
			}
			else if (!TestTrue(TEXT("Equip role"), Rig->Equip(Role))) { return false; }
		}
		else { TestTrue(TEXT("Laser selected on acquire"),Rig->GetRole() == Role); }
		Last = Unit;
		for (int32 I=0; I<45 && Unit->IsSpawning(); ++I) { Advance(); }
		Advance();
		TestFalse(TEXT("Spawn completed"),Unit->IsSpawning());
		TestEqual(TEXT("Hide only robot driver"),bool(Unit->GetMesh()->bHiddenInGame),Role == K::Laser);
		if (Role == K::Laser)
		{
			auto* Collider = Unit->FindComponentByClass<USphereComponent>();
			if (!TestNotNull(TEXT("Robot shield collider"), Collider)) { return false; }
			TestTrue(TEXT("Shield still blocks at the authored height"), Collider->GetComponentLocation().Equals(Unit->GetActorLocation(), .1));
			TestTrue(TEXT("Visible shield covers tripod"), Collider->GetAttachParent()->GetComponentLocation().Equals(
				Rig->ActiveParts()[0]->GetComponentLocation(), 6.));
		}
		const auto Pieces = Rig->ActiveParts();
		if (!TestTrue(TEXT("Has detachable parts"),Pieces.Num()>=2)) { return false; }
		for (auto& Part : Pieces)
		{
			TestTrue(TEXT("Active gear is cosmetic"),Part->IsVisible() && Part->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
			TestNotNull(TEXT("Mesh has body setup"),Part->GetStaticMesh()->GetBodySetup());
			TestFalse(TEXT("Valid transform"),Part->GetComponentTransform().ContainsNaN());
		}
		Attack->PrepareShot(.4f);
		Advance();
		const FTransform Ready = Pieces[1]->GetRelativeTransform();
		Attack->OnShotSpawned.ExecuteIfBound();
		Advance();
		if (Role == K::Sniper)
		{
			TestTrue(TEXT("Shot recoils the rail"), Pieces[1]->GetRelativeLocation().X < Ready.GetLocation().X - 6.);
		}
		if (Role == K::Battery)
		{
			TestTrue(TEXT("Transfer becomes a duelist"), Rig->Equip(K::Duelist) && Rig->ActiveParts()[1]->GetStaticMesh() == Rig->Meshes.FindRef("Fist"));
			Attack->ClearOvercharge();
			TestTrue(TEXT("Promotion survives clearing the former buff"), Rig->GetRole() == K::Duelist);
			Unit->GetMesh()->SetRelativeScale3D(FVector(1.3));
			Advance();
			TestTrue(TEXT("Rally gear follows the scaled skeleton"), Rig->ActiveParts()[1]->GetRelativeScale3D().Equals(FVector(1.3), .01));
			Unit->GetMesh()->SetRelativeScale3D(FVector::OneVector);
			Rig->ResetKit();
			Attack->EnableOvercharge(0, MakeShared<URLEnemyAttackComponent::FEscortCounters>());
			Attack->ShowOvercharge();
			Advance();
		}

		const int32 Expected = Rig->ActiveParts().Num() + (Role == K::Laser ? 0 : 15);
		const FTransform Equipped = Rig->ActiveParts()[1]->GetComponentTransform();
		UStaticMesh* GearMesh = Rig->ActiveParts()[1]->GetStaticMesh();
		auto* Health = Unit->FindComponentByClass<URLHealthComponent>();
		Health->ApplyDamage(Health->GetCurrentHealth());
		TestFalse(TEXT("Released on death"),Pool->IsAcquired(Unit));
		TestTrue(TEXT("No ticking or visible kit after death"),!Rig->IsComponentTickEnabled() && Rig->ActiveParts().IsEmpty());
		int32 Bursts=0;
		bool bMatched=false;
		for (TActorIterator<ARLDummyDebris> It(World); It; ++It)
		{
			++Bursts;
			int32 Count=0;
			bool bFoundGear = false;
			for (auto* Part : TInlineComponentArray<UStaticMeshComponent*>(*It))
			{
				if (!Part->IsVisible()) { continue; }
				++Count;
				bFoundGear |= Part->GetStaticMesh() == GearMesh && Equipped.Equals(Part->GetComponentTransform(), .01);
				TestTrue(TEXT("No gameplay collision"),Part->GetCollisionEnabled()==ECollisionEnabled::PhysicsOnly &&
					Part->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Ignore &&
					Part->GetCollisionResponseToChannel(ECC_WorldDynamic)==ECR_Ignore);
			}
			bMatched |= Count == Expected && bFoundGear;
		}
		TestTrue(TEXT("Bounded pool with articulated body and equipment"),Bursts<=4 && bMatched);
	}
	for (int32 I=0; I<75; ++I) { Advance(); }
	for (TActorIterator<ARLDummyDebris> It(World); It; ++It)
	{
		TestFalse(TEXT("Debris settled"),It->IsActorTickEnabled());
		for (auto* Part : TInlineComponentArray<UStaticMeshComponent*>(*It))
		{
			TestFalse(TEXT("Debris retired"),Part->IsVisible() || Part->IsSimulatingPhysics());
		}
	}
	return true;
}
#endif
