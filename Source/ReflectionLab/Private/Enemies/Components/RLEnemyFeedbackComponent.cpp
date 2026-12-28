#include "Enemies/Components/RLEnemyFeedbackComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"

#include "Animation/RLEnemyAnimInstance.h"
#include "Combat/RLExplosionVisual.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

URLEnemyFeedbackComponent::URLEnemyFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void URLEnemyFeedbackComponent::Configure(const FRLEnemyFeedbackSettings& NewSettings)
{
	Settings = NewSettings;
}

void URLEnemyFeedbackComponent::PlayHitSound() const
{
	if (!GetOwner() || !Settings.HitSound || !FMath::IsFinite(Settings.HitSoundVolume) ||
		!FMath::IsFinite(Settings.HitSoundPitchMin) || !FMath::IsFinite(Settings.HitSoundPitchMax))
	{
		return;
	}
	UGameplayStatics::PlaySoundAtLocation(this, Settings.HitSound, GetOwner()->GetActorLocation(),
		FMath::Max(0.0f, Settings.HitSoundVolume), FMath::FRandRange(
			FMath::Max(0.1f, FMath::Min(Settings.HitSoundPitchMin, Settings.HitSoundPitchMax)),
			FMath::Max(0.1f, FMath::Max(Settings.HitSoundPitchMin, Settings.HitSoundPitchMax))));
}

void URLEnemyFeedbackComponent::InitializeShotCharge(URLEnemyAttackComponent& Attack, USceneComponent& Muzzle, UMaterialInterface* Material)
{
	ChargeSource = &Attack;
	ChargeMID = UMaterialInstanceDynamic::Create(Material, this);
	ChargeSprite = NewObject<UMaterialBillboardComponent>(GetOwner(), TEXT("ShotCharge"));
	ChargeSprite->SetupAttachment(&Muzzle);
	ChargeSprite->SetAbsolute(false, true, true);
	// Dummies launch from the capsule center. Place only the light in front of their raised hands.
	if (Muzzle.GetAttachSocketName().IsNone()) { ChargeSprite->SetRelativeLocation(FVector(80., 0., 54.)); }
	ChargeSprite->SetVisibility(false);
	ChargeSprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChargeSprite->SetGenerateOverlapEvents(false);
	ChargeSprite->SetCanEverAffectNavigation(false);
	ChargeSprite->SetCastShadow(false);
	ChargeSprite->SetTranslucentSortPriority(24);
	ChargeSprite->AddElement(ChargeMID, nullptr, false, 84.f, 84.f, nullptr);
	ChargeSprite->RegisterComponent();
	Attack.OnShotPoseChanged.BindUObject(this, &ThisClass::ScheduleShotCharge);
}

void URLEnemyFeedbackComponent::ScheduleShotCharge()
{
	auto& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(ChargeTimer);
	const double Remaining = ChargeSource->GetShotPoseRemaining();
	if (Remaining <= 0.) { HideShotCharge(); return; }
	const double Delay = Remaining - URLEnemyAttackComponent::ShotWindup;
	if (Delay > UE_KINDA_SMALL_NUMBER)
	{
		HideShotCharge();
		Timers.SetTimer(ChargeTimer, this, &ThisClass::BeginShotCharge, float(Delay));
		return;
	}
	BeginShotCharge();
}

void URLEnemyFeedbackComponent::BeginShotCharge()
{
	const auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Enemy->IsPoolActive() || !ChargeSource.IsValid()) { return; }
	FLinearColor Tint(1.f, .105f, .012f);
	if (const auto* Practice = Enemy->FindComponentByClass<URLChamberPracticeComponent>())
	{
		if (!Practice->GetProjectileTint(Tint)) { Tint = FLinearColor(.62f, .07f, 1.f); }
	}
	else if (ChargeSource->IsOvercharged()) { Tint = URLChamberPracticeComponent::OverchargeMagenta; }
	ChargeMID->SetVectorParameterValue(TEXT("ChargeColor"), Tint);
	ChargeMID->SetScalarParameterValue(TEXT("Charge"), 0.f);
	ChargeSprite->SetVisibility(true);
	SetComponentTickEnabled(true);
}

void URLEnemyFeedbackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (ImpactTime >= 0.) { UpdateImpact(); }
	if (!ChargeSprite || !ChargeSprite->IsVisible())
	{
		if (ImpactTime < 0.) { SetComponentTickEnabled(false); }
		return;
	}
	const auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!ChargeSource.IsValid() || !Enemy->IsPreparingShot()) { HideShotCharge(); return; }
	const float Progress = 1.f - float(ChargeSource->GetShotPoseRemaining()) / URLEnemyAttackComponent::ShotWindup;
	ChargeMID->SetScalarParameterValue(TEXT("Charge"), FMath::Clamp(Progress, 0.f, 1.f));
}

void URLEnemyFeedbackComponent::HideShotCharge()
{
	if (ChargeSprite && ChargeSprite->IsVisible())
	{
		ChargeSprite->SetVisibility(false);
		if (ImpactTime < 0.) { SetComponentTickEnabled(false); }
	}
}

void URLEnemyFeedbackComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ResetImpact();
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(ChargeTimer); }
	if (ChargeSource.IsValid()) { ChargeSource->OnShotPoseChanged.Unbind(); }
	Super::EndPlay(Reason);
}

void URLEnemyFeedbackComponent::PlayShootAnimation()
{
	if (auto* Kit = GetOwner()->FindComponentByClass<URLEnemyKitComponent>()) { Kit->Shot(); }
	HideShotCharge();
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (Character && Character->GetMesh())
	{
		if (URLEnemyAnimInstance* Anim = Cast<URLEnemyAnimInstance>(Character->GetMesh()->GetAnimInstance()))
		{
			Anim->PlayShootAnimation();
		}
	}
}

void URLEnemyFeedbackComponent::ResetCombatAnimation()
{
	ResetImpact();
	HideShotCharge();
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (Character && Character->GetMesh())
	{
		if (URLEnemyAnimInstance* Anim = Cast<URLEnemyAnimInstance>(Character->GetMesh()->GetAnimInstance()))
		{
			Anim->ResetCombatAnimation();
		}
	}
}

void URLEnemyFeedbackComponent::SpawnDeathEffect() const
{
	UWorld* World = GetWorld();
	if (!World || !GetOwner() || !Settings.DeathEffectShardMesh || !Settings.DeathEffectShardMaterial)
	{
		return;
	}

	FVector GroundLocation = GetOwner()->GetActorLocation();
	FHitResult GroundHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EnemyDeathEffectGroundTrace), false, GetOwner());
	const FVector TraceStart = GroundLocation + FVector(0.0f, 0.0f, 200.0f);
	const FVector TraceEnd = GroundLocation - FVector(0.0f, 0.0f, 600.0f);
	if (World->LineTraceSingleByChannel(
		GroundHit,
		TraceStart,
		TraceEnd,
		ECC_Visibility,
		QueryParams))
	{
		GroundLocation = GroundHit.ImpactPoint;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARLExplosionVisual* DeathEffect = World->SpawnActor<ARLExplosionVisual>(
		ARLExplosionVisual::StaticClass(),
		GroundLocation,
		FRotator::ZeroRotator,
		SpawnParameters);
	if (DeathEffect)
	{
		DeathEffect->Initialize(
			Settings.DeathEffectShardMesh,
			Settings.DeathEffectShardMaterial,
			Settings.DeathEffectShardScale,
			FMath::Max(1.0f, Settings.DeathEffectRadius),
			Settings.DeathEffectColor,
			false);
	}
}

