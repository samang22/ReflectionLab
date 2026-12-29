#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/RLExplosionVisual.h"
#include "Combat/RLVFXPoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLExplosionVFXTest, "ReflectionLab.Combat.ExplosionVFX",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLExplosionVFXTest::RunTest(const FString& Parameters)
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	auto* Pool = World->GetSubsystem<URLVFXPoolSubsystem>();
	auto* System = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/ReflectionLab/Art/VFX/Explosion/NS_LabExplosion.NS_LabExplosion"));
	if (!TestNotNull(TEXT("VFX pool"), Pool) || !TestNotNull(TEXT("Lab explosion"), System)) { return false; }
	auto* Burst = Pool->PlaySystemAtLocation(System, FVector::ZeroVector);
	if (!TestNotNull(TEXT("Warm pool"), Burst)) { return false; }
	Pool->ReleaseSystem(Burst);
	for (const TCHAR* Name : {TEXT("Explosive"), TEXT("DelayedExplosive")})
	{
		const FString Path = FString::Printf(TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_%s.DA_Projectile_%s"), Name, Name);
		const auto* Def = LoadObject<URLProjectileDefinitionDataAsset>(nullptr, *Path);
		if (!TestTrue(TEXT("Projectile uses the lab effect"), Def && Def->ExplosionVFX == System)) { return false; }
		for (const bool bReflected : {false, true, false})
		{
			const float Radius = bReflected ? Def->ReflectedExplosionRadius : Def->ExplosionRadius;
			const float Scale = Def->ExplosionVFXScale;
			if (!TestTrue(TEXT("No legacy shards required"), ARLExplosionVisual::PlayBurst(
				World, System, FVector::ZeroVector, Radius, Scale, bReflected))) { return false; }
			bool bValid = false;
			const auto Color = Burst->GetVariableColor(TEXT("User.BlastColor"), bValid);
			TestTrue(TEXT("Reused blast follows ownership"), bValid && (bReflected ? Color.B > Color.R : Color.R > Color.B));
			const float Diameter = Burst->GetVariableFloat(TEXT("User.BlastDiameter"), bValid);
			TestTrue(TEXT("Diameter tracks damage radius"), bValid && FMath::IsNearlyEqual(Diameter, 2.4f * (Radius * Scale)));
			const float Speed = Burst->GetVariableFloat(TEXT("User.SparkSpeed"), bValid);
			TestTrue(TEXT("Embers follow the same scale"), bValid && FMath::IsNearlyEqual(Speed, 10.8f * (Radius * Scale)));
			Pool->ReleaseSystem(Burst);
		}
	}
	return true;
}

#endif
