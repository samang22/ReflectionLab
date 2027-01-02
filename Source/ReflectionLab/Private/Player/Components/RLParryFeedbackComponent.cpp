#include "Player/Components/RLParryFeedbackComponent.h"
#include "Framework/RLUserOptions.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Player/RLPlayerCharacter.h"
#include "GameFramework/PlayerController.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Data/RLPlayerStatsDataAsset.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "CascadeFunctionLibrary.h"
#include "Particles/ParticleSystemComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

URLParryFeedbackComponent::URLParryFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<USoundBase> ImpactSound(
		TEXT("/Game/ReflectionLab/Audio/SFX/Combat/Parry/SC_ParryImpact.SC_ParryImpact"));
	ParryImpactSound = ImpactSound.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> IndicatorMaterial(
		TEXT("/Game/ReflectionLab/Art/Materials/M_ParryRangeIndicator.M_ParryRangeIndicator"));
	ParryRangeIndicatorMaterial = IndicatorMaterial.Object;
	ParryRangeIndicator = CreateDefaultSubobject<UDecalComponent>(TEXT("ParryRangeIndicator"));
	ParryRangeIndicator->SetupAttachment(this);
	// The decal material's vertical UV axis maps to the component's local right
	// axis after pitching it toward the floor, so rotate it back onto character forward.
	ParryRangeIndicator->SetRelativeRotation(FRotator(-90.0f, -90.0f, 0.0f));
	ParryRangeIndicator->DecalSize = FVector(64.0f, View.Stats.ReflectionRange, View.Stats.ReflectionRange);
	ParryRangeIndicator->SetSortOrder(5);
	ParryRangeIndicator->FadeScreenSize = 0.0f;
	ParryRangeIndicator->SetDecalMaterial(ParryRangeIndicatorMaterial);

	OverdriveAuraComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("OverdriveAuraComponent"));
	OverdriveAuraComponent->SetupAttachment(this);
	OverdriveAuraComponent->SetAutoActivate(false);
	OverdriveAuraComponent->SetAutoDestroy(false);
	OverdriveAuraComponent->SetHiddenInGame(true);
}

void URLParryFeedbackComponent::PlayBatImpactSound(bool bAlsoParried)
{
	// The spatial bat strike already played. RegisterSuccess can synchronously raise a level-up
	// before PlayParryImpactSound, so give both cues the same priority for this swing only.
	if (bAlsoParried)
	{
		BatParryFrame = GFrameCounter;
		return;
	}
	if (BatImpactSound && BatImpactVolume > 0.f)
	{
		// Keep the hand-side click below the spatial body impact.
		UGameplayStatics::PlaySound2D(this, BatImpactSound, BatImpactVolume * .38f, FMath::FRandRange(0.94f, 1.06f));
	}
}

void URLParryFeedbackComponent::PlayLaserReturn(const FVector& Contact, bool bPerfect, bool bAiming)
{
	StopLaserPulse();
	RestoreTimeDilation();
	ReleaseDelay = bPerfect ? .09f : .05f;
	PulseStart = GetWorld()->GetRealTimeSeconds();
	bPerfectLaser = bPerfect;
	if (!bAiming)
	{
		PreviousTimeDilation = UGameplayStatics::GetGlobalTimeDilation(this);
		bLaserSlowActive = true;
		UpdateLaserSlow();
		SetComponentTickEnabled(true);
	}
	auto* Hero = Cast<ARLPlayerCharacter>(GetOwner());
	if (!Hero) { return; }
	auto* Sound = bPerfect ? Hero->PerfectLaserReturnSound.Get() : Hero->LaserReturnSound.Get();
	if (Sound) { UGameplayStatics::PlaySound2D(this, Sound, bPerfect ? .95f : .83f); }
	else { PlayOverloadBurst(Contact); }
	PlayParryImpactSound(Contact, View.EnhancementLevel, bPerfect);
	auto* Camera = Hero->FindComponentByClass<UCameraComponent>();
	if (!Camera || !Hero->LaserPulseMaterial) { return; }
	if (!LaserPulse) { LaserPulse = UMaterialInstanceDynamic::Create(Hero->LaserPulseMaterial, this); }
	if (!LaserPulse) { return; }
	PulseContact = Contact;
	PulseCamera = Camera;
	Camera->AddOrUpdateBlendable(LaserPulse.Get());
	UpdateLaserPulse();
	SetComponentTickEnabled(true);
}

