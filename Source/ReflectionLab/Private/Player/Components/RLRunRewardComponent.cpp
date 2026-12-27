#include "Player/Components/RLRunRewardComponent.h"
#include "Player/Components/RLHealthComponent.h"
#include "Data/RLRunRewardDataAsset.h"
#include "GameFramework/Actor.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLVFXPoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLCrossReturnBoss.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraSystem.h"
#include "Player/Components/RLDodgeRollComponent.h"
#include "Player/Components/RLParryFeedbackComponent.h"
#include "Sound/SoundBase.h"

URLRunRewardComponent::URLRunRewardComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bWantsInitializeComponent = true;
}

void URLRunRewardComponent::InitializeComponent()
{
	Super::InitializeComponent();
	if (AActor* Owner = GetOwner()) { Initialize(Owner->FindComponentByClass<URLHealthComponent>()); }
}

void URLRunRewardComponent::Initialize(URLHealthComponent* Health)
{
	if (!IsValid(Health) || HealthComponent == Health) { return; }
	if (IsValid(HealthComponent))
	{
		UE_LOG(LogTemp, Warning, TEXT("Run reward health dependency is already initialized."));
		return;
	}
	HealthComponent = Health;
}

void URLRunRewardComponent::ApplyRunReward(ERLRunRewardType RewardType)
{
	// Compatibility entry point; new gameplay uses data assets via TryApplyReward.
	float Amount = 1.0f;
	switch (RewardType)
	{
	case ERLRunRewardType::WiderArc:
	case ERLRunRewardType::CloseCall: Amount = 12.0f; break;
	case ERLRunRewardType::ExtendedRange: Amount = 0.18f; break;
	case ERLRunRewardType::VelocityDrive: Amount = 0.2f; break;
	case ERLRunRewardType::Vitality: Amount = 2.0f; break;
	default: break;
	}
	if (ApplyRewardEffect(RewardType, Amount))
	{
		RecordReward(FName(*FString::Printf(TEXT("Legacy_%d"), static_cast<int32>(RewardType))),
			StaticEnum<ERLRunRewardType>()->GetDisplayNameTextByValue(static_cast<int64>(RewardType)), FText::GetEmpty());
		OnRewardsChanged.Broadcast();
	}
}

bool URLRunRewardComponent::TryApplyReward(const URLRunRewardDataAsset* Definition)
{
	if (!IsValid(Definition) || !Definition->bEnabled || !Definition->HasValidEffect()) { return false; }
	if (!ApplyRewardEffect(Definition->RewardType, Definition->Amount)) { return false; }
	if (Core == Definition->RewardType) { BlastFeedback = Definition->BlastFeedback; }
	RecordReward(FName(*Definition->GetPathName()), Definition->Title, Definition->Description);
	OnRewardsChanged.Broadcast();
	return true;
}

bool URLRunRewardComponent::ApplyRewardEffect(ERLRunRewardType RewardType, float Amount)
{
	if (!IsValid(HealthComponent) || !FMath::IsFinite(Amount) || Amount <= 0.0f) { return false; }
	switch (RewardType)
	{
	case ERLRunRewardType::ExplosiveReturn:
	case ERLRunRewardType::BlastHammer:
	case ERLRunRewardType::BlastPropulsion:
		if (Core.IsSet()) { return false; }
		Core = RewardType;
		if (HasBlastPropulsion() && GetOwner())
		{
			if (auto* Roll = GetOwner()->FindComponentByClass<URLDodgeRollComponent>()) { Roll->SetBlastPropulsion(true); }
		}
		break;
	case ERLRunRewardType::WiderArc:
		RunRewardArcBonusDegrees += Amount;
		break;
	case ERLRunRewardType::ExtendedRange:
		RunRewardRangeMultiplier += Amount;
		break;
	case ERLRunRewardType::PiercingReturn:
		RunRewardPierceBonus = static_cast<int32>(FMath::Min<int64>(MAX_int32,
			static_cast<int64>(RunRewardPierceBonus) + FMath::RoundToInt(Amount)));
		break;
	case ERLRunRewardType::PerfectFocus:
		RunRewardPerfectSplitBonus = FMath::Min(8, RunRewardPerfectSplitBonus + FMath::RoundToInt(Amount));
		break;
	case ERLRunRewardType::VelocityDrive:
		RunRewardReflectedSpeedBonus += Amount;
		break;
	case ERLRunRewardType::CloseCall:
		RunRewardCloseRangeBonus += Amount;
		break;
	case ERLRunRewardType::Vitality:
		if (!FMath::IsFinite(HealthComponent->GetMaxHealth() + Amount) ||
			!FMath::IsFinite(RunRewardMaxHealthBonus + Amount)) { return false; }
		RunRewardMaxHealthBonus += Amount;
		HealthComponent->SetMaxHealth(HealthComponent->GetMaxHealth() + Amount, true);
		break;
	case ERLRunRewardType::PerfectRecovery:
		RunRewardPerfectRecoveryAmount = static_cast<int32>(FMath::Min<int64>(MAX_int32,
			static_cast<int64>(RunRewardPerfectRecoveryAmount) + FMath::RoundToInt(Amount)));
		break;
	default:
		return false;
	}
	return true;
}

