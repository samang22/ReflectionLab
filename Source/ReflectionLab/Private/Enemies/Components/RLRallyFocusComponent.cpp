#include "Enemies/Components/RLRallyFocusComponent.h"

#include "Camera/CameraComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/RLPlayerCharacter.h"
#include "Sound/SoundBase.h"

URLRallyFocusComponent::URLRallyFocusComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Surface = Cube.Object;
}

ARLEnemyCharacter* URLRallyFocusComponent::FStunnedEnemy::Resolve() const
{
	auto* Actor = Enemy.Get();
	return Actor && Actor->IsPoolActive() && Actor->GetPoolActivationSerial() == Serial ? Actor : nullptr;
}

UStaticMeshComponent* URLRallyFocusComponent::MakeRing(const FVector& Center, float Radius, float Width)
{
	const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (!Mode || !Mode->ShockwaveMaterial || !Surface) { return nullptr; }
	auto* Mesh = NewObject<UStaticMeshComponent>(GetOwner());
	Mesh->SetStaticMesh(Surface);
	Mesh->SetForceDisableNanite(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->SetReceivesDecals(false);
	Mesh->SetWorldLocation(Center);
	Mesh->SetWorldScale3D(FVector(Radius / 50.f, Radius / 50.f, 0.01f));
	auto* Glow = Mesh->CreateDynamicMaterialInstance(0, Mode->ShockwaveMaterial);
	Glow->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(0.58f, 0.055f, 1.f));
	Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 6.f);
	Glow->SetScalarParameterValue(TEXT("EdgeRadius"), 0.94f);
	Glow->SetScalarParameterValue(TEXT("BandWidth"), Width);
	Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 1.f);
	Mesh->RegisterComponent();
	return Mesh;
}

void URLRallyFocusComponent::StartImpact()
{
	Started = GetWorld()->GetTimeSeconds();
	if (const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>(); Mode && Mode->RallyPulseSound)
	{
		UGameplayStatics::PlaySound2D(this, Mode->RallyPulseSound, 0.85f, 0.72f);
	}
}

void URLRallyFocusComponent::Start(ARLEnemyCharacter& Rival, TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Escorts,
	URLProjectileDefinitionDataAsset* ShotDefinition)
{
	Definition = ShotDefinition;
	StartImpact();
	Opponent = &Rival;
	OpponentSerial = Rival.GetPoolActivationSerial();
	Origin = GetOwner()->GetActorLocation();
	Camera = GetOwner()->FindComponentByClass<UCameraComponent>();
	const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (Mode && Mode->RallyFocusMaterial && Camera.IsValid())
	{
		Overlay = UMaterialInstanceDynamic::Create(Mode->RallyFocusMaterial, this);
		Camera->AddOrUpdateBlendable(Overlay.Get());
	}
	auto MakeLight = [this](FLinearColor Tint)
	{
		auto* Light = NewObject<USpotLightComponent>(GetOwner());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensity(0.f);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetSpecularScale(0.15f);
		Light->SetAttenuationRadius(920.f);
		Light->SetOuterConeAngle(25.f);
		Light->SetInnerConeAngle(12.f);
		Light->SetLightColor(Tint);
		Light->SetWorldRotation(FRotator(-90.f, 0.f, 0.f));
		Light->RegisterComponent();
		return Light;
	};
	PlayerLight = MakeLight(FLinearColor(0.48f, 0.84f, 1.f));
	RivalLight = MakeLight(FLinearColor(0.67f, 0.36f, 1.f));
	UpdateLighting(0.f, Started);
	Stun(Escorts);
}

void URLRallyFocusComponent::Transfer(ARLEnemyCharacter& Rival,
	TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Survivors, URLProjectileDefinitionDataAsset* ShotDefinition)
{
	Started = GetWorld()->GetTimeSeconds();
	Definition = ShotDefinition;
	// Snapshot before the defeated actor returns to the pool.
	Origin = Rival.GetActorLocation();
	bTransferring = true;
	Stun(Survivors);
	ReleaseAfter(TransferCharge, true);
	double Furthest = 1.;
	for (const auto& Entry : Stunned)
	{
		if (auto* Enemy = Entry.Resolve()) { Furthest = FMath::Max(Furthest, FVector::Dist2D(Origin, Enemy->GetActorLocation())); }
	}
	for (auto& Entry : Stunned)
	{
		if (auto* Enemy = Entry.Resolve())
		{
			const double Distance = FVector::Dist2D(Origin, Enemy->GetActorLocation());
			Entry.Arrival = TransferCharge * (.12f + .62f * float(Distance / Furthest));
		}
	}
}