void URLParryFeedbackComponent::UpdateLaserSlow()
{
	// Share the contact clock with the flash, even if the camera material is unavailable.
	const float SinceRelease = float(GetWorld()->GetRealTimeSeconds() - PulseStart) - ReleaseDelay;
	const float Hold = bPerfectLaser ? .25f : .15f;
	const float Recovery = bPerfectLaser ? .18f : .12f;
	if (SinceRelease >= Hold + Recovery)
	{
		RestoreTimeDilation();
		return;
	}
	bParryHitStopActive = SinceRelease < 0.f;
	const float Rate = bParryHitStopActive ? ParryHitStopTimeDilation :
		FMath::Lerp(bPerfectLaser ? .25f : .55f, 1.f, FMath::SmoothStep(Hold, Hold + Recovery, SinceRelease));
	UGameplayStatics::SetGlobalTimeDilation(this, PreviousTimeDilation * Rate);
}

void URLParryFeedbackComponent::StopLaserPulse()
{
	if (PulseCamera.IsValid()) { PulseCamera->RemoveBlendable(LaserPulse.Get()); }
	PulseCamera.Reset();
}

void URLParryFeedbackComponent::UpdateLaserPulse()
{
	if (!PulseCamera.IsValid()) { return; }
	// Keep the discharge synchronized with the audio through hit stop.
	const float Age = GetWorld()->GetRealTimeSeconds() - PulseStart;
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	int32 W = 0, H = 0;
	FVector2D Center;
	if (PC) { PC->GetViewportSize(W, H); }
	if (Age >= ReleaseDelay + .26f || W <= 0 || H <= 0 ||
		!PC->ProjectWorldLocationToScreen(PulseContact, Center))
	{
		StopLaserPulse();
		return;
	}
	const auto& Options = FRLUserOptions::Get(this);
	LaserPulse->SetVectorParameterValue(TEXT("ContactUV"), FLinearColor(Center.X/W, Center.Y/H, float(W)/H));
	LaserPulse->SetVectorParameterValue(TEXT("Timing"), FLinearColor(Age, ReleaseDelay, bPerfectLaser ? 1.f : 0.f));
	LaserPulse->SetVectorParameterValue(TEXT("Strength"), FLinearColor(Options.Flash, Options.Shake, 0.f));
}

void URLParryFeedbackComponent::PlayOverloadBurst(const FVector& Location)
{
	PlayBatHit(Location);
	if (ParryImpactSound) { UGameplayStatics::PlaySound2D(this, ParryImpactSound, 0.85f, 0.52f); }
	if (ParrySwingSound) { UGameplayStatics::PlaySound2D(this, ParrySwingSound, 0.65f, 1.65f); }
}

void URLParryFeedbackComponent::ShowBatFlash(const FVector& Location)
{
	if (!IndicatorPlaneMesh || !BatImpactMaterial) { return; }

	// Reuse one camera-facing flash per simultaneous contact. Keep it at the hit point during follow-through.
	UStaticMeshComponent* Flash = nullptr;
	for (auto& Candidate : BatFlashes)
	{
		if (!Candidate->IsVisible()) { Flash = Candidate; break; }
	}
	if (!Flash)
	{
		Flash = NewObject<UStaticMeshComponent>(GetOwner());
		Flash->SetupAttachment(this);
		Flash->SetAbsolute(true, true, true);
		Flash->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Flash->SetGenerateOverlapEvents(false);
		Flash->SetCanEverAffectNavigation(false);
		Flash->SetCastShadow(false);
		Flash->SetReceivesDecals(false);
		Flash->SetTranslucentSortPriority(20);
		Flash->SetStaticMesh(IndicatorPlaneMesh);
		Flash->SetMaterial(0, BatImpactMaterial);
		Flash->RegisterComponent();
		BatFlashes.Add(Flash);
	}
	const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Normal = Camera ? Camera->GetCameraLocation() - Location : FVector::UpVector;
	Flash->SetWorldLocationAndRotation(Location, FRotationMatrix::MakeFromZ(Normal).Rotator());
	Flash->SetWorldScale3D(FVector(1.65f * FRLUserOptions::Get(this).Flash));
	Flash->SetCustomPrimitiveDataFloat(0, GetWorld()->GetTimeSeconds());
	Flash->SetVisibility(true);
	FTimerHandle Expiry;
	GetWorld()->GetTimerManager().SetTimer(Expiry, FTimerDelegate::CreateWeakLambda(Flash, [Flash]
	{
		Flash->SetVisibility(false);
	}), 0.12f, false);
}

