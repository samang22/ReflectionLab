#include "Enemies/Components/RLAssaultEnemyComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"

#include "Combat/RLVFXPoolSubsystem.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

void URLAssaultEnemyComponent::Configure(URLLinearChamberComponent* Room, const AActor* Marker,
	int32 Index, URLProjectileDefinitionDataAsset* Shot, UMaterialInterface* Warning)
{
	Chamber = Room;
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Marker) { return; }
	const bool bMirrorCharge = Marker->ActorHasTag(TEXT("RL.BankCharger"));
	const bool bCharger = (bMirrorCharge || Marker->ActorHasTag(TEXT("RL.Charger"))) && Warning;
	if (!bCharger && !(Marker->ActorHasTag(TEXT("RL.Bomber")) && Shot))
	{
		if (Marker->ActorHasTag(TEXT("RL.Opening")))
		{
			Enemy->FindComponentByClass<URLEnemyAttackComponent>()->SetOpeningShotDelay(1.f + 0.15f * Index);
		}
		return;
	}

	Enemy->SetTutorialCombatControlled(true);
	const FLinearColor Color = bCharger ? FLinearColor(1,0.015f,0.04f) : FLinearColor(1,0.28f,0.01f);
	Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetPersonalColor(Color);
	const auto Kit = bCharger ? (bMirrorCharge ? ERLEnemyKit::Rebound : ERLEnemyKit::Ram) : ERLEnemyKit::Bomber;
	if (!Enemy->TrialKit->Equip(Kit) && Enemy->DeathEffectShardMaterial && Enemy->ShieldVisual->GetStaticMesh())
	{
		Paint = UMaterialInstanceDynamic::Create(Enemy->DeathEffectShardMaterial, this);
		Paint->SetVectorParameterValue(TEXT("ProjectileColor"), Color);
		Paint->SetScalarParameterValue(TEXT("EmissiveIntensity"), 1.25f);
		auto AddPlate = [&](FName Bone, float Scale)
		{
			if (!Enemy->GetMesh()->DoesSocketExist(Bone)) { return; }
			auto* Plate = NewObject<UStaticMeshComponent>(Enemy);
			Plate->SetStaticMesh(Enemy->ShieldVisual->GetStaticMesh());
			Plate->SetMaterial(0, Paint);
			Plate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Plate->SetCanEverAffectNavigation(false);
			Plate->SetCastShadow(false);
			Plate->SetupAttachment(Enemy->GetMesh(), Bone);
			Plate->SetAbsolute(false, false, true);
			Plate->SetRelativeScale3D(FVector(Scale));
			Plate->RegisterComponent();
			Plates.Add(Plate);
		};
		if (bCharger)
		{
			AddPlate(TEXT("upperarm_l"), 0.29f);
			AddPlate(TEXT("upperarm_r"), 0.29f);
		}
		else { AddPlate(TEXT("spine_05"), 0.39f); }
	}
	Light = NewObject<UPointLightComponent>(Enemy);
	Light->SetupAttachment(Enemy->GetRootComponent());
	Light->SetRelativeLocation(FVector(40,0,55));
	Light->SetCastShadows(false);
	Light->SetAttenuationRadius(155);
	Light->SetLightColor(Color);
	Light->SetIntensity(650);
	Light->RegisterComponent();
	if (bCharger)
	{
		Line = NewObject<UDecalComponent>(Enemy);
		Line->SetVisibility(false);
		Line->RegisterComponent();
		Charge = NewObject<URLBossChargeComponent>(Enemy);
		auto* Settings = NewObject<URLBossChargeDataAsset>(Charge);
		Settings->DecalMaterial = Warning;
		Settings->PreparationDuration = 0.9f;
		Settings->Speed = 2800.f;
		Settings->BrakingDuration = 0.1f;
		Settings->RecoveryDuration = 1.4f;
		Charge->Settings = Settings;
		Charge->bAssaultCharge = true;
		Charge->bMirrorCharge = bMirrorCharge;
		Charge->OnChargerStagger.BindUObject(this, &ThisClass::Impact);
		Charge->RegisterComponent();
		Charge->InitializeShieldCharge(Line);
		Enemy->TrialKit->SetCharge(Charge);
	}
	else
	{
		Bomb = Shot;
		bRing = Marker->ActorHasTag(TEXT("RL.Ring"));
		Enemy->FindComponentByClass<URLEnemyMovementComponent>()->EnablePracticeStrafe();
	}
	Schedule(0.8f + 0.18f * Index);
}

void URLAssaultEnemyComponent::Schedule(float Delay)
{
	GetWorld()->GetTimerManager().SetTimer(ActionTimer, this, &ThisClass::Act, Delay);
}

