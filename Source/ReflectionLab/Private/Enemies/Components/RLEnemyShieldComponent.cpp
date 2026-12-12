#include "Enemies/Components/RLEnemyShieldComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Combat/RLVFXPoolSubsystem.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Components/RLHealthComponent.h"

namespace
{
	const FName FadeOpacityParameter(TEXT("FadeOpacity"));
	constexpr float ShieldOpacity = 0.12f;
}

URLEnemyShieldComponent::URLEnemyShieldComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URLEnemyShieldComponent::Configure(UStaticMeshComponent* NewVisual,
	USphereComponent* NewCollider, float NewVisualRadius, const FLinearColor& Color)
{
	Visual = NewVisual;
	Collider = NewCollider;
	PersonalColor = Color;
	VisualRadius = FMath::IsFinite(NewVisualRadius) ? FMath::Max(1.0f, NewVisualRadius) : 99.0f;
	MaterialInstance = Visual ? Visual->CreateDynamicMaterialInstance(0) : nullptr;
	if (MaterialInstance)
	{
		MaterialInstance->SetVectorParameterValue(TEXT("ProjectileColor"), Color);
		MaterialInstance->SetScalarParameterValue(TEXT("EmissiveIntensity"), 8.0f);
		MaterialInstance->SetScalarParameterValue(FadeOpacityParameter, ShieldOpacity);
	}
	UpdateVisual();
}

bool URLEnemyShieldComponent::IsEmitterActive() const
{
	const ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	return bEmitterActive && Enemy && Enemy->IsPoolActive();
}

void URLEnemyShieldComponent::SetEmitter(bool bEnabled)
{
	const ARLEnemyCharacter* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	bEmitterActive = bEnabled && Enemy && Enemy->IsPoolActive();
	UpdateVisual();
}

void URLEnemyShieldComponent::SetFadeInSeconds(float Seconds)
{
	FadeInSeconds = FMath::IsFinite(Seconds) ? FMath::Max(0.0f, Seconds) : 0.0f;
}

bool URLEnemyShieldComponent::TryAbsorbReflectedProjectile(const FVector& Incoming)
{
	if (IsSupportProtected()) { return true; }
	if (IsEmitterActive())
	{
		BreakBarrier(Incoming);
		UE_LOG(LogTemp, Display, TEXT("Shield broken on %s."), *GetOwner()->GetName());
		return true;
	}
	return false;
}

void URLEnemyShieldComponent::BreakBarrier(const FVector& Incoming)
{
	// Silent shutdown (pool return, cleanup, boss scripts) still uses SetEmitter directly.
	const bool bShatter = IsEmitterActive() && Visual && Visual->IsVisible() && !IsSupportProtected();
	SetEmitter(false);
	if (!bShatter || GetNetMode() == NM_DedicatedServer) { return; }

	const FVector Center = Visual->GetComponentLocation();
	if (ShatterSound && ShatterVolume > 0.0f)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ShatterSound, Center, ShatterVolume, FMath::FRandRange(0.96f, 1.08f));
	}
	if (!ShatterSystem || !ShardMaterial) { return; }
	auto* Pool = GetWorld()->GetSubsystem<URLVFXPoolSubsystem>();
	if (!Pool) { return; }
	if (!ShardInstance) { ShardInstance = UMaterialInstanceDynamic::Create(ShardMaterial, this); }
	if (!ShardInstance) { return; }
	const FVector Direction = Incoming.GetSafeNormal2D();
	ShardInstance->SetVectorParameterValue(TEXT("GlassTint"), PersonalColor);
	ShardInstance->SetVectorParameterValue(TEXT("Impact"), FLinearColor(Direction.X, Direction.Y, VisualRadius, 1.0f));
	ShardInstance->SetScalarParameterValue(TEXT("ShatterStart"), GetWorld()->GetTimeSeconds());
	Pool->PlaySystemAtLocation(ShatterSystem, Center, FRotator::ZeroRotator, FVector::OneVector,
		[this](UNiagaraComponent& Burst) { Burst.SetVariableMaterial(TEXT("User.Glass"), ShardInstance); });
}

void URLEnemyShieldComponent::UpdateVisual()
{
	if (!Visual) { return; }
	const auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	const bool bSupported = IsSupportProtected();
	const bool bVisible = Enemy && !Enemy->IsSpawning() && (IsEmitterActive() || bSupported);
	const bool bBecomingVisible = bVisible && !Visual->IsVisible();
	const float SphereMeshRadius = 50.0f;
	Visual->SetRelativeScale3D(FVector(VisualRadius / SphereMeshRadius));
	if (Collider)
	{
		Collider->SetCollisionEnabled(bVisible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
	if (!bVisible)
	{
		SetComponentTickEnabled(false);
	}
	if (MaterialInstance)
	{
		MaterialInstance->SetVectorParameterValue(TEXT("ProjectileColor"), bSupported ? SupportColor : PersonalColor);
		if (bBecomingVisible)
		{
			FadeElapsed = 0.0f;
			const bool bFade = FadeInSeconds > 0.0f;
			MaterialInstance->SetScalarParameterValue(FadeOpacityParameter, bFade ? 0.0f : ShieldOpacity);
			SetComponentTickEnabled(bFade);
		}
	}
	Visual->SetVisibility(bVisible, true);
}

void URLEnemyShieldComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!MaterialInstance || !Visual || !Visual->IsVisible())
	{
		SetComponentTickEnabled(false);
		return;
	}
	FadeElapsed += DeltaTime;
	const float Progress = FadeInSeconds > 0.0f ? FMath::Min(FadeElapsed / FadeInSeconds, 1.0f) : 1.0f;
	MaterialInstance->SetScalarParameterValue(FadeOpacityParameter, ShieldOpacity * (1.0f - FMath::Square(1.0f - Progress)));
	if (Progress >= 1.0f) { SetComponentTickEnabled(false); }
}

bool URLEnemyShieldComponent::IsSupportProtected() const
{
	const auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	const auto* Source = SupportSource.Get();
	const auto* Health = SupportHealth.Get();
	return Enemy && Enemy->IsPoolActive() && Source && Source != Enemy && Source->IsPoolActive() &&
		Source->GetPoolActivationSerial() == SupportSourceSerial && Health && !Health->IsDead();
}

void URLEnemyShieldComponent::SetSupportSource(ARLEnemyCharacter* Source, const FLinearColor& Color)
{
	if (Source == GetOwner() || !IsValid(Source)) { Source = nullptr; }
	const uint64 Serial = Source ? Source->GetPoolActivationSerial() : 0;
	if (SupportSource.Get() != Source || SupportSourceSerial != Serial)
	{
		if (auto* Health = SupportHealth.Get()) { Health->OnHealthChanged.RemoveDynamic(this, &ThisClass::HandleSupportHealthChanged); }
		SupportSource = Source;
		SupportSourceSerial = Serial;
		SupportHealth = Source ? Source->FindComponentByClass<URLHealthComponent>() : nullptr;
		if (auto* Health = SupportHealth.Get()) { Health->OnHealthChanged.AddUniqueDynamic(this, &ThisClass::HandleSupportHealthChanged); }
	}
	SupportColor = Color;
	UpdateVisual();
}

void URLEnemyShieldComponent::HandleSupportHealthChanged(float CurrentHealth, float MaxHealth)
{
	if (CurrentHealth <= 0.0f) { SetSupportSource(nullptr, SupportColor); }
}

void URLEnemyShieldComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Health = SupportHealth.Get()) { Health->OnHealthChanged.RemoveDynamic(this, &ThisClass::HandleSupportHealthChanged); }
	Super::EndPlay(Reason);
}