void URLParryFeedbackComponent::PlayBarrierHit(AActor& Enemy, const FVector& Direction, bool bCounter, float Pitch)
{
	if (auto* Shield = Enemy.FindComponentByClass<URLEnemyShieldComponent>())
	{
		Shield->ShowBatPulse(BarrierPulseMaterial, Direction, bCounter);
	}
	if (auto* Sound = bCounter ? BarrierCounterSound.Get() : BarrierBlockedSound.Get())
	{
		UGameplayStatics::PlaySound2D(this, Sound, bCounter ? .9f : .48f, Pitch);
	}
}

void URLParryFeedbackComponent::PlayBatHit(const FVector& Location)
{
	UWorld* World = GetWorld();
	const AActor* Player = GetOwner();
	if (!World || !Player) { return; }
	ShowBatFlash(Location);
	if (!BatHitSparks) { return; }

	const FVector Forward = Player->GetActorForwardVector().GetSafeNormal2D();
	constexpr float BurstCleanupDelay = 1.05f;
	auto* Sparks = UCascadeFunctionLibrary::SpawnEmitterAtLocation(this, BatHitSparks, Location,
		FRotationMatrix::MakeFromZ(Forward).Rotator(), FVector(BatHitSparkScale), true, EPSCPoolMethod::ManualRelease);
	if (!Sparks) { return; }

	FTimerHandle Expiry;
	World->GetTimerManager().SetTimer(Expiry, FTimerDelegate::CreateWeakLambda(Sparks, [Sparks]
	{
		if (Sparks->PoolingMethod == EPSCPoolMethod::ManualRelease)
		{
			Sparks->ReleaseToPool();
			if (Sparks->PoolingMethod == EPSCPoolMethod::ManualRelease_OnComplete) { Sparks->Complete(); }
		}
		else
		{
			Sparks->DestroyComponent();
		}
	}), BurstCleanupDelay, false);
}

void URLParryFeedbackComponent::OnRegister()
{
	Super::OnRegister();
	if (IsTemplate())
	{
		return;
	}

	// Blueprint instancing can leave nested subobjects attached to the component
	// template. Rebind them to this instance before their own registration.
	USceneComponent* const FeedbackChildren[] = {ParryRangeIndicator.Get(), OverdriveAuraComponent.Get()};
	for (USceneComponent* Child : FeedbackChildren)
	{
		if (Child && !Child->IsTemplate() && Child->GetAttachParent() != this)
		{
			ensureMsgf(
				Child->AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform),
				TEXT("Failed to attach parry feedback component %s to %s."),
				*Child->GetName(),
				*GetName());
		}
	}
}

void URLParryFeedbackComponent::BeginPlay()
{
	Super::BeginPlay();
	if (IndicatorPlaneMesh && IndicatorPlaneMaterial)
	{
		IndicatorPlane = NewObject<UStaticMeshComponent>(GetOwner());
		IndicatorPlane->SetupAttachment(this);
		IndicatorPlane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		IndicatorPlane->SetGenerateOverlapEvents(false);
		IndicatorPlane->SetCanEverAffectNavigation(false);
		IndicatorPlane->SetCastShadow(false);
		IndicatorPlane->SetReceivesDecals(false);
		IndicatorPlane->SetStaticMesh(IndicatorPlaneMesh);
		IndicatorPlane->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		ParryRangeIndicatorMaterialInstance = IndicatorPlane->CreateDynamicMaterialInstance(0, IndicatorPlaneMaterial);
		IndicatorPlane->RegisterComponent();
	}
	else if (ParryRangeIndicatorMaterial)
	{
		ParryRangeIndicator->SetDecalMaterial(ParryRangeIndicatorMaterial);
		ParryRangeIndicatorMaterialInstance = ParryRangeIndicator->CreateDynamicMaterialInstance();
	}
	UpdateParryRangeIndicator();
	UpdateEnhancementLights();
}

void URLParryFeedbackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopLaserPulse();
	ClearParrySuccessIndicator();
	if (IsValid(PerfectParryAudioComponent)) { PerfectParryAudioComponent->Stop(); }
	PerfectParryAudioComponent = nullptr;
	if (IsValid(PowerLevelUpAudioComponent)) { PowerLevelUpAudioComponent->Stop(); }
	PowerLevelUpAudioComponent = nullptr;
	RestoreTimeDilation();
	SetComponentTickEnabled(false);
	Super::EndPlay(EndPlayReason);
}

