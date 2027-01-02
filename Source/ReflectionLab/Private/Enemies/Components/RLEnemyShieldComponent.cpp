#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLAssaultEnemyComponent.h"
#include "Enemies/Components/RLEnemyFeedbackComponent.h"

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
	const FName SpawnRevealParameter(TEXT("SpawnReveal"));
	constexpr float ShieldOpacity = 0.12f;
	constexpr float ShieldEmission = 8.f;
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
		MaterialInstance->SetScalarParameterValue(TEXT("EmissiveIntensity"), ShieldEmission);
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

void URLEnemyShieldComponent::ShowFormingShield(float Progress)
{
	// The encounter drives the visual only. SetEmitter(true) enables collision after recovery.
	if (!Visual || !MaterialInstance || IsEmitterActive() || IsSupportProtected()) { return; }
	MaterialInstance->SetScalarParameterValue(FadeOpacityParameter, ShieldOpacity * FMath::Clamp(Progress, 0.f, 1.f));
	Visual->SetVisibility(true, true);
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

void URLEnemyShieldComponent::BreakBarrier(const FVector& Incoming, bool bOverloadDefeat)
{
	// Silent shutdown (pool return, cleanup, boss scripts) still uses SetEmitter directly.
	const bool bShatter = IsEmitterActive() && Visual && Visual->IsVisible() && !IsSupportProtected();
	const bool bWasActive = IsEmitterActive();
	SetEmitter(false);
	if (bWasActive)
	{
		if (auto* Role = GetOwner()->FindComponentByClass<URLAssaultEnemyComponent>()) { Role->Stun(1.2f); }
	}
	if (GetNetMode() == NM_DedicatedServer) { return; }
	const bool bBurst = bOverloadDefeat && OverloadDefeatSound;
	if (bBurst && bWasActive && OverloadDefeatVolume > 0.f)
	{
		UGameplayStatics::PlaySoundAtLocation(this, OverloadDefeatSound, GetOwner()->GetActorLocation(),
			OverloadDefeatVolume, FMath::FRandRange(.98f, 1.02f));
	}
	if (!bShatter) { return; }
	if (auto* Feedback = GetOwner()->FindComponentByClass<URLEnemyFeedbackComponent>())
	{
		Feedback->PlayBarrierBreak(Incoming);
	}

	const FVector Center = Visual->GetComponentLocation();
	if (!bBurst && ShatterSound && ShatterVolume > 0.0f)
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

void URLEnemyShieldComponent::BeginSpawnReveal()
{
	// Only the dummy barrier implements this parameter. Leave boss recovery fades alone.
	float Value = 0.f;
	if (!MaterialInstance || !Visual || !Visual->IsVisible() || SpawnRevealSeconds <= 0.f ||
		!MaterialInstance->GetScalarParameterValue(SpawnRevealParameter, Value)) { return; }
	bRevealing = true;
	FadeElapsed = 0.f;
	MaterialInstance->SetScalarParameterValue(SpawnRevealParameter, 0.f);
	SetComponentTickEnabled(true);
}

void URLEnemyShieldComponent::SetRallyCharge(float Alpha, bool bDimEscort)
{
	if (Alpha <= 0.f && PulseDuration > .2f) { StopBatPulse(); }
	// Tint only the live material. Pool reactivation always reads the original shield color.
	if (MaterialInstance && !IsSupportProtected())
	{
		MaterialInstance->SetVectorParameterValue(TEXT("ProjectileColor"),
			bDimEscort ? FLinearColor(.05f, .55f, 1.f) :
			FMath::Lerp(PersonalColor, FLinearColor(1.f, .002f, .004f), Alpha));
		MaterialInstance->SetScalarParameterValue(TEXT("EmissiveIntensity"), ShieldEmission * (bDimEscort ? .3f : 1.f));
	}
}

void URLEnemyShieldComponent::ShowBatPulse(UMaterialInterface* Material, FVector Direction, bool bCounter)
{
	if (!Visual || !Visual->IsVisible() || !Material || PulseDuration > 0.f) { return; }
	// Render over the translucent aiming arc without changing shield collision or depth testing.
	if (!PulseShell)
	{
		PulseShell = NewObject<UStaticMeshComponent>(GetOwner());
		PulseShell->SetupAttachment(Visual);
		PulseShell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PulseShell->SetCanEverAffectNavigation(false);
		PulseShell->SetCastShadow(false);
		PulseShell->SetReceivesDecals(false);
		PulseShell->SetTranslucentSortPriority(21);
		PulseShell->SetStaticMesh(Visual->GetStaticMesh());
		PulseShell->SetRelativeScale3D(FVector(1.035));
		PulseShell->RegisterComponent();
	}
	if (!BatPulse || BatPulse->Parent != Material)
	{
		BatPulse = UMaterialInstanceDynamic::Create(Material, this);
	}
	// RGB encodes the contact normal. Length 2 selects the returning wave.
	Direction.Z = .85;
	Direction = Direction.GetSafeNormal() * (bCounter ? 2. : 1.);
	BatPulse->SetVectorParameterValue(TEXT("Center"), FLinearColor(Direction.X, Direction.Y, Direction.Z));
	BatPulse->SetScalarParameterValue(TEXT("Phase"), 0.f);
	PulseShell->SetMaterial(0, BatPulse);
	PulseShell->SetHiddenInGame(false);
	PulseShell->SetVisibility(true);
	PulseAge = 0.f;
	PulseDuration = bCounter ? .32f : .16f;
	SetComponentTickEnabled(true);
}

void URLEnemyShieldComponent::StopBatPulse()
{
	if (PulseDuration <= 0.f) { return; }
	PulseDuration = 0.f;
	PulseShell->SetHiddenInGame(true);
	Visual->SetRelativeScale3D(FVector(VisualRadius / 50.f));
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
		StopBatPulse();
		if (bRevealing && MaterialInstance) { MaterialInstance->SetScalarParameterValue(SpawnRevealParameter, 1.f); }
		bRevealing = false;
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
	if (PulseDuration > 0.f)
	{
		PulseAge += DeltaTime;
		BatPulse->SetScalarParameterValue(TEXT("Phase"), PulseAge);
		const float T = FMath::Min(PulseAge / PulseDuration, 1.f);
		const float Depth = PulseDuration > .2f ? .085f : .025f;
		Visual->SetRelativeScale3D(FVector(VisualRadius / 50.f * (1.f - Depth * FMath::Square(FMath::Sin(PI * T)))));
		if (T >= 1.f) { StopBatPulse(); }
	}
	FadeElapsed += DeltaTime;
	if (bRevealing)
	{
		const float Height = FMath::Min(FadeElapsed / FMath::Max(SpawnRevealSeconds, KINDA_SMALL_NUMBER), 1.f);
		MaterialInstance->SetScalarParameterValue(SpawnRevealParameter, Height);
		bRevealing = Height < 1.f;
	}
	const float Progress = FadeInSeconds > 0.0f ? FMath::Min(FadeElapsed / FadeInSeconds, 1.0f) : 1.0f;
	MaterialInstance->SetScalarParameterValue(FadeOpacityParameter, ShieldOpacity * (1.0f - FMath::Square(1.0f - Progress)));
	if (PulseDuration <= 0.f && !bRevealing && Progress >= 1.0f) { SetComponentTickEnabled(false); }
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

