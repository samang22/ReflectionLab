#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLExplosionVisual.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/Material.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/GarbageCollection.h"

// Same native classes, batches and activation work as Pools. No pool acquisition,
// return, or AutoRelease path is used. Explicit full GC is measured SEPARATELY.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLUnpooledBenchmark, "ReflectionLabPerformance.NoPool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLUnpooledBenchmark::RunTest(const FString& Parameters)
{
	FString Label = TEXT("none_manual");
	FParse::Value(FCommandLine::Get(), TEXT("RLPoolBenchmarkLabel="), Label);
	FString Csv = TEXT("label,scenario,batch,iteration,phase,milliseconds\n");
	auto Record = [&](const TCHAR* Scenario, int32 Batch, int32 Iteration, const TCHAR* Phase, double Start)
	{
		Csv += FString::Printf(TEXT("%s,%s,%d,%d,%s,%.6f\n"), *Label, Scenario, Batch,
			Iteration, Phase, (FPlatformTime::Seconds() - Start) * 1000.0);
	};
	auto Reclaim = [&](const TCHAR* Scenario, int32 Batch, int32 Iteration)
	{
		const double Start = FPlatformTime::Seconds();
		CollectGarbage(RF_NoFlags, true);
		Record(Scenario, Batch, Iteration, TEXT("gc"), Start);
	};
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	auto MakeWorld = [&]()
	{
		auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		return World;
	};
	auto FinishWorld = [](UWorld* World) { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	TStrongObjectPtr<UStaticMesh> Mesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	TStrongObjectPtr<UMaterial> Material(UMaterial::GetDefaultMaterial(MD_Surface));
	if (!TestNotNull(TEXT("Benchmark mesh"), Mesh.Get()) || !TestNotNull(TEXT("Benchmark material"), Material.Get())) { return false; }
	for (int32 Batch : {32,128})
	{
		UWorld* World = MakeWorld();
		ON_SCOPE_EXIT { FinishWorld(World); };
		TArray<ARLProjectile*> Projectiles; Projectiles.Reserve(Batch);
		TArray<ARLExplosionVisual*> Visuals; Visuals.Reserve(Batch);
		TArray<ARLEnemyCharacter*> Units; Units.Reserve(Batch);
		for (int32 Iteration = 0; Iteration < 22; ++Iteration)
		{
			// "warm" means allocator/asset warmup only: these objects are NEVER reused.
			const TCHAR* Phase = Iteration == 0 ? TEXT("cold") : TEXT("warm");
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			double Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				auto* Shot = World->SpawnActor<ARLProjectile>(ARLProjectile::StaticClass(), FTransform::Identity, Spawn);
				if (!Shot) { AddError(TEXT("Projectile allocation failed")); return false; }
				Shot->DeactivateForPool(); // Match the pooled cold-spawn preparation.
				Shot->ActivateProjectile(FTransform(FVector(Index*100,0,100)), nullptr, nullptr);
				Projectiles.Add(Shot);
			}
			for (auto* Shot : Projectiles) { Shot->DeactivateForPool(); Shot->Destroy(); }
			Record(TEXT("Projectile"), Batch, Iteration, Phase, Start); Projectiles.Reset();
			Reclaim(TEXT("Projectile"), Batch, Iteration);
			Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				auto* Visual = World->SpawnActor<ARLExplosionVisual>(ARLExplosionVisual::StaticClass(), FVector(Index*100,0,20), FRotator::ZeroRotator, Spawn);
				if (!Visual || !Visual->ActivatePooledProjectileEffect(Mesh.Get(), Material.Get()))
				{ AddError(TEXT("Effect allocation/activation failed")); return false; }
				Visuals.Add(Visual);
			}
			for (auto* Visual : Visuals) { Visual->DeactivateForPool(); Visual->Destroy(); }
			Record(TEXT("ProjectileEffect"), Batch, Iteration, Phase, Start); Visuals.Reset();
			Reclaim(TEXT("ProjectileEffect"), Batch, Iteration);
			Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				auto* Unit = URLEnemyPoolSubsystem::CreateUnpooledForBenchmark(World, FTransform(FVector(Index*200,1000,96)));
				if (!Unit) { AddError(TEXT("Enemy allocation failed")); return false; }
				Units.Add(Unit);
			}
			for (auto* Unit : Units) { URLEnemyPoolSubsystem::DestroyUnpooledForBenchmark(Unit); }
			Record(TEXT("Enemy"), Batch, Iteration, Phase, Start); Units.Reset();
			Reclaim(TEXT("Enemy"), Batch, Iteration);
		}
	}
	for (int32 Batch : {32,128,512,1024})
	{
		UWorld* World = MakeWorld();
		ON_SCOPE_EXIT { FinishWorld(World); };
		TArray<TStrongObjectPtr<UNiagaraSystem>> Systems;
		for (int32 Index = 0; Index < 8; ++Index) { Systems.Emplace(NewObject<UNiagaraSystem>(World)); }
		TArray<UNiagaraComponent*> Components; Components.Reserve(Batch);
		for (int32 Iteration = 0; Iteration < 32; ++Iteration)
		{
			const double Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				auto* Component = NewObject<UNiagaraComponent>(World);
				Component->SetAutoActivate(false);
				Component->SetAutoDestroy(false);
				Component->SetAsset(Systems[Index%Systems.Num()].Get());
				Component->RegisterComponentWithWorld(World);
				Component->SetHiddenInGame(true);
				Component->SetWorldLocationAndRotation(FVector(Index,0,0), FRotator::ZeroRotator);
				Component->SetWorldScale3D(FVector::OneVector);
				Component->SetHiddenInGame(false);
				Component->SetVisibility(true,true);
				Component->Activate(true);
				Components.Add(Component);
			}
			for (auto* Component : Components)
			{
				Component->DeactivateImmediate();
				Component->SetVisibility(false,true);
				Component->SetHiddenInGame(true);
				Component->DestroyComponent();
			}
			Record(TEXT("NiagaraLookup8Systems"), Batch, Iteration, Iteration == 0 ? TEXT("cold") : TEXT("warm"), Start);
			Components.Reset();
			Reclaim(TEXT("NiagaraLookup8Systems"), Batch, Iteration);
		}
	}
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Profiling/PoolComparison"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	TestTrue(TEXT("Write unpooled timing samples"), FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(Directory, Label + TEXT(".csv"))));
	return true;
}
#endif