void URLParryFeedbackComponent::InitializeEnhancementLights(UStaticMeshComponent* Bat)
{
	if (BatLight || !EnhancementLightMesh || !EnhancementLightMaterial || !Bat || !Bat->GetStaticMesh()) { return; }
	const auto CreateLight = [this](USceneComponent* Parent)
	{
		auto* Light = NewObject<UStaticMeshComponent>(GetOwner());
		Light->SetupAttachment(Parent);
		Light->SetStaticMesh(EnhancementLightMesh);
		Light->SetMaterial(0, EnhancementLightMaterial);
		Light->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Light->SetCanEverAffectNavigation(false);
		Light->SetCastShadow(false);
		Light->SetReceivesDecals(false);
		Light->SetVisibility(false);
		Light->RegisterComponent();
		return Light;
	};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* Light = CreateLight(this);
		Light->SetRelativeLocation(FVector(-20, (Index - 1.5f) * 5.5f, 65));
		Light->SetRelativeScale3D(FVector(0.065f, 0.04f, 0.018f));
		EnhancementLights.Add(Light);
	}
	const FBox BatBounds = Bat->GetStaticMesh()->GetBoundingBox();
	const FVector Center = BatBounds.GetCenter();
	const FVector Extent = BatBounds.GetExtent();
	BatLightStart = FVector(Center.X, Center.Y, BatBounds.Min.Z + Extent.Z * 0.16);
	BatLightEnd = FVector(Center.X, Center.Y, BatBounds.Max.Z - Extent.Z * 0.08);
	BatLight = CreateLight(Bat);
	CoreLight = CreateLight(Bat);
	CoreLight->SetRelativeLocation(BatLightEnd + FVector(0,0,Extent.Z * .09));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto* Segment = CreateLight(this);
		Segment->SetAbsolute(true, true, true);
		SwingTrail.Add(Segment);
	}
	BatIdleLightScale = FVector(Extent.X * 0.023, Extent.Y * 0.023, Extent.Z * 0.0008);
	BatLight->SetRelativeScale3D(BatIdleLightScale);
	BatPulseLight = NewObject<UPointLightComponent>(GetOwner());
	BatPulseLight->SetupAttachment(BatLight);
	BatPulseLight->SetMobility(EComponentMobility::Movable);
	BatPulseLight->SetCastShadows(false);
	BatPulseLight->SetLightColor(FLinearColor(0.12f, 0.85f, 1.0f));
	BatPulseLight->SetAttenuationRadius(190.0f);
	BatPulseLight->SetVisibility(false);
	BatPulseLight->RegisterComponent();
	UpdateEnhancementLights();
}

void URLParryFeedbackComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	UpdateLaserPulse();
	if (bLaserSlowActive) { UpdateLaserSlow(); }
	if (!BatLight) { SetComponentTickEnabled(bLaserSlowActive || PulseCamera.IsValid()); return; }
	UpdateSwingTrail(DeltaTime);
	if (!BatPulseLight->IsVisible())
	{
		SetComponentTickEnabled(bLaserSlowActive || PulseCamera.IsValid() || (View.bAttemptInProgress && View.ComboCount > 0));
		return;
	}
	constexpr float SweepDuration = 0.13f;
	constexpr float BurstDuration = 0.24f;
	PulseElapsed += DeltaTime;
	const float Sweep = FMath::Clamp(PulseElapsed / SweepDuration, 0.0f, 1.0f);
	const float Burst = 1.0f - FMath::Clamp((PulseElapsed - SweepDuration) / BurstDuration, 0.0f, 1.0f);
	const float Strength = 1.0f + 0.35f * FMath::Clamp(View.EnhancementLevel - 2, 0, 2);
	BatLight->SetRelativeLocation(FMath::Lerp(BatLightStart, BatLightEnd, Sweep));
	BatLight->SetRelativeScale3D(GetChargedBatScale() *
		FMath::Lerp(FVector::OneVector, FVector(2.3f, 2.3f, 2.0f) * Strength, Burst));
	BatPulseLight->SetIntensity(210.0f * Strength * FMath::Square(Burst) * (0.25f + 0.75f * Sweep));
	if (Burst <= 0.0f)
	{
		BatPulseLight->SetVisibility(false);
		UpdateEnhancementLights();
	}
}

void URLParryFeedbackComponent::ShowCoreCharge(int32 Charge, UMaterialInterface* ChargeMaterial)
{
	if (!CoreLight) { return; }
	CoreLight->SetVisibility(Charge > 0);
	if (!Charge) { return; }
	auto* Glow = Cast<UMaterialInstanceDynamic>(CoreLight->GetMaterial(0));
	if (!Glow) { Glow = CoreLight->CreateDynamicMaterialInstance(0, ChargeMaterial); }
	if (Glow)
	{
		Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(1.f, .18f, .005f));
		Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.f + 2.f * Charge);
	}
	CoreLight->SetRelativeScale3D(BatIdleLightScale * FVector(1.2 + Charge * .6, 1.2 + Charge * .6, 2. + Charge * 2.));
}