void URLRallyFocusComponent::Stun(TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Escorts)
{
	for (const auto& Weak : Escorts)
	{
		auto* Enemy = Weak.Get();
		if (!Enemy || !Enemy->IsPoolActive()) { continue; }
		Enemy->SetTutorialCombatControlled(true);
		Enemy->SetTutorialMovementLocked(true);
		const FVector Head = Enemy->GetActorLocation() + FVector(0, 0, Enemy->GetSimpleCollisionHalfHeight() + 20.);
		auto& Entry = Stunned.AddDefaulted_GetRef();
		Entry.Enemy = Enemy;
		Entry.Serial = Enemy->GetPoolActivationSerial();
		if (!bTransferring) { Entry.Halo = MakeRing(Head, 48.f, 0.14f); }
		Entry.Push = (Enemy->GetActorLocation() - Origin).GetSafeNormal2D() * 150.f;
		Enemy->FindComponentByClass<URLEnemyMovementComponent>()->SetFacingLocked(true);
	}
}

void URLRallyFocusComponent::UpdateLighting(float Age, double Now)
{
	if (!PlayerLight.IsValid()) { return; }
	auto* Rival = Opponent.Get();
	const bool bLive = Rival && Rival->IsPoolActive() && Rival->GetPoolActivationSerial() == OpponentSerial;
	if (!bLive && FadeStart < 0.) { ReleaseAfter(0.25f); }
	const float SinceEnd = FadeStart >= 0. ? Now - FadeStart : 0.f;
	const float Duration = bWon ? 0.4f : 0.25f;
	if (SinceEnd >= Duration) { ClearLighting(); return; }
	const float Fade = 1.f - FMath::SmoothStep(0.f, Duration, SinceEnd);
	const float Flicker = !bWon && SinceEnd > 0.f && SinceEnd < 0.07f ? 0.18f : 1.f;
	const float LightPower = 42.f * FMath::SmoothStep(0.1f, 0.4f, Age) * Fade * Flicker;
	const FVector Hero = GetOwner()->GetActorLocation();
	const FVector Other = bLive ? Rival->GetActorLocation() : Origin;
	const FVector Height(0., 0., 520.);
	PlayerLight->SetWorldLocation(Hero + Height);
	PlayerLight->SetIntensity(LightPower);
	if (RivalLight.IsValid())
	{
		RivalLight->SetWorldLocation(Other + Height);
		RivalLight->SetIntensity(bLive ? LightPower : 0.f);
	}

	auto* PC = Cast<APlayerController>(CastChecked<APawn>(GetOwner())->GetController());
	if (!Overlay || !PC || !PC->PlayerCameraManager) { return; }
	int32 Width = 0, ScreenHeight = 0;
	PC->GetViewportSize(Width, ScreenHeight);
	if (!Width || !ScreenHeight) { return; }
	auto Project = [&](const FVector& Location, float Radius)
	{
		FVector2D XY, Edge;
		if (!PC->ProjectWorldLocationToScreen(Location, XY, true)) { return FLinearColor(-2.f, -2.f, 0.f); }
		const FVector Right = PC->PlayerCameraManager->GetCameraRotation().RotateVector(FVector::RightVector);
		PC->ProjectWorldLocationToScreen(Location + Right * Radius, Edge, true);
		return FLinearColor(XY.X / Width, XY.Y / ScreenHeight, FVector2D::Distance(XY, Edge) / ScreenHeight);
	};
	auto Front = Project(Origin, 0.f);
	Front.B = FMath::Min(Age / 0.38f, 1.f);
	const float Flash = bWon ? 0.32f * (1.f - FMath::SmoothStep(0.f, 0.11f, SinceEnd)) : 0.f;
	Overlay->SetVectorParameterValue(TEXT("PulseOrigin"), Front);
	Overlay->SetVectorParameterValue(TEXT("PlayerPool"), Project(Hero, 345.f));
	Overlay->SetVectorParameterValue(TEXT("RivalPool"), bLive ? Project(Other, 370.f) : FLinearColor(-2.f, -2.f, 0.f));
	Overlay->SetVectorParameterValue(TEXT("Timing"), FLinearColor(
		FMath::SmoothStep(0.f, 0.3f, Age) * Fade, Flash, float(Width) / ScreenHeight));
}