void URLRunRewardComponent::RecordReward(FName Id, const FText& Title, const FText& Description)
{
	FRLAcquiredReward* Entry = AcquiredRewards.FindByPredicate([Id](const auto& Item) { return Item.Id == Id; });
	if (!Entry) { Entry = &AcquiredRewards.AddDefaulted_GetRef(); Entry->Id = Id; Entry->Title = Title; Entry->Description = Description; }
	Entry->Count = FMath::Min(Entry->Count, MAX_int32 - 1) + 1;
}

void URLRunRewardComponent::ResetRunRewards()
{
	AcquiredRewards.Reset();
	if (HasBlastPropulsion() && GetOwner())
	{
		if (auto* Roll = GetOwner()->FindComponentByClass<URLDodgeRollComponent>()) { Roll->SetBlastPropulsion(false); }
	}
	SetCoreCharge(0);
	Core.Reset();
	BlastFeedback = nullptr;
	if (!IsValid(HealthComponent)) { return; }
	const float PreviousMaxHealthBonus = RunRewardMaxHealthBonus;
	RunRewardRangeMultiplier = 1.0f;
	RunRewardArcBonusDegrees = 0.0f;
	RunRewardPierceBonus = 0;
	RunRewardPerfectSplitBonus = 0;
	RunRewardReflectedSpeedBonus = 0.0f;
	RunRewardCloseRangeBonus = 0.0f;
	RunRewardMaxHealthBonus = 0.0f;
	RunRewardPerfectRecoveryAmount = 0;
	// Clear all modifiers before health-change listeners observe the reset.
	HealthComponent->SetMaxHealth(HealthComponent->GetMaxHealth() - PreviousMaxHealthBonus);
	OnRewardsChanged.Broadcast();
}

void URLRunRewardComponent::ApplyModifiers(FRLParryStats& Stats) const
{
	Stats.ReflectionRange = FMath::Max(1.0f, Stats.ReflectionRange * RunRewardRangeMultiplier);
	Stats.ReflectionHalfAngleDegrees = FMath::Clamp(
		Stats.ReflectionHalfAngleDegrees + RunRewardArcBonusDegrees,
		0.0f,
		180.0f);
	Stats.BasePierceCount = static_cast<int32>(FMath::Clamp<int64>(
		static_cast<int64>(Stats.BasePierceCount) + RunRewardPierceBonus, 0, MAX_int32));
	Stats.PerfectSplitProjectileCount = FMath::Clamp(
		Stats.PerfectSplitProjectileCount + RunRewardPerfectSplitBonus,
		1,
		8);
	Stats.PerfectSplitRewardBonus = RunRewardPerfectSplitBonus;
	Stats.MaxReflectedSpeedMultiplier = FMath::Max(
		1.0f,
		Stats.MaxReflectedSpeedMultiplier + RunRewardReflectedSpeedBonus);
	Stats.CloseRangeThreshold = FMath::Max(0.0f, Stats.CloseRangeThreshold + RunRewardCloseRangeBonus);
}

void URLRunRewardComponent::ApplyPerfectRecovery(const FRLParryResult& Result)
{
	if (HealthComponent && Result.bPerfectParry && RunRewardPerfectRecoveryAmount > 0)
	{
		HealthComponent->RestoreHealth(RunRewardPerfectRecoveryAmount);
	}
}


void URLRunRewardComponent::ResetCoreCharges()
{
	SetCoreCharge(0);
	if (HasBlastPropulsion() && GetOwner())
	{
		if (auto* Roll = GetOwner()->FindComponentByClass<URLDodgeRollComponent>()) { Roll->ResetCooldown(); }
	}
}