FVector URLParryFeedbackComponent::GetChargedBatScale() const
{
	const float Charge = FMath::Clamp(View.ComboCount / 12.0f, 0.0f, 1.0f);
	return BatIdleLightScale * FVector(1.0f + Charge, 1.0f + Charge, 1.0f + 5.0f * Charge);
}

void URLParryFeedbackComponent::UpdateSwingTrail(float DeltaTime)
{
	if (!View.bAttemptInProgress || View.ComboCount <= 0)
	{
		SwingSamples.Reset();
		for (UStaticMeshComponent* Segment : SwingTrail) { Segment->SetVisibility(false); }
		return;
	}
	const FTransform BatPose = BatLight->GetAttachParent()->GetComponentTransform();
	FTransform TipPose = BatPose;
	TipPose.SetLocation(BatPose.TransformPosition(BatLightEnd));
	for (auto& Sample : SwingSamples) { Sample.Age += DeltaTime; }
	const int32 SegmentCount = FMath::Clamp(1 + View.ComboCount / 4, 1, SwingTrail.Num());
	constexpr float SampleInterval = 0.025f;
	constexpr float FadeTime = 0.09f;
	for (int32 Index = 0; Index < SwingTrail.Num(); ++Index)
	{
		auto* Segment = SwingTrail[Index].Get();
		const bool bShowSample = Index < SegmentCount && SwingSamples.IsValidIndex(Index) &&
			SwingSamples[Index].Age < FadeTime &&
			FVector::DistSquared(TipPose.GetLocation(), SwingSamples[Index].Transform.GetLocation()) > 9.0f;
		Segment->SetVisibility(bShowSample);
		if (!bShowSample) { continue; }
		const auto& Sample = SwingSamples[Index];
		FTransform Transform = Sample.Transform;
		const float Fade = 1.0f - Sample.Age / FadeTime;
		Transform.SetScale3D(Transform.GetScale3D() * GetChargedBatScale() * Fade);
		Segment->SetWorldTransform(Transform);
	}
	if (SwingSamples.IsEmpty() || SwingSamples[0].Age >= SampleInterval)
	{
		if (SwingSamples.Num() == SwingTrail.Num()) { SwingSamples.Pop(); }
		SwingSamples.Insert(FBatTrailSample{TipPose, 0.0f}, 0);
	}
}

void URLParryFeedbackComponent::Configure(const URLPlayerStatsDataAsset* PlayerStatsData)
{
	if (!PlayerStatsData) { return; }
	PerfectHitStopDurationMultiplier = FMath::Max(
		1.0f,
		PlayerStatsData->PerfectHitStopDurationMultiplier);
	OverdriveHitStopDurationMultiplier = FMath::Max(
		1.0f,
		PlayerStatsData->OverdriveHitStopDurationMultiplier);
	ParryIndicatorIdleOpacity = FMath::Clamp(PlayerStatsData->IndicatorIdleOpacity, 0.0f, 1.0f);
	ParryIndicatorActiveOpacity = FMath::Clamp(PlayerStatsData->IndicatorActiveOpacity, 0.0f, 1.0f);
	ParryIndicatorSuccessOpacity = FMath::Clamp(PlayerStatsData->IndicatorSuccessOpacity, 0.0f, 1.0f);
	ParryIndicatorUnavailableOpacity = FMath::Clamp(
		PlayerStatsData->IndicatorUnavailableOpacity,
		0.0f,
		1.0f);
	ParryImpactSoundVolume = FMath::Clamp(PlayerStatsData->ImpactSoundVolume, 0.0f, 1.0f);
	PerfectParrySound = PlayerStatsData->PerfectParrySound;
	PerfectParrySoundVolume = FMath::Clamp(PlayerStatsData->PerfectParrySoundVolume, 0.0f, 2.0f);
	PerfectImpactVolumeMultiplier = FMath::Clamp(PlayerStatsData->PerfectImpactVolumeMultiplier, 0.0f, 1.0f);
	PowerLevelUpSound = PlayerStatsData->PowerLevelUpSound;
	PowerLevelUpSoundVolume = FMath::Clamp(PlayerStatsData->PowerLevelUpSoundVolume, 0.0f, 2.0f);
	ParrySwingSound = PlayerStatsData->SwingSound;
	ParrySwingSoundVolume = FMath::Clamp(PlayerStatsData->SwingSoundVolume, 0.0f, 1.0f);
	ParryComboImpactSounds = PlayerStatsData->ComboImpactSounds;
	ParryHitStopDuration = FMath::Max(0.0f, PlayerStatsData->HitStopDuration);
	ParryHitStopTimeDilation = FMath::Clamp(PlayerStatsData->HitStopTimeDilation, 0.01f, 1.0f);
	ParryComboImpactSoundVolumes.Reset(PlayerStatsData->ComboImpactSoundVolumes.Num());
	for (const float Volume : PlayerStatsData->ComboImpactSoundVolumes)
	{
		ParryComboImpactSoundVolumes.Add(FMath::Clamp(Volume, 0.0f, 2.0f));
	}


}