void URLRallyFocusComponent::ClearLighting()
{
	if (Overlay && Camera.IsValid()) { Camera->RemoveBlendable(Overlay.Get()); }
	Overlay = nullptr;
	if (PlayerLight.IsValid()) { PlayerLight->DestroyComponent(); }
	if (RivalLight.IsValid()) { RivalLight->DestroyComponent(); }
	PlayerLight.Reset();
	RivalLight.Reset();
}

void URLRallyFocusComponent::ReleaseAfter(float Seconds, bool bSuccess)
{
	if (FadeStart < 0.)
	{
		bWon = bSuccess;
		FadeStart = GetWorld()->GetTimeSeconds();
	}
	ReleaseAt = GetWorld()->GetTimeSeconds() + Seconds;
}

void URLRallyFocusComponent::SetKick(float Amount)
{
	if (CameraOffset == Amount) { return; }
	if (auto* ViewCamera = GetOwner()->FindComponentByClass<UCameraComponent>())
	{
		ViewCamera->AddLocalOffset(FVector(0., 0., Amount - CameraOffset));
	}
	CameraOffset = Amount;
}

void URLRallyFocusComponent::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function)
{
	Super::TickComponent(Dt, Type, Function);
	const double Now = GetWorld()->GetTimeSeconds();
	const auto* Player = Cast<ARLPlayerCharacter>(GetOwner());
	if ((ReleaseAt > 0. && Now >= ReleaseAt) || (Player && Player->IsDead()))
	{
		if (bVolley && Player && !Player->IsDead() && Now >= ReleaseAt)
		{
			const int32 Half = (Stunned.Num() + 1) / 2;
			FireVolley(bSecondVolley ? Half : 0, bSecondVolley ? Stunned.Num() : Half);
			if (!bSecondVolley && Stunned.Num() > 1)
			{
				bSecondVolley = true;
				ReleaseAt = Now + 0.4;
				return;
			}
		}
		DestroyComponent();
		return;
	}
	const float Age = Now - Started;
	SetKick(Age < 0.18f ? 8.f * FMath::Sin(Age * 70.f) * (1.f - Age / 0.18f) : 0.f);
	UpdateLighting(Age, Now);
	UpdateEscorts(Age);
}

UStaticMeshComponent* URLRallyFocusComponent::MakeBeam(const FVector& From, const FVector& To, float Width, FLinearColor Tint)
{
	const auto* Data = Definition.Get();
	if (!Surface || !Data || !Data->HostileMaterial) { return nullptr; }
	auto* Beam = NewObject<UStaticMeshComponent>(GetOwner());
	Beam->SetStaticMesh(Surface);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetGenerateOverlapEvents(false);
	Beam->SetCanEverAffectNavigation(false);
	Beam->SetCastShadow(false);
	Beam->SetReceivesDecals(false);
	Beam->SetWorldLocationAndRotation((From + To) * 0.5, (To - From).Rotation());
	Beam->SetWorldScale3D(FVector(FVector::Distance(From, To) + Width, Width, Width) / 100.);
	auto* Glow = Beam->CreateDynamicMaterialInstance(0, Data->HostileMaterial);
	Glow->SetVectorParameterValue(TEXT("ProjectileColor"), Tint);
	Glow->SetScalarParameterValue(TEXT("EmissiveIntensity"), 4.f);
	Glow->SetScalarParameterValue(TEXT("FadeOpacity"), 0.85f);
	Beam->RegisterComponent();
	return Beam;
}

double URLRallyFocusComponent::BeginVolley()
{
	if (FadeStart >= 0. || !Opponent.IsValid()) { return 0.; }
	ReleaseAfter(0.8f);
	VolleyTarget = GetOwner()->GetActorLocation();
	// Split along the duel axis, even when the whole formation is on one side.
	const FVector Right = FVector::CrossProduct(FVector::UpVector, (Opponent->GetActorLocation() - VolleyTarget).GetSafeNormal2D());
	Stunned.Sort([Right](const FStunnedEnemy& A, const FStunnedEnemy& B)
	{
		const auto* L = A.Resolve();
		const auto* R = B.Resolve();
		return L && (!R || L->GetActorLocation().Dot(Right) < R->GetActorLocation().Dot(Right));
	});
	for (auto& Entry : Stunned)
	{
		auto* Enemy = Entry.Resolve();
		if (!Enemy || Enemy->IsSpawning()) { continue; }
		const FVector From = Enemy->GetActorLocation();
		const FVector Ray = (VolleyTarget - From).GetSafeNormal2D();
		if (Ray.IsNearlyZero()) { continue; }
		bVolley = true;
		Enemy->SetActorRotation(Ray.Rotation());
		const float Length = FVector::Dist2D(From, VolleyTarget) + 220.f;
		Entry.Sight = MakeBeam(From, From + Ray * Length, 5.f, FLinearColor(1.f, 0.015f, 0.004f));
	}
	return bVolley ? (Stunned.Num() > 1 ? 1.2 : 0.8) : 0.;
}

