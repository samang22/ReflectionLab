#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLRingAttackPoolSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLRingWallPoolTest, "ReflectionLab.Combat.RingWallPool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLRingWallPoolTest::RunTest(const FString& Parameters)
{
	const auto Settings = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr,
		true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("World"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	auto AddBlocker = [World](const FVector& Location, const FVector& Extent)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->SetBoxExtent(Extent);
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->RegisterComponent();
		Box->SetWorldLocation(Location);
		return Box;
	};
	AddBlocker(FVector(0, 0, -5), FVector(2000, 2000, 5));
	AddBlocker(FVector(300, 0, 200), FVector(20, 500, 200));
	URLRingAttackDataAsset* Data = NewObject<URLRingAttackDataAsset>();
	Data->Settings.StartRadius = 50;
	Data->Settings.ExpansionSpeed = 1000;
	Data->Settings.ActiveDuration = 10.0f;
	Data->Settings.FadeOutDuration = 0.4f;
	URLRingAttackPoolSubsystem* Pool = World->GetSubsystem<URLRingAttackPoolSubsystem>();
	ARLExpandingRingAttack* Ring = Pool->AcquireRing(FTransform::Identity, nullptr, nullptr, Data, false);
	if (TestNotNull(TEXT("Ring"), Ring))
	{
		TestTrue(TEXT("Manual ring waits in the active pool"), Ring->IsPoolActive());
		TestTrue(TEXT("Start ring"), Ring->StartAttack());
		TestEqual(TEXT("The lifetime includes fade and is capped at 5 seconds"), Ring->GetLifeSpan(), 5.0f);
		Ring->Tick(0.8f);

		auto* Visual = Ring->FindComponentByClass<UInstancedStaticMeshComponent>();
		FTransform Segment;
		TestTrue(TEXT("The ring remains visible after reaching a wall"), Ring->IsPoolActive() && !Ring->IsHidden());
		TestTrue(TEXT("The ring segment extends past the far edge of the wall"),
			Visual->GetInstanceTransform(0, Segment) && Segment.GetLocation().X > 320.0);
		auto* Material = Cast<UMaterialInstanceDynamic>(Visual->GetMaterial(0));
		if (TestNotNull(TEXT("Fade material"), Material))
		{
			TestEqual(TEXT("Crossing a wall does not start the fade"), Material->K2_GetScalarParameterValue(TEXT("FadeOpacity")), 1.0f);
		}
		Ring->Tick(3.81f);
		Ring->Tick(0.2f);
		if (Material) { TestEqual(TEXT("Halfway fade opacity"), Material->K2_GetScalarParameterValue(TEXT("FadeOpacity")), 0.5f); }
		Ring->Tick(0.21f);
		TestFalse(TEXT("The ring returns to the pool after the scheduled fade"), Ring->IsPoolActive());
		TestTrue(TEXT("Returned ring hidden"), Ring->IsHidden());
		TestFalse(TEXT("Returned ring stops ticking"), Ring->IsActorTickEnabled());

		ARLExpandingRingAttack* Reused = Pool->AcquireRing(FTransform::Identity, nullptr, nullptr, Data, true);
		TestEqual(TEXT("Same ring reused"), Reused, Ring);
		if (Material) { TestEqual(TEXT("Reuse restores opacity"), Material->K2_GetScalarParameterValue(TEXT("FadeOpacity")), 1.0f); }
		Ring->BeginFadeOut();
		Ring->Tick(1.0f);
		TestFalse(TEXT("Early fade also returns the ring to the pool"), Ring->IsPoolActive());
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