void URLAssaultEnemyComponent::Act()
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Enemy->IsPoolActive() || !Chamber.IsValid() || bDead) { return; }
	if (Enemy->IsSpawning()) { Schedule(0.1f); return; }
	if (Charge)
	{
		if (Charge->IsActive() || !Chamber->ReserveCharge(*Enemy) || !Charge->StartShieldCharge())
		{
			Schedule(0.15f);
			return;
		}
		Schedule(4.5f);
		return;
	}
	bWarning = !bWarning;
	if (Paint) { Paint->SetScalarParameterValue(TEXT("EmissiveIntensity"), bWarning ? 6.f : 1.25f); }
	Light->SetIntensity(bWarning ? 6500.f : 650.f);
	if (bWarning)
	{
		Enemy->AttackComponent->PrepareShot(.6f);
		Schedule(.6f);
		return;
	}
	// Bombers launch at the definition speed, bypassing the shared explosive slowdown.
	auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
	if (Bomb && Attack->FireControlledShot(Bomb->ProjectileSpeed, Bomb))
	{
		if (bRing && ++Shots % 3 == 0) { Attack->FireStandaloneRing(); }
		Enemy->FindComponentByClass<URLEnemyMovementComponent>()->BeginReposition(0.85f);
	}
	Schedule(1.9f);
}

void URLAssaultEnemyComponent::Impact()
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (Enemy->IsShieldEmitterActive())
	{
		Enemy->FindComponentByClass<URLEnemyShieldComponent>()->BreakBarrier(Enemy->GetActorForwardVector());
	}
	Stun(1.5f);
}

void URLAssaultEnemyComponent::Stun(float Duration)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (Charge) { Charge->Cancel(); }
	if (Paint) { Paint->SetScalarParameterValue(TEXT("EmissiveIntensity"), 1.25f); }
	if (Light) { Light->SetIntensity(0); }
	bWarning = false;
	Enemy->SetTutorialCombatControlled(true);
	Enemy->SetTutorialMovementLocked(true);
	GetWorld()->GetTimerManager().SetTimer(ActionTimer, this, &ThisClass::Resume, Duration);
}

void URLAssaultEnemyComponent::Resume()
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Enemy->IsPoolActive() || bDead) { return; }
	Enemy->SetTutorialMovementLocked(false);
	if (Light) { Light->SetIntensity(650); }
	if (Charge)
	{
		const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
		Schedule(Mode && Mode->GetRemainingEnemyCount() == 1 ? 0.65f : 1.6f);
	}
	else if (Bomb) { Schedule(0.3f); }
	else { Enemy->SetTutorialCombatControlled(false); }
}

void URLAssaultEnemyComponent::OnKilled()
{
	if (bDead) { return; }
	bDead = true;
	if (!Bomb) { return; }
	const FVector Center = GetOwner()->GetActorLocation();
	if (Bomb->ExplosionSound) { UGameplayStatics::PlaySoundAtLocation(this, Bomb->ExplosionSound, Center, Bomb->ExplosionSoundVolume); }
	if (auto* Pool = GetWorld()->GetSubsystem<URLVFXPoolSubsystem>(); Pool && Bomb->ExplosionVFX)
	{
		Pool->PlaySystemAtLocation(Bomb->ExplosionVFX, Center, FRotator::ZeroRotator, FVector(Bomb->ExplosionVFXScale));
	}
	for (TActorIterator<ARLEnemyCharacter> It(GetWorld()); It; ++It)
	{
		auto* Other = *It;
		if (!Other->IsPoolActive() || Other->IsSpawning() || FVector::DistSquared2D(Center, Other->GetActorLocation()) > 500.f * 500.f) { continue; }
		const auto* Role = Other->FindComponentByClass<URLAssaultEnemyComponent>();
		if (!Role || Role->bDead || Role->Chamber != Chamber) { continue; }
		if (Other->IsShieldEmitterActive())
		{
			Other->FindComponentByClass<URLEnemyShieldComponent>()->BreakBarrier(Other->GetActorLocation() - Center);
		}
		else { UGameplayStatics::ApplyDamage(Other, 1.f, nullptr, GetOwner(), nullptr); }
	}
}

void URLAssaultEnemyComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(ActionTimer); }
	if (!bDestroyingHierarchy)
	{
		for (const auto& Plate : Plates) { if (IsValid(Plate)) { Plate->DestroyComponent(); } }
		if (IsValid(Charge)) { Charge->Cancel(); Charge->DestroyComponent(); }
		if (IsValid(Line)) { Line->DestroyComponent(); }
		if (IsValid(Light)) { Light->DestroyComponent(); }
	}
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
