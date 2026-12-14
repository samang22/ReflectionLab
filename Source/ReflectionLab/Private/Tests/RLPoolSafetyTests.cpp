#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "HAL/IConsoleManager.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLVFXPoolSubsystem.h"
#include "Framework/RLPoolDiagnosticsSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLPoolSafetyTest, "ReflectionLab.Diagnostics.PoolSafetyAndRetention",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLPoolSafetyTest::RunTest(const FString& Parameters)
{
	auto* Limit = IConsoleManager::Get().FindConsoleVariable(TEXT("rl.Pool.MaxInactivePerBucket"));
	const int32 OldLimit = Limit->GetInt();
	Limit->Set(2, ECVF_SetByCode);
	ON_SCOPE_EXIT { Limit->Set(OldLimit, ECVF_SetByCode); };
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	auto* Shots = World->GetSubsystem<URLProjectilePoolSubsystem>();
	auto* VFX = World->GetSubsystem<URLVFXPoolSubsystem>();
	auto* Diagnostics = World->GetSubsystem<URLPoolDiagnosticsSubsystem>();
	Diagnostics->StartMeasurement();
	TArray<ARLProjectile*> Batch;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Batch.Add(Shots->AcquireProjectile(ARLProjectile::StaticClass(), FTransform(FVector(Index*200,0,100)), nullptr, nullptr));
	}
	TestEqual(TEXT("Retention cap never drops active gameplay shots"), Diagnostics->GetSnapshot(TEXT("Projectile")).Active, 3);
	for (auto* Shot : Batch) { Shots->ReleaseProjectile(Shot); Shots->ReleaseProjectile(Shot); }
	TestEqual(TEXT("Retain only two inactive actors"), Diagnostics->GetSnapshot(TEXT("Projectile")).Inactive, 2);
	TestEqual(TEXT("Duplicate return does not increment counters"), Diagnostics->GetSnapshot(TEXT("Projectile")).Released, int64(3));
	auto* Foreign = World->SpawnActor<ARLProjectile>();
	Foreign->ActivateProjectile(FTransform(FVector(500,0,100)), nullptr, nullptr);
	Shots->ReleaseProjectile(Foreign);
	TestTrue(TEXT("Pool must not deactivate an actor it did not issue"), Foreign->IsPoolActive());
	Foreign->Destroy();
	Shots->PrewarmPool(ARLProjectile::StaticClass(), 10);
	TestEqual(TEXT("Prewarm respects retention policy"), Diagnostics->GetSnapshot(TEXT("Projectile")).Inactive, 2);

	// A bare UNiagaraSystem has no compiled spawn script in UE 5.9. Use two runnable systems.
	auto* SystemA = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/ArrowTrail/FX/NS_ArrowTrail_Magic.NS_ArrowTrail_Magic"));
	auto* SystemB = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/ArrowTrail/FX/NS_ArrowTrail_Water.NS_ArrowTrail_Water"));
	if (!TestNotNull(TEXT("First Niagara fixture"), SystemA) ||
		!TestNotNull(TEXT("Second Niagara fixture"), SystemB)) { return false; }
	TArray<UNiagaraComponent*> FX;
	for (int32 Index = 0; Index < 3; ++Index) { FX.Add(VFX->PlaySystemAtLocation(SystemA, FVector::ZeroVector)); }
	for (auto* Component : FX) { VFX->ReleaseSystem(Component); VFX->ReleaseSystem(Component); }
	TestEqual(TEXT("Niagara retention is bounded per system"), Diagnostics->GetSnapshot(TEXT("Niagara")).Inactive, 2);
	TestEqual(TEXT("Niagara returns balanced"), Diagnostics->GetSnapshot(TEXT("Niagara")).Released, int64(3));
	auto* Reused = VFX->PlaySystemAtLocation(SystemA, FVector::ZeroVector);
	TestTrue(TEXT("Same system reuses retained component"), FX.Contains(Reused));
	auto* Other = VFX->PlaySystemAtLocation(SystemB, FVector::ZeroVector);
	TestFalse(TEXT("Different system has an independent bucket"), FX.Contains(Other));
	Reused->OnSystemFinished.Broadcast(Reused);
	VFX->ReleaseSystem(Reused);
	VFX->ReleaseSystem(Other);
	TestEqual(TEXT("Completion callback and manual release cannot double-return"), Diagnostics->GetSnapshot(TEXT("Niagara")).Released, int64(5));
	// Externally destroyed inactive entries must be skipped, then replaced.
	Reused->DestroyComponent();
	auto* Next = VFX->PlaySystemAtLocation(SystemA, FVector::ZeroVector);
	TestTrue(TEXT("Destroyed inactive component is not returned"), IsValid(Next) && Next != Reused);
	VFX->ReleaseSystem(Next);
	Diagnostics->StopMeasurement();
	return true;
}
#endif
