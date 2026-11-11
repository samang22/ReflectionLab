#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLProjectileEffectPoolSubsystem.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLExplosionVisual.h"
#include "Combat/RLVFXPoolSubsystem.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

// Opt-in: not part of the regular correctness suite. No world tick or rendering is timed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLPoolBenchmark, "ReflectionLabPerformance.Pools",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRLPoolBenchmark::RunTest(const FString& Parameters)
{
	FString Label = TEXT("manual");
	FParse::Value(FCommandLine::Get(), TEXT("RLPoolBenchmarkLabel="), Label);
	FString Csv = TEXT("label,scenario,batch,iteration,phase,milliseconds\n");
	auto Record = [&](const TCHAR* Scenario, int32 Batch, int32 Iteration, const TCHAR* Phase, double Start)
	{
		Csv += FString::Printf(TEXT("%s,%s,%d,%d,%s,%.6f\n"), *Label, Scenario, Batch,
			Iteration, Phase, (FPlatformTime::Seconds() - Start) * 1000.0);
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
	auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Material = UMaterial::GetDefaultMaterial(MD_Surface);
	for (int32 Batch : {32, 128})
	{
		UWorld* World = MakeWorld();
		auto* Shots = World->GetSubsystem<URLProjectilePoolSubsystem>();
		auto* Effects = World->GetSubsystem<URLProjectileEffectPoolSubsystem>();
		auto* Enemies = World->GetSubsystem<URLEnemyPoolSubsystem>();
		TArray<ARLProjectile*> Projectiles; Projectiles.Reserve(Batch);
		TArray<ARLExplosionVisual*> Visuals; Visuals.Reserve(Batch);
		TArray<ARLEnemyCharacter*> Units; Units.Reserve(Batch);
		for (int32 Iteration = 0; Iteration < 22; ++Iteration)
		{
			const TCHAR* Phase = Iteration == 0 ? TEXT("cold") : TEXT("warm");
			double Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				Projectiles.Add(Shots->AcquireProjectile(ARLProjectile::StaticClass(),
					FTransform(FVector(Index*100,0,100)), nullptr, nullptr));
			}
			for (auto* Shot : Projectiles) { Shots->ReleaseProjectile(Shot); }
			Record(TEXT("Projectile"), Batch, Iteration, Phase, Start); Projectiles.Reset();
			Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				Visuals.Add(Effects->PlayEffect(FVector(Index*100,0,20), Mesh, Material));
			}
			for (auto* Visual : Visuals) { Effects->ReleaseEffect(Visual); }
			Record(TEXT("ProjectileEffect"), Batch, Iteration, Phase, Start); Visuals.Reset();
			Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				Units.Add(Enemies->AcquireEnemy(ARLEnemyCharacter::StaticClass(), FTransform(FVector(Index*200,1000,96))));
			}
			for (auto* Unit : Units) { Enemies->ReleaseEnemy(Unit); }
			Record(TEXT("Enemy"), Batch, Iteration, Phase, Start); Units.Reset();
		}
		FinishWorld(World);
	}
	for (int32 Batch : {32,128,512,1024})
	{
		UWorld* World = MakeWorld();
		auto* Pool = World->GetSubsystem<URLVFXPoolSubsystem>();
		TArray<UNiagaraSystem*> Systems;
		// Eight empty systems isolate lookup/scaling cost from emitter simulation.
		for (int32 Index = 0; Index < 8; ++Index) { Systems.Add(NewObject<UNiagaraSystem>(World)); }
		TArray<UNiagaraComponent*> Components; Components.Reserve(Batch);
		for (int32 Iteration = 0; Iteration < 32; ++Iteration)
		{
			const double Start = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < Batch; ++Index)
			{
				Components.Add(Pool->PlaySystemAtLocation(Systems[Index % Systems.Num()], FVector(Index,0,0)));
			}
			for (auto* Component : Components) { Pool->ReleaseSystem(Component); }
			Record(TEXT("NiagaraLookup8Systems"), Batch, Iteration, Iteration == 0 ? TEXT("cold") : TEXT("warm"), Start);
			Components.Reset();
		}
		FinishWorld(World);
	}
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Profiling/PoolComparison"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Path = FPaths::Combine(Directory, Label + TEXT(".csv"));
	TestTrue(TEXT("Write timing samples"), FFileHelper::SaveStringToFile(Csv, *Path));
	AddInfo(TEXT("Pool benchmark CSV: ") + Path);
	return true;
}
#endif