void URLRallyFocusComponent::FireVolley(int32 First, int32 End)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool || !Definition.IsValid() || !Opponent.IsValid() || !Opponent->IsPoolActive() ||
		Opponent->GetPoolActivationSerial() != OpponentSerial) { return; }
	for (int32 Index = First; Index < End; ++Index)
	{
		auto& Entry = Stunned[Index];
		if (auto* Sight = Entry.Sight.Get()) { Sight->DestroyComponent(); Entry.Sight.Reset(); }
		auto* Enemy = Entry.Resolve();
		if (!Enemy || Enemy->IsSpawning()) { continue; }
		auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
		if (!Attack || !Attack->GetProjectileClass()) { continue; }
		const FVector Ray = (VolleyTarget - Enemy->GetActorLocation()).GetSafeNormal2D();
		if (Ray.IsNearlyZero()) { continue; }
		const FVector From = Enemy->GetActorLocation() + Ray * (Enemy->GetSimpleCollisionRadius() + 28.f);
		if (auto* Shot = Pool->AcquireProjectile(Attack->GetProjectileClass(), FTransform(Ray.Rotation(), From), Enemy, Enemy))
		{
			Shot->InitializeFromDefinition(Definition.Get(), nullptr, false);
			Shot->SetProjectileSpeed(Shot->GetBaseSpeed() * 3.f, Ray);
			Attack->PlayLaunchSound(Definition.Get(), From);
			Attack->OnShotSpawned.ExecuteIfBound();
		}
	}
}

void URLRallyFocusComponent::UpdateTransfer(FStunnedEnemy& Entry, ARLEnemyCharacter& Enemy, float Age)
{
	constexpr float TailTime = .17f;
	constexpr int32 Segments = 6;
	const FVector End = Enemy.GetActorLocation();
	if (!Entry.bArrived && Age >= Entry.Arrival)
	{
		Entry.bArrived = true;
		Enemy.FindComponentByClass<URLEnemyAttackComponent>()->ShowOvercharge();
		Entry.Halo = MakeRing(End + FVector(0, 0, Enemy.GetSimpleCollisionHalfHeight() + 20.), 48.f, .14f);
	}
	if (Age >= Entry.Arrival + TailTime)
	{
		if (!Entry.Arcs.IsEmpty()) { ClearArcs(Entry); }
		return;
	}

	// Clip the zigzag between a travelling front and its trailing edge.
	if (Entry.Arcs.IsEmpty()) { Entry.Arcs.SetNum(Segments); }
	const FVector Side = FVector::CrossProduct(FVector::UpVector, (End - Origin).GetSafeNormal2D());
	const float Head = Age * Segments / Entry.Arrival;
	const float Tail = (Age - TailTime) * Segments / Entry.Arrival;
	FVector Last = Origin;
	for (int32 I = 0; I < Segments; ++I)
	{
		FVector Next = FMath::Lerp(Origin, End, float(I + 1) / Segments);
		if (I + 1 < Segments) { Next += Side * (I % 2 ? -34.f : 34.f); }
		auto* Beam = Entry.Arcs[I].Get();
		const float A = FMath::Clamp(Tail - I, 0.f, 1.f);
		const float B = FMath::Clamp(Head - I, 0.f, 1.f);
		if (B > A)
		{
			const FVector From = FMath::Lerp(Last, Next, A);
			const FVector To = FMath::Lerp(Last, Next, B);
			const float Width = 12.f * (1.f - A);
			if (!Beam)
			{
				Beam = MakeBeam(From, To, Width, FLinearColor(.54f, .06f, 1.f));
				Entry.Arcs[I] = Beam;
			}
			else
			{
				Beam->SetWorldLocationAndRotation((From + To) * .5, (To - From).Rotation());
				Beam->SetWorldScale3D(FVector(FVector::Dist(From, To) + Width, Width, Width) / 100.);
			}
		}
		else if (Beam && A >= 1.f) { Beam->DestroyComponent(); Entry.Arcs[I].Reset(); }
		Last = Next;
	}
}