void URLParryFeedbackComponent::UpdateView(const FRLParryViewState& State)
{
	// The progression broadcasts twice on a level-up; only the actual rising
	// edge should sound. Initial synchronization and downgrades remain silent.
	const bool bLevelIncreased = bHasViewState && State.EnhancementLevel > View.EnhancementLevel;
	View = State;
	bHasViewState = true;
	if (bLevelIncreased && BatLight)
	{
		PulseElapsed = 0.0f;
		BatLight->SetRelativeLocation(BatLightStart);
		BatLight->SetVisibility(true);
		BatPulseLight->SetIntensity(52.5f);
		BatPulseLight->SetVisibility(true);
		SetComponentTickEnabled(true);
	}
	if (bLevelIncreased && PowerLevelUpSound && PowerLevelUpSoundVolume > 0.0f && GetWorld())
	{
		if (IsValid(PowerLevelUpAudioComponent)) { PowerLevelUpAudioComponent->Stop(); }
		const float Gain = BatParryFrame == GFrameCounter ? .45f : 1.f;
		PowerLevelUpAudioComponent = UGameplayStatics::SpawnSound2D(this, PowerLevelUpSound, PowerLevelUpSoundVolume * Gain);
	}
	UpdateParryRangeIndicator();
	UpdateEnhancementLights();
}

void URLParryFeedbackComponent::UpdateEnhancementLights()
{
	for (int32 Index = 0; Index < EnhancementLights.Num(); ++Index)
	{
		EnhancementLights[Index]->SetVisibility(Index < View.EnhancementLevel);
	}
	if (BatLight && !BatPulseLight->IsVisible())
	{
		BatLight->SetRelativeLocation(BatLightEnd);
		BatLight->SetRelativeScale3D(GetChargedBatScale());
		BatLight->SetVisibility(View.ComboCount > 0 || View.EnhancementLevel >= 4);
	}
	if (BatLight)
	{
		if (!View.bAttemptInProgress || View.ComboCount <= 0) { UpdateSwingTrail(0.0f); }
		SetComponentTickEnabled(bLaserSlowActive || PulseCamera.IsValid() || BatPulseLight->IsVisible() || (View.bAttemptInProgress && View.ComboCount > 0));
	}
}