void URLRunRewardComponent::SetCoreCharge(int32 Charge)
{
	if (CoreCharge == Charge) { return; }
	CoreCharge = Charge;
	if (GetOwner())
	{
		if (auto* Feedback = GetOwner()->FindComponentByClass<URLParryFeedbackComponent>())
		{
			Feedback->ShowCoreCharge(Charge, BlastFeedback ? BlastFeedback->HostileMaterial.Get() : nullptr);
		}
	}
}

void URLRunRewardComponent::OnParrySwing(ARLProjectile* FirstNormal)
{
	if (Core != ERLRunRewardType::ExplosiveReturn) { return; }
	if (CoreCharge < 3) { SetCoreCharge(CoreCharge + 1); }
	else if (IsValid(FirstNormal) && FirstNormal->CanArmCore())
	{
		FirstNormal->ArmCore();
		SetCoreCharge(0);
	}
}

float URLRunRewardComponent::GetBatMultiplier() const
{
	return Core == ERLRunRewardType::BlastHammer && CoreCharge == 2 ? 3.f : 1.f;
}

void URLRunRewardComponent::PlayCoreBurst(const FVector& Point, float Scale) const
{
	if (!BlastFeedback || !GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) { return; }
	if (auto* VFX = GetWorld()->GetSubsystem<URLVFXPoolSubsystem>(); VFX && BlastFeedback->ExplosionVFX)
	{
		VFX->PlaySystemAtLocation(BlastFeedback->ExplosionVFX, Point, FRotator::ZeroRotator,
			FVector(BlastFeedback->ExplosionVFXScale * Scale));
	}
	if (BlastFeedback->ExplosionSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, BlastFeedback->ExplosionSound, Point,
			BlastFeedback->ExplosionSoundVolume * Scale, Scale < .4f ? 1.55f : 1.1f);
	}
}

namespace
{
	void CoreShockwave(AActor* Player, const FVector& Center, float Radius, float Splash, AActor* Direct)
	{
		auto* World = Player->GetWorld();
		auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
		auto* Boss = Mode ? Mode->GetChamberBoss() : nullptr;
		TArray<FOverlapResult> Hits;
		World->OverlapMultiByObjectType(Hits, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
			FCollisionShape::MakeSphere(Radius), FCollisionQueryParams(SCENE_QUERY_STAT(CoreShockwave), false, Player));
		TSet<ARLEnemyCharacter*> Seen;
		for (const FOverlapResult& Hit : Hits)
		{
			auto* Enemy = Cast<ARLEnemyCharacter>(Hit.GetActor());
			if (!Enemy || !Enemy->IsPoolActive() || Enemy->IsSpawning() || Enemy == Boss ||
				Enemy->IsA<ARLCrossReturnBoss>() || Seen.Contains(Enemy)) { continue; }
			Seen.Add(Enemy);
			const FVector Offset = Enemy->GetActorLocation() - Center;
			if (Offset.SizeSquared2D() > FMath::Square(Radius)) { continue; }
			// Never treat splash as a reflected shot or bypass a personal barrier.
			if (Enemy != Direct && Splash > 0.f && !Enemy->IsShieldEmitterActive())
			{
				UGameplayStatics::ApplyDamage(Enemy, Splash, Player->GetInstigatorController(), Player, UDamageType::StaticClass());
			}
			if (IsValid(Enemy) && Enemy->IsPoolActive() && !Enemy->IsShieldEmitterActive())
			{
				const FVector Push = (Enemy == Direct ? Enemy->GetActorLocation() - Player->GetActorLocation() : Offset).GetSafeNormal2D();
				Enemy->AddActorWorldOffset(Push * 90., true);
			}
		}
	}
}

void URLRunRewardComponent::DetonateReturn(ARLProjectile& Shot, AActor* DirectTarget) const
{
	if (!GetOwner() || !Shot.HasCoreBlast() || !Shot.IsReflected()) { return; }
	const FVector Point = Shot.GetActorLocation();
	PlayCoreBurst(Point, .78f);
	CoreShockwave(GetOwner(), Point, 300.f, Shot.GetDamageAmount() * .5f, DirectTarget);
}

bool URLRunRewardComponent::OnBatStrike(const FVector& Impact)
{
	if (Core != ERLRunRewardType::BlastHammer) { return false; }
	if (CoreCharge < 2) { SetCoreCharge(CoreCharge + 1); return false; }
	SetCoreCharge(0);
	PlayCoreBurst(Impact, .65f);
	if (GetOwner()) { CoreShockwave(GetOwner(), Impact, 250.f, 0.f, nullptr); }
	return true;
}