void URLRallyFocusComponent::ClearArcs(FStunnedEnemy& Entry)
{
	for (const auto& Weak : Entry.Arcs)
	{
		if (auto* Arc = Weak.Get()) { Arc->DestroyComponent(); }
	}
	Entry.Arcs.Reset();
}

void URLRallyFocusComponent::UpdateEscorts(float Age)
{
	const float Progress = FMath::InterpEaseOut(0.f, 1.f, FMath::Min(Age / 0.18f, 1.f), 2.f);
	const float Charge = bVolley ? 1.f : FMath::Clamp(Age / (bTransferring ? TransferCharge : 1.25f), 0.f, 1.f);
	const FVector Target = bVolley ? VolleyTarget : GetOwner()->GetActorLocation();
	for (auto& Entry : Stunned)
	{
		auto* Enemy = Entry.Resolve();
		if (!Enemy)
		{
			ClearArcs(Entry);
			if (auto* Halo = Entry.Halo.Get()) { Halo->DestroyComponent(); Entry.Halo.Reset(); }
			if (auto* Sight = Entry.Sight.Get()) { Sight->DestroyComponent(); Entry.Sight.Reset(); }
			continue;
		}
		if (FadeStart < 0. && Progress > PushProgress)
		{
			Enemy->AddActorWorldOffset(Entry.Push * (Progress - PushProgress), true);
		}
		const FVector Aim = (Target - Enemy->GetActorLocation()).GetSafeNormal2D();
		if (!Aim.IsNearlyZero()) { Enemy->SetActorRotation(Aim.Rotation()); }
		float Flash = 0.f;
		if (bTransferring)
		{
			UpdateTransfer(Entry, *Enemy, Age);
			if (!Entry.bArrived) { continue; }
			Flash = 1.f - FMath::SmoothStep(0.f, .2f, Age - Entry.Arrival);
		}
		const FLinearColor Glow = bWon ? FLinearColor(0.45f, 0.08f, 1.f) :
			FMath::Lerp(FLinearColor(0.58f, 0.055f, 1.f), FLinearColor(1.f, 0.012f, 0.003f), Charge);
		if (Enemy->IsShieldEmitterActive())
		{
			Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(bTransferring ?
				FMath::Clamp((Age - Entry.Arrival) / (TransferCharge - Entry.Arrival), 0.f, 1.f) : (bWon ? 0.f : Charge));
		}
		if (auto* Halo = Entry.Halo.Get())
		{
			Halo->SetWorldLocationAndRotation(Enemy->GetActorLocation() + FVector(0, 0, Enemy->GetSimpleCollisionHalfHeight() + 20.),
				FRotator(22.f, Age * 250.f, 0.f));
			Halo->SetVectorParameterValueOnMaterials(TEXT("ProjectileColor"), FVector(Glow.R, Glow.G, Glow.B));
			if (bTransferring) { Halo->SetWorldScale3D(FVector(.96f + .6f * Flash, .96f + .6f * Flash, .01f)); }
			Halo->SetScalarParameterValueOnMaterials(TEXT("EmissiveIntensity"), 5.f + 10.f * Flash + 2.f * FMath::Sin(Age * 22.f));
		}
	}
	PushProgress = Progress;
}

void URLRallyFocusComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	SetKick(0.f);
	ClearLighting();
	for (auto& Entry : Stunned)
	{
		ClearArcs(Entry);
		if (auto* Halo = Entry.Halo.Get()) { Halo->DestroyComponent(); }
		if (auto* Sight = Entry.Sight.Get()) { Sight->DestroyComponent(); }
		if (auto* Enemy = Entry.Resolve(); Enemy && Reason == EEndPlayReason::Destroyed)
		{
			Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(0.f);
			Enemy->FindComponentByClass<URLEnemyMovementComponent>()->SetFacingLocked(false);
			// A slow frame can skip the last arrival.
			if (bTransferring && !Entry.bArrived) { Enemy->FindComponentByClass<URLEnemyAttackComponent>()->ShowOvercharge(); }
			// A promoted escort now owns its own movement and firing locks.
			if (Enemy->FindComponentByClass<URLChamberPracticeComponent>()) { continue; }
			Enemy->SetTutorialMovementLocked(false);
			Enemy->SetTutorialCombatControlled(false);
		}
	}
	Super::EndPlay(Reason);
}
