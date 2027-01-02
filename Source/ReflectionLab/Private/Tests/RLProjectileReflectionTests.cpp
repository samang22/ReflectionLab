#include "Combat/RLProjectile.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Combat/RLExplosionVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Combat/RLProjectileVisualComponent.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Combat/RLProjectileRallyComponent.h"
#include "Combat/RLProjectileContactComponent.h"
#include "Combat/RLProjectileFeedbackComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLEnemyPoolSubsystem.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/RLPlayerCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLProjectileReflectionTest, "ReflectionLab.Combat.SpecialProjectileReflection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLProjectileReflectionTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Settings = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr,
		true, ERHIFeatureLevel::Num, &Settings);
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	const FURL TestURL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(TestURL);
	World->InitializeActorsForPlay(TestURL);
	World->BeginPlay();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARLPlayerCharacter* Player = World->SpawnActor<ARLPlayerCharacter>(
		ARLPlayerCharacter::StaticClass(), FVector(-500.0f, 0.0f, 100.0f), FRotator::ZeroRotator, Spawn);
	ARLEnemyCharacter* NearEnemy = World->SpawnActor<ARLEnemyCharacter>(
		ARLEnemyCharacter::StaticClass(), FVector(300.0f, 0.0f, 100.0f), FRotator::ZeroRotator, Spawn);
	ARLEnemyCharacter* FarEnemy = World->SpawnActor<ARLEnemyCharacter>(
		ARLEnemyCharacter::StaticClass(), FVector(0.0f, 600.0f, 100.0f), FRotator::ZeroRotator, Spawn);
	ARLProjectile* Projectile = World->SpawnActor<ARLProjectile>();
	// Native test actors do not inherit BP_RLProjectile's visual mesh. Pool-return
	// VFX require that mesh, so reproduce the production actor's visual prerequisite.
	if (Projectile)
	{
		Projectile->GetVisualMesh()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	}
	APlayerController* Controller = World->SpawnActor<APlayerController>();
	if (TestNotNull(TEXT("Player"), Player) && TestNotNull(TEXT("Near enemy"), NearEnemy) &&
		TestNotNull(TEXT("Far enemy"), FarEnemy) && TestNotNull(TEXT("Projectile"), Projectile) &&
		TestNotNull(TEXT("Controller"), Controller))
	{
		TestNotNull(TEXT("Projectile owns its visual component"),
			Projectile->FindComponentByClass<URLProjectileVisualComponent>());
		TestNotNull(TEXT("Projectile owns its special behavior component"),
			Projectile->FindComponentByClass<URLProjectileSpecialComponent>());
		TestNotNull(TEXT("Projectile owns its rally component"),
			Projectile->FindComponentByClass<URLProjectileRallyComponent>());
		TestNotNull(TEXT("Projectile owns its contact component"),
			Projectile->FindComponentByClass<URLProjectileContactComponent>());
		TestNotNull(TEXT("Projectile owns its pool-return feedback component"),
			Projectile->FindComponentByClass<URLProjectileFeedbackComponent>());
		Controller->Possess(Player);
		NearEnemy->SetTutorialCombatControlled(true);
		FarEnemy->SetTutorialCombatControlled(true);
		TestTrue(TEXT("A newly spawned enemy has a personal barrier"), NearEnemy->IsShieldEmitterActive());
		TestEqual(TEXT("A bat cannot hurt a shielded enemy"), NearEnemy->TakeBatHit(4.0f, Player), 0.0f);
		NearEnemy->SetShieldEmitter(false);
		FarEnemy->SetShieldEmitter(false);
		URLHealthComponent* EnemyHealth = NearEnemy->FindComponentByClass<URLHealthComponent>();
		EnemyHealth->InitializeHealth(10.0f);
		FarEnemy->FindComponentByClass<URLHealthComponent>()->InitializeHealth(10.0f);
		URLProjectileDefinitionDataAsset* Definition = NewObject<URLProjectileDefinitionDataAsset>();
		Definition->Behavior = ERLProjectileBehavior::Explosive;
		Definition->ExplosiveFuseDuration = 1.0f;
		Definition->ExplosionRadius = 1000.0f;
		TestEqual(TEXT("Default reflected bomb radius is three meters"), Definition->ReflectedExplosionRadius, 300.0f);
		Definition->ReflectedExplosionRadius = 1200.0f;
		Definition->ExplosionDamage = 1.0f;
		Definition->ExplosionSound = nullptr;
		Definition->HostileMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
		Definition->ReflectedMaterial = Definition->HostileMaterial;
		const FTransform Origin(FRotator::ZeroRotator, FVector(0.0f, 0.0f, 100.0f));
		UClass* PulseClass = LoadClass<ARLProjectile>(nullptr,
			TEXT("/Game/ReflectionLab/Gameplay/Projectiles/BP_RLProjectile.BP_RLProjectile_C"));
		if (TestNotNull(TEXT("Pulse blueprint"), PulseClass))
		{
			auto* Pulse = World->SpawnActor<ARLProjectile>(PulseClass, Origin, Spawn);
			if (TestNotNull(TEXT("Energy projectile"), Pulse))
			{
				Pulse->ActivateProjectile(Origin, NearEnemy, NearEnemy);
				Pulse->InitializeFromDefinition(Definition, Player);
				auto* Mesh = Pulse->GetVisualMesh();
				TestEqual(TEXT("Capsule mesh"), GetNameSafe(Mesh->GetStaticMesh()), FString(TEXT("SM_LabCapsule")));
				TestTrue(TEXT("Capsule parry"), Pulse->Reflect(Player, Player, FVector::ForwardVector, FRLProjectileReflectionParams{}));
				auto* Returned = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
				if (TestNotNull(TEXT("Reflected capsule material"), Returned))
				{
					const FLinearColor Color = Returned->K2_GetVectorParameterValue(TEXT("ProjectileColor"));
					TestTrue(TEXT("Returned capsule is cyan"), Color.G > Color.R && Color.B > Color.R);
				}
				Pulse->DeactivateForPool();
				Pulse->ActivateProjectile(Origin, NearEnemy, NearEnemy);
				TestEqual(TEXT("Reused core"), GetNameSafe(Mesh->GetStaticMesh()), FString(TEXT("SM_LabPulse")));
				TestEqual(TEXT("Reused hostile material"), GetNameSafe(Mesh->GetMaterial(0)), FString(TEXT("M_LabPulse")));
				auto* Feedback = Pulse->FindComponentByClass<URLProjectileFeedbackComponent>();
				auto* Normal = LoadObject<URLProjectileDefinitionDataAsset>(nullptr,
					TEXT("/Game/ReflectionLab/Data/Projectiles/DA_Projectile_Normal.DA_Projectile_Normal"));
				if (TestNotNull(TEXT("Normal projectile definition"), Normal) && TestNotNull(TEXT("Pulse feedback"), Feedback))
				{
					Pulse->InitializeFromDefinition(Normal, Player);
					TestTrue(TEXT("Normal shots have an impact cue"), Feedback->HasReturnSound());
					Pulse->ReturnForCleanup();
					TestTrue(TEXT("Cleanup keeps the visual fade"), Pulse->IsFadingOut());
					TestFalse(TEXT("Cleanup silences pool return"), Feedback->HasReturnSound());
					Pulse->DeactivateForPool();
					Pulse->ActivateProjectile(Origin, NearEnemy, NearEnemy);
					Pulse->InitializeFromDefinition(Normal, Player);
					Pulse->ReturnToPool();
					TestTrue(TEXT("Reused shot keeps sound for a regular contact"), Feedback->HasReturnSound());
				}
				Pulse->Destroy();
			}
		}
		const FGuid CreatingSwing = FGuid::NewGuid();
		Projectile->ExcludeParryAttempt(CreatingSwing);
		TestTrue(TEXT("Split fragment excludes its creating swing"), Projectile->IsExcludedFromParryAttempt(CreatingSwing));
		TestFalse(TEXT("Split fragment allows the next swing"), Projectile->IsExcludedFromParryAttempt(FGuid::NewGuid()));
		TestFalse(TEXT("Unset swing identity is not excluded"), Projectile->IsExcludedFromParryAttempt(FGuid()));
		Projectile->ActivateProjectile(Origin, NearEnemy, NearEnemy);
		TestFalse(TEXT("Pool activation clears the previous swing exclusion"), Projectile->IsExcludedFromParryAttempt(CreatingSwing));
		Projectile->InitializeFromDefinition(Definition, Player);
		TestEqual(TEXT("Visual component receives the data-asset material"),
			Projectile->FindComponentByClass<URLProjectileVisualComponent>()->GetReflectedMaterial(),
			Definition->ReflectedMaterial.Get());
		TestEqual(TEXT("Hostile bomb uses its own explosion radius"), Projectile->GetExplosionRadius(), 1000.0f);
		UStaticMeshComponent* ProjectileVisual = Projectile->FindComponentByClass<UStaticMeshComponent>();
		const FVector HostileBombScale = ProjectileVisual->GetRelativeScale3D();
		TestTrue(TEXT("Translucent projectile visuals disallow Nanite"), ProjectileVisual->bDisallowNanite != 0);
		TestTrue(TEXT("Explosives can be parried"), Projectile->CanBeReflected());
		Projectile->Tick(0.25f);
		TestTrue(TEXT("Hostile fuse progresses"), FMath::IsNearlyEqual(
			Projectile->GetExplosiveFuseRemainingSeconds(), 0.75f));
		UProjectileMovementComponent* Movement = Projectile->FindComponentByClass<UProjectileMovementComponent>();
		// The campaign turret overrides the definition's speed after initialization.
		constexpr float TurretLaunchSpeed = 820.0f;
		Projectile->SetProjectileSpeed(TurretLaunchSpeed, FVector::BackwardVector);
		const double HostileBombSpeed = Movement->Velocity.Size();
		FRLProjectileReflectionParams Reflection;
		TestTrue(TEXT("Explosive reflection succeeds"), Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection));
		TestTrue(TEXT("Reflection preserves explosive behavior"), Projectile->IsExplosive());
		TestEqual(TEXT("Parried bomb uses the data-driven reflected radius"), Projectile->GetExplosionRadius(), 1200.0f);
		TestTrue(TEXT("Reflection preserves the large bomb silhouette"),
			ProjectileVisual->GetRelativeScale3D().Equals(HostileBombScale));
		TestEqual(TEXT("Parry restarts the full fuse"), Projectile->GetExplosiveFuseRemainingSeconds(), 1.0f);
		TestTrue(TEXT("Bomb return keeps its hostile speed without rewards"),
			FMath::IsNearlyEqual(Movement->Velocity.Size(), HostileBombSpeed));
		USphereComponent* Collision = Projectile->FindComponentByClass<USphereComponent>();
		const float PlayerHealth = Player->GetCurrentHealth();
		Collision->OnComponentBeginOverlap.Broadcast(Collision, Player, nullptr, 0, false, FHitResult());
		TestEqual(TEXT("Reflected bomb ignores player contact"), Projectile->GetExplosiveFuseRemainingSeconds(), 1.0f);
		Collision->OnComponentBeginOverlap.Broadcast(Collision, NearEnemy, nullptr, 0, false, FHitResult());
		TestEqual(TEXT("Enemy contact explodes immediately before the fuse"), EnemyHealth->GetCurrentHealth(), 9.0f);
		TestEqual(TEXT("Friendly explosion never damages player"), Player->GetCurrentHealth(), PlayerHealth);
		TestFalse(TEXT("Exploded bombs cannot be reflected again"), Projectile->CanBeReflected());

		// Tutorial enemies remain invulnerable, but still trigger the explosion.
		NearEnemy->SetTutorialInvulnerable(true);
		FarEnemy->SetTutorialInvulnerable(true);
		Projectile->ActivateProjectile(Origin, NearEnemy, NearEnemy);
		Projectile->InitializeFromDefinition(Definition, Player);
		Projectile->SetProjectileSpeed(TurretLaunchSpeed, FVector::BackwardVector);
		Reflection.SpeedMultiplier = 1.2f;
		TestTrue(TEXT("Reward-speed bomb reflects"), Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection));
		TestTrue(TEXT("A 0.2 speed reward adds twenty percent to hostile bomb speed"),
			FMath::IsNearlyEqual(Movement->Velocity.Size(), HostileBombSpeed * 1.2, 0.001));
		Collision->OnComponentBeginOverlap.Broadcast(Collision, NearEnemy, nullptr, 0, false, FHitResult());
		TestFalse(TEXT("Tutorial contact still explodes"), Projectile->CanBeReflected());
		TestEqual(TEXT("Tutorial enemy loses no HP"), EnemyHealth->GetCurrentHealth(), 9.0f);
		NearEnemy->SetTutorialInvulnerable(false);
		FarEnemy->SetTutorialInvulnerable(false);
		Projectile->ActivateProjectile(Origin, NearEnemy, NearEnemy);
		Projectile->InitializeFromDefinition(Definition, Player);
		Reflection.SpeedMultiplier = 0.0f;
		Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection);
		Projectile->Tick(1.01f);
		TestEqual(TEXT("Fuse still detonates if no enemy is hit"), EnemyHealth->GetCurrentHealth(), 8.0f);

		Projectile->ActivateProjectile(Origin, NearEnemy, NearEnemy);
		Projectile->InitializeFromDefinition(Definition, Player);
		Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection);
		AActor* Wall = Projectile->GetWorld()->SpawnActor<AActor>();
		Collision->OnComponentHit.Broadcast(Collision, Wall, nullptr, FVector::ZeroVector, FHitResult());
		TestEqual(TEXT("Wall impact immediately detonates a reflected bomb"), EnemyHealth->GetCurrentHealth(), 7.0f);
		Wall->Destroy();

		// Reuse the same actor: no stopped collision, fuse, or target may leak.
		Movement->SetUpdatedComponent(nullptr); // A blocking wall hit clears this in ProjectileMovement.
		Projectile->ActivateProjectile(Origin, NearEnemy, NearEnemy);
		Definition->Behavior = ERLProjectileBehavior::Rally;
		Projectile->InitializeFromDefinition(Definition, Player);
		TestEqual(TEXT("Pool reuse restores the hostile explosion radius"), Projectile->GetExplosionRadius(), 1000.0f);
		TestFalse(TEXT("Reuse clears explosive behavior"), Projectile->IsExplosive());
		TestTrue(TEXT("Reuse restores collision"), Collision->IsQueryCollisionEnabled());
		TestTrue(TEXT("Reuse restores the movement target after a wall hit"), Movement->UpdatedComponent == Collision);
		Reflection.PierceCount = 5;
		TestTrue(TEXT("Rally reflection succeeds"), Projectile->Reflect(Player, Player, FVector::BackwardVector, Reflection));
		TestEqual(TEXT("Rally reflection caps piercing upgrades at one"), Projectile->GetRemainingPierces(), 1);
		TestFalse(TEXT("Zero damage cannot consume a pierce"), Projectile->TryConsumePierce(0.0f));
		TestEqual(TEXT("Rejected pierce consumption preserves the count"), Projectile->GetRemainingPierces(), 1);
		TestTrue(TEXT("Reflection preserves rally behavior"), Projectile->IsRallyProjectile());
		TestTrue(TEXT("Closest target includes the original shooter"), Movement->Velocity.GetSafeNormal().Equals(FVector::ForwardVector));
		// Test real arrival logic without manually supplying an overlap event.
		Collision->SetGenerateOverlapEvents(false);
		Projectile->SetActorLocation(NearEnemy->GetActorLocation() - FVector(20.0f, 0.0f, 0.0f));
		const float HealthBeforeArrival = EnemyHealth->GetCurrentHealth();
		Projectile->Tick(0.01f);
		TestEqual(TEXT("Rally arrival damages even without an overlap event"),
			EnemyHealth->GetCurrentHealth(), HealthBeforeArrival - Definition->DamageAmount);
		Collision->OnComponentBeginOverlap.Broadcast(Collision, NearEnemy, nullptr, 0, false, FHitResult());
		Collision->OnComponentHit.Broadcast(Collision, NearEnemy, nullptr, FVector::ZeroVector, FHitResult());
		TestEqual(TEXT("Arrival, overlap and hit cannot damage the same enemy twice"),
			EnemyHealth->GetCurrentHealth(), HealthBeforeArrival - Definition->DamageAmount);
		TestTrue(TEXT("Piercing rally survives its first hit"), Projectile->CanBeReflected());
		TestEqual(TEXT("First rally hit consumes the single pierce"), Projectile->GetRemainingPierces(), 0);
		TestTrue(TEXT("Rally component records the damaged enemy"),
			Projectile->GetRallyComponent()->HasDamagedEnemy(NearEnemy));
		const float FarHealthBeforeHit = FarEnemy->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth();
		Collision->OnComponentBeginOverlap.Broadcast(Collision, FarEnemy, nullptr, 0, false, FHitResult());
		TestEqual(TEXT("Piercing rally damages its second enemy"),
			FarEnemy->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), FarHealthBeforeHit - Definition->DamageAmount);
		TestFalse(TEXT("Second rally hit starts fade-out even with five requested pierces"), Projectile->CanBeReflected());
		Collision->OnComponentHit.Broadcast(Collision, FarEnemy, nullptr, FVector::ZeroVector, FHitResult());
		TestEqual(TEXT("Hit events during fade-out cannot apply damage again"),
			FarEnemy->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth(), FarHealthBeforeHit - Definition->DamageAmount);
		Projectile->ActivateProjectile(Origin, NearEnemy, NearEnemy);
		Projectile->InitializeFromDefinition(Definition, Player);
		Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection);
		Collision->SetGenerateOverlapEvents(true);
		NearEnemy->ReturnToPool();
		Projectile->Tick(0.01f);
		TestTrue(TEXT("Inactive target is replaced by the next enemy"), Movement->Velocity.GetSafeNormal().Equals(FVector::RightVector));
		FarEnemy->ReturnToPool();
		Projectile->Tick(0.01f);
		TestTrue(TEXT("An unhit return with no remaining enemy stays active"), Projectile->CanBeReflected());
		// A fresh reflection with no enemies still keeps its original straight-flight fallback.
		Projectile->ActivateProjectile(Origin, Player, Player);
		Projectile->InitializeFromDefinition(Definition, Player);
		Reflection.PierceCount = 0;
		Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection);
		const FVector LastVelocity = Movement->Velocity;
		Projectile->Tick(0.01f);
		TestTrue(TEXT("Without any hit or target the return flies straight"), Movement->Velocity.Equals(LastVelocity));
		TestTrue(TEXT("An unhit return with no target remains active"), Projectile->CanBeReflected());
		ARLEnemyCharacter* HitEnemy = World->SpawnActor<ARLEnemyCharacter>(
			ARLEnemyCharacter::StaticClass(), FVector(600.0f, 0.0f, 100.0f), FRotator::ZeroRotator, Spawn);
		if (TestNotNull(TEXT("Rally impact enemy"), HitEnemy))
		{
			HitEnemy->SetTutorialCombatControlled(true);
			HitEnemy->SetShieldEmitter(false);
			URLHealthComponent* HitHealth = HitEnemy->FindComponentByClass<URLHealthComponent>();
			HitHealth->InitializeHealth(10.0f);
			Collision->OnComponentBeginOverlap.Broadcast(Collision, HitEnemy, nullptr, 0, false, FHitResult());
			TestEqual(TEXT("Reflected rally damages enemies rather than relaying"), HitHealth->GetCurrentHealth(), 9.0f);
			TestFalse(TEXT("A non-piercing rally impact starts fade-out"), Projectile->CanBeReflected());
			HitEnemy->SetTutorialInvulnerable(true);
			HitEnemy->ReturnToPool();
			ARLEnemyCharacter* ReusedEnemy = World->GetSubsystem<URLEnemyPoolSubsystem>()->AcquireEnemy(
				ARLEnemyCharacter::StaticClass(), FTransform(FRotator::ZeroRotator, FVector(600.0f, 0.0f, 100.0f)));
			if (TestNotNull(TEXT("Enemy reused after tutorial protection"), ReusedEnemy))
			{
				TestTrue(TEXT("Pool reused the previously invulnerable enemy"), ReusedEnemy == HitEnemy);
				ReusedEnemy->SetTutorialCombatControlled(true);
				TestTrue(TEXT("Enemy pool reuse restores the barrier"), ReusedEnemy->IsShieldEmitterActive());
				TestEqual(TEXT("Unreflected damage is blocked"),
					ReusedEnemy->TakeDamage(1.0f, FDamageEvent(), nullptr, nullptr), 0.0f);
				TestTrue(TEXT("Unreflected damage does not break the barrier"), ReusedEnemy->IsShieldEmitterActive());

				// Exercise an actual swept collision, not a manually broadcast event or
				// the rally arrival fallback. Both capsules must generate overlaps.
				ReusedEnemy->GetCapsuleComponent()->SetGenerateOverlapEvents(true);
				auto SweepReturnIntoEnemy = [&]()
				{
					Projectile->ActivateProjectile(Origin, Player, Player);
					Projectile->InitializeFromDefinition(Definition, Player);
					TestTrue(TEXT("Swept return reflects"), Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection));
					FHitResult Contact;
					Movement->MoveUpdatedComponent(FVector(700.0f, 0.0f, 0.0f), Projectile->GetActorQuat(), true, &Contact);
				};
				UStaticMeshComponent* PersonalShieldVisual = ReusedEnemy->FindComponentByClass<UStaticMeshComponent>();
				if (TestNotNull(TEXT("Personal shield visual"), PersonalShieldVisual))
				{
					TestTrue(TEXT("Shield keeps its original ninety-nine centimeter visual radius"),
						PersonalShieldVisual->GetRelativeScale3D().Equals(FVector(99.0f / 50.0f)));
				}
				const float ShieldedHealth = HitHealth->GetCurrentHealth();
				SweepReturnIntoEnemy();
				TestFalse(TEXT("First rally breaks the enemy's own shield"), ReusedEnemy->IsShieldEmitterActive());
				TestEqual(TEXT("Breaking a shield does not also damage health"), HitHealth->GetCurrentHealth(), ShieldedHealth);
				TestFalse(TEXT("A shield absorbs the rally without piercing"), Projectile->CanBeReflected());
				SweepReturnIntoEnemy();
				TestEqual(TEXT("The next rally damages the enemy after its shield breaks"), HitHealth->GetCurrentHealth(), ShieldedHealth - 1.0f);
				TestEqual(TEXT("The bat also damages the exposed enemy"), ReusedEnemy->TakeBatHit(4.0f, Player), 4.0f);

				ARLEnemyCharacter* Protector = World->SpawnActor<ARLEnemyCharacter>(
					ARLEnemyCharacter::StaticClass(), FVector(600.0f, 100.0f, 100.0f), FRotator::ZeroRotator, Spawn);
				if (TestNotNull(TEXT("Nearby enemy with a personal shield"), Protector))
				{
					Protector->SetTutorialCombatControlled(true);
					Protector->SetShieldEmitter(true);
					const float ProtectedHealth = HitHealth->GetCurrentHealth();
					SweepReturnIntoEnemy();
					TestEqual(TEXT("An intersecting barrier intercepts the shot before the unshielded neighbor"), HitHealth->GetCurrentHealth(), ProtectedHealth);
					TestFalse(TEXT("The intercepted shot breaks the barrier it touched"), Protector->IsShieldEmitterActive());
					Protector->SetActorLocation(FVector(600.0f, 140.0f, 100.0f));
					Protector->SetShieldEmitter(true);
					SweepReturnIntoEnemy();
					TestEqual(TEXT("A nearby barrier outside the projectile path offers no protection"), HitHealth->GetCurrentHealth(), ProtectedHealth - 1.0f);
					TestTrue(TEXT("A projectile outside the barrier leaves it intact"), Protector->IsShieldEmitterActive());
					Protector->SetShieldEmitter(false);
					SweepReturnIntoEnemy();
					TestEqual(TEXT("An unshielded enemy takes damage regardless of nearby shield state"), HitHealth->GetCurrentHealth(), ProtectedHealth - 2.0f);
					Protector->ReturnToPool();
				}

				// A guard return retains its shield-only behavior after centralizing damage.
				Definition->Behavior = ERLProjectileBehavior::Guard;
				Definition->FadeOutDuration = 0.2f;
				ReusedEnemy->SetShieldEmitter(true);
				const float GuardHealth = HitHealth->GetCurrentHealth();
				const auto CountImpactEffects = [World]()
				{
					int32 Count = 0;
					for (TActorIterator<ARLExplosionVisual> It(World); It; ++It) { ++Count; }
					return Count;
				};
				const int32 EffectsBeforeGuardHit = CountImpactEffects();
				SweepReturnIntoEnemy();
				TestEqual(TEXT("Guard hit waits for actual pool return before emitting an effect"),
					CountImpactEffects(), EffectsBeforeGuardHit);
				Projectile->Tick(1.0f);
				TestEqual(TEXT("Guard pool return emits one effect even without health damage"),
					CountImpactEffects(), EffectsBeforeGuardHit + 1);
				World->GetSubsystem<URLProjectilePoolSubsystem>()->ReleaseProjectile(Projectile);
				TestEqual(TEXT("Repeated inactive release does not emit another effect"),
					CountImpactEffects(), EffectsBeforeGuardHit + 1);
				TestFalse(TEXT("Guard return breaks a shield"), ReusedEnemy->IsShieldEmitterActive());
				TestEqual(TEXT("Guard return does not deal health damage"), HitHealth->GetCurrentHealth(), GuardHealth);
				Definition->Behavior = ERLProjectileBehavior::Rally;

				// Collision enabling itself must not consume a rally before the reused
				// enemy has become active and had its tutorial invulnerability cleared.
				ReusedEnemy->SetTutorialInvulnerable(true);
				ReusedEnemy->ReturnToPool();
				const FTransform ReuseLocation(FRotator::ZeroRotator, FVector(600.0f, 0.0f, 100.0f));
				Projectile->ActivateProjectile(ReuseLocation, Player, Player);
				Projectile->InitializeFromDefinition(Definition, Player);
				TestTrue(TEXT("Rally waiting at a spawn position reflects"), Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection));
				ReusedEnemy = World->GetSubsystem<URLEnemyPoolSubsystem>()->AcquireEnemy(ARLEnemyCharacter::StaticClass(), ReuseLocation);
				if (TestNotNull(TEXT("Enemy activated onto a reflected rally"), ReusedEnemy))
				{
					TestTrue(TEXT("Activation collision uses the same pooled enemy"), ReusedEnemy == HitEnemy);
					ReusedEnemy->SetTutorialCombatControlled(true);
					TestFalse(TEXT("Activation overlap breaks the restored barrier"), ReusedEnemy->IsShieldEmitterActive());
					TestEqual(TEXT("Activation overlap leaves restored health intact"), HitHealth->GetCurrentHealth(), 10.0f);
					TestFalse(TEXT("Activation impact consumes the rally"), Projectile->CanBeReflected());
					ReusedEnemy->ReturnToPool();
				}
			}
		}

		Projectile->ActivateProjectile(Origin, Player, Player);
		Definition->Behavior = ERLProjectileBehavior::DelayedExplosive;
		Definition->DelayedExplosiveTriggerDistance = 1000.0f;
		Projectile->InitializeFromDefinition(Definition, Player);
		const double DelayedHostileSpeed = Movement->Velocity.Size();
		Projectile->Tick(0.01f);
		TestTrue(TEXT("Delayed shot pauses before reflection"), Movement->Velocity.IsNearlyZero());
		TestTrue(TEXT("Delayed explosive can be reflected"), Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection));
		TestTrue(TEXT("Paused bomb reflects at its pre-pause speed"),
			FMath::IsNearlyEqual(Movement->Velocity.Size(), DelayedHostileSpeed));
		Projectile->Tick(0.1f);
		TestTrue(TEXT("Reflected delayed bomb no longer resumes toward player"), Movement->Velocity.X > 0.0f);
		Projectile->ReturnToPool();
		TestFalse(TEXT("Fading projectiles cannot be reflected"), Projectile->Reflect(Player, Player, FVector::ForwardVector, Reflection));

		// The component-owned state must not leak across different pooled behaviors.
		Projectile->ActivateProjectile(Origin, Player, Player);
		Definition->Behavior = ERLProjectileBehavior::Fake;
		Definition->FakeTriggerDistance = 1000.0f;
		Projectile->InitializeFromDefinition(Definition, Player);
		Projectile->Tick(0.01f);
		TestFalse(TEXT("Dormant fake projectile hides its visual"), ProjectileVisual->IsVisible());
		World->GetSubsystem<URLProjectilePoolSubsystem>()->ReleaseProjectile(Projectile);
		TestFalse(TEXT("Pool release clears explosive state"), Projectile->IsExplosive());
		TestFalse(TEXT("Pool release clears rally state"), Projectile->IsRallyProjectile());
		TestFalse(TEXT("Pool release clears guard state"), Projectile->IsGuardProjectile());
		Projectile->ActivateProjectile(Origin, Player, Player);
		Definition->Behavior = ERLProjectileBehavior::Normal;
		Projectile->InitializeFromDefinition(Definition, Player);
		Projectile->Tick(0.01f);
		TestTrue(TEXT("Reused normal projectile is visible after a dormant fake"), ProjectileVisual->IsVisible());
		TestTrue(TEXT("Reused normal projectile can be reflected"), Projectile->CanBeReflected());
		TestTrue(TEXT("Reused normal projectile moves after a dormant fake"), Movement->Velocity.Size() > 0.0);
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLParrySplitAttemptTest, "ReflectionLab.Combat.ParrySplitAttempt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLParrySplitAttemptTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) { return false; }
	ARLProjectile* Projectile = World->SpawnActor<ARLProjectile>();
	if (TestNotNull(TEXT("Projectile"), Projectile))
	{
		const FGuid CreatingSwing = FGuid::NewGuid();
		Projectile->ExcludeParryAttempt(CreatingSwing);
		TestTrue(TEXT("Creating swing is excluded"), Projectile->IsExcludedFromParryAttempt(CreatingSwing));
		TestFalse(TEXT("Next swing is allowed"), Projectile->IsExcludedFromParryAttempt(FGuid::NewGuid()));
		TestFalse(TEXT("Invalid identity is allowed"), Projectile->IsExcludedFromParryAttempt(FGuid()));
		Projectile->ActivateProjectile(FTransform::Identity, nullptr, nullptr);
		TestFalse(TEXT("Pool activation clears exclusion"), Projectile->IsExcludedFromParryAttempt(CreatingSwing));
	}
	World->DestroyWorld(false);
	return true;
}
#endif