void URLParryFeedbackComponent::UpdateParryRangeIndicator()
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!ParryRangeIndicator || !Character)
	{
		return;
	}

	if (IndicatorPlane)
	{
		ParryRangeIndicator->SetVisibility(false);
		IndicatorPlane->SetVisibility(bShowParryRangeIndicator);
		const float Radius = View.Stats.ReflectionRange;
		const FVector Extent = IndicatorPlaneMesh->GetBounds().BoxExtent;
		IndicatorPlane->SetRelativeScale3D(FVector(Radius / FMath::Max(Extent.X, 1.0), Radius / FMath::Max(Extent.Y, 1.0), 1.0));
		IndicatorPlane->SetRelativeLocation(FVector(0, 0, 3.f - Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	}
	else
	{
		ParryRangeIndicator->SetVisibility(bShowParryRangeIndicator, true);
		const FVector DesiredDecalSize(64.0f, View.Stats.ReflectionRange, View.Stats.ReflectionRange);
		if (!ParryRangeIndicator->DecalSize.Equals(DesiredDecalSize))
		{
			ParryRangeIndicator->DecalSize = DesiredDecalSize;
			// DecalSize is copied into the render proxy; direct assignment alone
			// leaves its projection unchanged while material radius ratios update.
			ParryRangeIndicator->MarkRenderStateDirty();
		}
		ParryRangeIndicator->SetRelativeLocation(FVector(
			0.0f,
			0.0f,
			-Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + 30.0f));
		UMaterialInterface* const IndicatorMaterial = ParryRangeIndicatorMaterialInstance
			? static_cast<UMaterialInterface*>(ParryRangeIndicatorMaterialInstance)
			: ParryRangeIndicatorMaterial.Get();
		if (ParryRangeIndicator->GetDecalMaterial() != IndicatorMaterial)
		{
			ParryRangeIndicator->SetDecalMaterial(IndicatorMaterial);
		}
	}

	if (ParryRangeIndicatorMaterialInstance)
	{
		ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(
			TEXT("HalfAngleRadians"), FMath::DegreesToRadians(View.Stats.ReflectionHalfAngleDegrees));
		const float PerfectBandInnerRadiusUv = 0.5f *
			(1.0f - View.Stats.PerfectParryOuterBandWidth / View.Stats.ReflectionRange);
		ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(
			TEXT("PerfectBandInnerRadiusUV"),
			PerfectBandInnerRadiusUv);
		UpdateParryIndicatorColor();
		ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(
			TEXT("CloseRadiusUV"), 0.5f * FMath::Clamp(
				View.Stats.CloseRangeThreshold / FMath::Max(1.0f, View.Stats.ReflectionRange), 0.0f, 1.0f));
	}
}

void URLParryFeedbackComponent::UpdateParryIndicatorColor()
{
	if (!ParryRangeIndicatorMaterialInstance)
	{
		return;
	}

	const FLinearColor IndicatorColor = View.bInHitRecovery
		? ParryCooldownIndicatorColor
		: (bShowingParrySuccessIndicator
			? ParrySuccessIndicatorColor
			: (View.bOnCooldown ? ParryCooldownIndicatorColor : ParryAvailableIndicatorColor));
	const FLinearColor PerfectIndicatorColor = View.bInHitRecovery
		? PerfectParryCooldownIndicatorColor
		: (bShowingParrySuccessIndicator
			? PerfectParrySuccessIndicatorColor
			: (View.bOnCooldown
				? PerfectParryCooldownIndicatorColor
				: PerfectParryAvailableIndicatorColor));
	ParryRangeIndicatorMaterialInstance->SetVectorParameterValue(
		TEXT("IndicatorColor"),
		IndicatorColor);
	ParryRangeIndicatorMaterialInstance->SetVectorParameterValue(
		TEXT("PerfectIndicatorColor"),
		PerfectIndicatorColor);
	ParryRangeIndicatorMaterialInstance->SetVectorParameterValue(
		TEXT("CloseIndicatorColor"),
		((View.bInHitRecovery || View.bOnCooldown) && !bShowingParrySuccessIndicator)
			? FLinearColor(0.5f, 0.08f, 0.22f, 1.0f)
			: (bShowingParrySuccessIndicator
				? FLinearColor(0.03f, 0.56f, 1.0f, 1.0f)
				: FLinearColor(0.01f, 0.32f, 1.0f, 1.0f)));

	ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(
		TEXT("StrikeActive"), View.bActive && !View.bInHitRecovery ? 1.0f : 0.0f);
	if (!bShowingParrySuccessIndicator || View.bInHitRecovery)
	{
		ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(TEXT("SuccessGrade"), 0.0f);
	}
	const float IndicatorOpacity = bShowingParrySuccessIndicator
		? ParryIndicatorSuccessOpacity
		: ((View.bInHitRecovery || View.bOnCooldown)
			? ParryIndicatorUnavailableOpacity
			: (View.bAttemptInProgress || View.bActive)
				? ParryIndicatorActiveOpacity
				: ParryIndicatorIdleOpacity);
	ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(
		TEXT("IndicatorOpacity"),
		IndicatorOpacity);
}

void URLParryFeedbackComponent::ShowParrySuccessIndicator(bool bPerfectParry)
{
	if (!GetWorld()) { return; }
	bShowingParrySuccessIndicator = true;
	if (ParryRangeIndicatorMaterialInstance)
	{
		ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(TEXT("SuccessGrade"), bPerfectParry ? 2.0f : 1.0f);
		ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(TEXT("PulseStart"), GetWorld()->GetTimeSeconds());
		ParryRangeIndicatorMaterialInstance->SetScalarParameterValue(TEXT("PulseDuration"), ParrySuccessIndicatorDuration);
	}
	UpdateParryIndicatorColor();
	GetWorld()->GetTimerManager().ClearTimer(ParrySuccessIndicatorTimerHandle);

	if (ParrySuccessIndicatorDuration <= 0.0f)
	{
		ClearParrySuccessIndicator();
		return;
	}

	GetWorld()->GetTimerManager().SetTimer(
		ParrySuccessIndicatorTimerHandle,
		this,
		&ThisClass::ClearParrySuccessIndicator,
		ParrySuccessIndicatorDuration,
		false);
}

void URLParryFeedbackComponent::ClearParrySuccessIndicator()
{
	if (!GetWorld()) { return; }
	GetWorld()->GetTimerManager().ClearTimer(ParrySuccessIndicatorTimerHandle);
	bShowingParrySuccessIndicator = false;
	UpdateParryIndicatorColor();
}

void URLParryFeedbackComponent::TriggerParryHitStop(bool bPerfectParry, bool bOverdrive, float Minimum)
{
	const float Multiplier = bOverdrive ? OverdriveHitStopDurationMultiplier
		: (bPerfectParry ? PerfectHitStopDurationMultiplier : 1.0f);
	TriggerHitStop(FMath::Max(Minimum, ParryHitStopDuration * Multiplier));
}

void URLParryFeedbackComponent::TriggerHitStop(float Duration)
{
	UWorld* World = GetWorld();
	if (!World || Duration <= 0.0f || ParryHitStopTimeDilation >= 1.0f)
	{
		return;
	}

	if (bLaserSlowActive) { RestoreTimeDilation(); }
	if (!bParryHitStopActive)
	{
		PreviousTimeDilation = UGameplayStatics::GetGlobalTimeDilation(World);
	}
	bParryHitStopActive = true;
	const float EffectiveTimeDilation = ParryHitStopTimeDilation;
	if (World->GetTimerManager().GetTimerRemaining(ParryHitStopTimerHandle) >= Duration * EffectiveTimeDilation) { return; }
	UGameplayStatics::SetGlobalTimeDilation(World, EffectiveTimeDilation);
	GetWorld()->GetTimerManager().ClearTimer(ParryHitStopTimerHandle);
	GetWorld()->GetTimerManager().SetTimer(
		ParryHitStopTimerHandle,
		this,
		&ThisClass::RestoreTimeDilation,
		FMath::Max(KINDA_SMALL_NUMBER, Duration * EffectiveTimeDilation),
		false);
}

void URLParryFeedbackComponent::RestoreTimeDilation()
{
	if (!GetWorld()) { return; }
	GetWorld()->GetTimerManager().ClearTimer(ParryHitStopTimerHandle);
	if (!bParryHitStopActive && !bLaserSlowActive)
	{
		return;
	}

	bLaserSlowActive = false;
	bParryHitStopActive = false;
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, PreviousTimeDilation);
	}
}

