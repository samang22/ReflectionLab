#include "Enemies/Components/RLEnemyShieldComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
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

bool URLEnemyShieldComponent::TryAbsorbReflectedProjectile()
{
	if (IsSupportProtected()) { return true; }
	if (IsEmitterActive())
	{
		SetEmitter(false);
		UE_LOG(LogTemp, Display, TEXT("Shield broken on %s."), *GetOwner()->GetName());
		return true;
	}
	return false;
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

