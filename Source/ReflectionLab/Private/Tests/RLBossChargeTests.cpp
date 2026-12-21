#include "Enemies/Components/RLBossChargeMath.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Enemies/Components/RLAssaultEnemyComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Player/RLPlayerCharacter.h"
#include "Player/Components/RLHealthComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLBossChargeGeometryTest,
	"ReflectionLab.Boss.ChargeGeometryXY", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLBossChargeGeometryTest::RunTest(const FString& Parameters)
{
	const FVector Start(0, 0, 300);
	const FVector End(900, 0, 300);
	TestTrue(TEXT("Swept contact includes targets passed between frames"),
		RLBossCharge::IsWithinSweptContact(Start, End, FVector(450, 40, -2000), 50));
	TestFalse(TEXT("Outside the charge width is safe"),
		RLBossCharge::IsWithinSweptContact(Start, End, FVector(450, 51, 300), 50));
	TestFalse(TEXT("Targets beyond the stopped endpoint are not hit"),
		RLBossCharge::IsWithinSweptContact(Start, End, FVector(1000, 0, 300), 50));
	TestTrue(TEXT("Blocked charge still checks initial contact"),
		RLBossCharge::IsWithinSweptContact(Start, Start, FVector(10, 0, 0), 50));
	TestEqual(TEXT("Single counter shot has no spread offset"), RLBossCharge::GetFanAngle(0, 1, 80), 0.0f);
	TestEqual(TEXT("Fan begins at minus half spread"), RLBossCharge::GetFanAngle(0, 7, 80), -40.0f);
	TestEqual(TEXT("Fan center follows muzzle direction"), RLBossCharge::GetFanAngle(3, 7, 80), 0.0f);
	TestEqual(TEXT("Fan ends at plus half spread"), RLBossCharge::GetFanAngle(6, 7, 80), 40.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLAssaultChargeTest,
	"ReflectionLab.Boss.AssaultCharge", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLAssaultChargeTest::RunTest(const FString& Parameters)
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("Charge world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	auto* PlayerClass = LoadClass<ARLPlayerCharacter>(nullptr,
		TEXT("/Game/ReflectionLab/Gameplay/Player/BP_RLPlayerCharacter.BP_RLPlayerCharacter_C"));
	auto* Warning = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/ReflectionLab/Art/Materials/Enemies/M_BossChargeDecal.M_BossChargeDecal"));
	auto* Player = PlayerClass ? World->SpawnActor<ARLPlayerCharacter>(PlayerClass) : nullptr;
	auto* Controller = World->SpawnActor<APlayerController>();
	if (TestNotNull(TEXT("Charge player"), Player) && TestNotNull(TEXT("Charge controller"), Controller) &&
		TestNotNull(TEXT("Warning material"), Warning))
	{
		Controller->Possess(Player);
		Player->GetHealthComponent()->InitializeHealth(Player->GetMaxHealth());
		auto* Marker = World->SpawnActor<AActor>();
		Marker->Tags.Add(TEXT("RL.Charger"));
		enum class ECase { Miss, Wall, Perfect, Hit, Bank };
		for (auto Case : { ECase::Bank, ECase::Miss, ECase::Wall, ECase::Hit, ECase::Perfect })
		{
			const double Y = static_cast<int32>(Case) * 2000.;
			Player->SetActorLocation(FVector(500, Y + 500, 100));
			auto* Enemy = World->SpawnActor<ARLEnemyCharacter>(FVector(0, Y, 100), FRotator::ZeroRotator);
			if (!TestNotNull(TEXT("Charger"), Enemy)) { break; }
			auto* Assault = NewObject<URLAssaultEnemyComponent>(Enemy);
			Assault->RegisterComponent();
			Marker->Tags[0] = FName(Case == ECase::Bank ? TEXT("RL.BankCharger") : TEXT("RL.Charger"));
			Assault->Configure(nullptr, Marker, 0, nullptr, Warning);
			TestFalse(TEXT("Charger has a dedicated attack"), Assault->IsRegularShooter());
			auto* Charge = Enemy->FindComponentByClass<URLBossChargeComponent>();
			if (!TestNotNull(TEXT("Charge component"), Charge) || !TestTrue(TEXT("Start charge"), Charge->StartShieldCharge())) { break; }
			auto Step = [Charge](float Dt) { static_cast<UActorComponent*>(Charge)->TickComponent(Dt, LEVELTICK_All, nullptr); };
			const float HP = Player->GetCurrentHealth();
			Player->SetActorLocation(FVector(700, Y, 100));
			Step(0.61f);
			if (Case == ECase::Miss || Case == ECase::Wall || Case == ECase::Bank) { Player->SetActorLocation(FVector(600, Y + 400, 100)); }
			if (Case == ECase::Wall)
			{
				auto* Wall = World->SpawnActor<AActor>();
				auto* Box = NewObject<UBoxComponent>(Wall);
				Wall->SetRootComponent(Box);
				Box->SetBoxExtent(FVector(20,500,200));
				Box->SetCollisionProfileName(TEXT("BlockAll"));
				Box->SetWorldLocation(FVector(950, Y, 100));
				Box->RegisterComponent();
			}
			if (Case == ECase::Bank)
			{
				for (double X : {900., -250.})
				{
					auto* Panel = World->SpawnActor<ARLProjectileMirrorWall>(FVector(X,Y,100), FRotator(0,90,0));
					Panel->Configure(300, nullptr);
				}
			}
			Step(0.30f);
			if (Case == ECase::Bank)
			{
				Step(0.35f);
				TestTrue(TEXT("First mirror reverses charge"), Enemy->GetActorForwardVector().X < -0.9);
				Step(0.45f);
				TestTrue(TEXT("Second mirror redirects charge"), Enemy->GetActorForwardVector().X > 0.9);
				Step(0.45f);
				TestTrue(TEXT("Third panel ends the dash"), Enemy->GetActorForwardVector().X > 0.9);
			}
			if (Case == ECase::Perfect)
			{
				Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				Player->StartRoll(FVector::RightVector);
				TestTrue(TEXT("Rolling at contact"), Player->IsRolling());
			}
			for (int32 Frame = 0; Frame < 24 && Charge->IsActive(); ++Frame) { Step(0.02f); }
			TestEqual(TEXT("Kept locked direction"), Enemy->GetActorLocation().Y, Y, 1.);
			TestEqual(TEXT("Only normal contact damages"), Player->GetCurrentHealth(), HP - (Case == ECase::Hit ? 1.f : 0.f));
			TestEqual(TEXT("Only wall and perfect dodge shatter"), Enemy->IsShieldEmitterActive(), Case == ECase::Hit || Case == ECase::Miss || Case == ECase::Bank);
			if (Case == ECase::Miss) { TestEqual(TEXT("Stops 400 past lock"), Enemy->GetActorLocation().X, 1100., 1.); }
			if (Case == ECase::Hit) { TestTrue(TEXT("Stops at player"), Enemy->GetActorLocation().X < 700.); }
			Enemy->ReturnToPool();
			if (Case == ECase::Hit)
			{
				Player->Destroy();
				Player = World->SpawnActor<ARLPlayerCharacter>(PlayerClass);
				if (!TestNotNull(TEXT("Fresh player for dodge"), Player)) { break; }
				Controller->Possess(Player);
				Player->GetHealthComponent()->InitializeHealth(Player->GetMaxHealth());
			}
		}
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
#endif