void URLParryFeedbackComponent::PlayParrySwingSound() const
{
	if (!GetOwner() || !ParrySwingSound)
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(
		this,
		ParrySwingSound,
		GetOwner()->GetActorLocation(),
		FRotator::ZeroRotator,
		ParrySwingSoundVolume);
}

void URLParryFeedbackComponent::PlayParryImpactSound(
	const FVector& SoundLocation,
	int32 EnhancementLevel,
	bool bPerfectParry)
{
	const bool bBatContact = BatParryFrame == GFrameCounter;
	bool bPerfectSoundPlaying = false;
	if (bPerfectParry && PerfectParrySound && PerfectParrySoundVolume > 0.0f && GetWorld())
	{
		// Restart the result sound instead of stacking long power-up tails.
		if (IsValid(PerfectParryAudioComponent)) { PerfectParryAudioComponent->Stop(); }
		PerfectParryAudioComponent = UGameplayStatics::SpawnSound2D(this, PerfectParrySound,
			PerfectParrySoundVolume * (bBatContact ? .45f : 1.f));
		bPerfectSoundPlaying = IsValid(PerfectParryAudioComponent);
	}
	USoundBase* SoundToPlay = ParryImpactSound;
	float VolumeMultiplier = ParryImpactSoundVolume;
	// Retain the legacy array slots: combo 3/5/8 map to enhancement stages 2/3/4.
	static constexpr int32 StageSoundIndices[] = {0, 2, 4, 7};
	const int32 StageIndex = FMath::Clamp(EnhancementLevel, 1, 4) - 1;
	const int32 ComboSoundIndex = StageSoundIndices[StageIndex];
	if (ParryComboImpactSounds.IsValidIndex(ComboSoundIndex) &&
		ParryComboImpactSounds[ComboSoundIndex])
	{
		SoundToPlay = ParryComboImpactSounds[ComboSoundIndex];
		if (ParryComboImpactSoundVolumes.IsValidIndex(ComboSoundIndex))
		{
			VolumeMultiplier = ParryComboImpactSoundVolumes[ComboSoundIndex];
		}
	}

	if (bPerfectSoundPlaying) { VolumeMultiplier *= PerfectImpactVolumeMultiplier; }
	if (bBatContact) { VolumeMultiplier *= .25f; }
	if (!SoundToPlay || VolumeMultiplier <= 0.0f)
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(
		this,
		SoundToPlay,
		SoundLocation,
		FRotator::ZeroRotator,
		VolumeMultiplier);
}

