#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Framework/RLUserOptions.h"
#include "Framework/RLPlaytest.h"

#include "Camera/CameraComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLExpandingRingAttack.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLCampaignVera.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/RLPlayerCharacter.h"
#include "Sound/SoundBase.h"

namespace
{
	constexpr float FirstVolleyTell = .8f;
	constexpr float SecondVolleyTell = .6f;
}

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

// Collapse at the apparent release, then rebuild before the true launch.
float URLRallyFocusComponent::FeintScale(float Remaining)
{
	const float T = FeintDelay - Remaining;
	if (T < 0.f) { return FMath::Lerp(1.f, 1.55f, FMath::Clamp(1.f + T / .3f, 0.f, 1.f)); }
	if (T < .09f) { return FMath::Lerp(1.55f, .48f, T / .09f); }
	return FMath::Lerp(.48f, 1.f, FMath::Clamp((T - .15f) / (FeintDelay - .15f), 0.f, 1.f));
}

bool URLRallyFocusComponent::HasMissedDodgeBeat(bool bAtDeadline) const
{
	return DodgeBeat == EDodgeBeat::Missed || (bAtDeadline && DodgeBeat == EDodgeBeat::Waiting);
}

float URLRallyFocusComponent::BeginDodgeBeat()
{
	auto* Rival = Opponent.Get();
	if (!Rival || Rival->GetPoolActivationSerial() != OpponentSerial) { return 0.f; }
	auto* Ring = Rival->PrepareScriptedRingAttack();
	if (!Ring) { return 0.f; }
	DodgeRing = Ring;
	DodgeBeat = EDodgeBeat::Waiting;
	Ring->OnRallyContact.BindWeakLambda(this, [this](bool bDodged)
	{
		DodgeBeat = bDodged ? EDodgeBeat::None : EDodgeBeat::Missed;
	});
	PulseAt = GetWorld()->GetTimeSeconds() + .4;
	Ring->ShowWarning(0.f, true);
	// Warning, active sweep, fade and a quiet interval before returning the ball.
	return 1.9f;
}

void URLRallyFocusComponent::CancelDodgeBeat()
{
	if (auto* Ring = DodgeRing.Get(); Ring && Ring->IsPoolActive() && Ring->GetOwner() == Opponent.Get())
	{
		Ring->ReturnToPool();
	}
	DodgeRing.Reset();
}

void URLRallyFocusComponent::StartStunPulse(FVector Center,
	TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Targets, float Duration)
{
	// A second discharge can reach only some of the first pulse's escorts. Give
	// their locks to the new pulse so the earlier EndPlay cannot wake them up.
	bStunPulse = true;
	for (auto* Previous : TInlineComponentArray<URLRallyFocusComponent*>(GetOwner()))
	{
		if (Previous == this || !Previous->bStunPulse) { continue; }
		Previous->Stunned.RemoveAllSwap([Targets](const FStunnedEnemy& Entry)
		{
			if (!Entry.Resolve() || !Targets.Contains(Entry.Enemy)) { return false; }
			if (auto* Halo = Entry.Halo.Get()) { Halo->DestroyComponent(); }
			return true;
		});
	}
	Origin = Center;
	StartImpact();
	Stun(Targets);
	ReleaseAfter(Duration);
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
	URLProjectileDefinitionDataAsset* ShotDefinition, bool bFinalDuel)
{
	bDuel = true;
	bFinalRally = bFinalDuel;
	RivalPosition = Rival.GetActorLocation();
	PulseOrigin = GetOwner()->GetActorLocation();
	RippleStart = GetWorld()->GetTimeSeconds();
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
	UpdateFocus(0.f, Started);
	Stun(Escorts);
}

void URLRallyFocusComponent::Transfer(ARLEnemyCharacter& Rival,
	TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Survivors, URLProjectileDefinitionDataAsset* ShotDefinition,
	bool bDischarge)
{
	Started = GetWorld()->GetTimeSeconds();
	Definition = ShotDefinition;
	// Snapshot before the defeated actor returns to the pool.
	Origin = Rival.GetActorLocation();
	bTransferring = true;
	bDischarging = bDischarge;
	Stun(Survivors);
	ReleaseAfter(TransferCharge + (bDischarging ? DischargeStun : 0.f), true);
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
			if (bDischarging)
			{
				Entry.Sight = MakeBeam(Origin, Enemy->GetActorLocation(), 3.f, FLinearColor(.06f, .25f, .55f));
			}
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
		if (!bTransferring)
		{
			Entry.Halo = MakeRing(Head, 48.f, .14f);
			Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(0.f, true);
		}
		Entry.Push = (Enemy->GetActorLocation() - Origin).GetSafeNormal2D() * 150.f;
		Enemy->FindComponentByClass<URLEnemyMovementComponent>()->SetFacingLocked(true);
	}
}

void URLRallyFocusComponent::ParryBeat(int32 Count)
{
	Beat = Count;
	if (Count < 2 || FadeStart >= 0.) { return; }
	if (Count >= 5)
	{
		PulseOrigin = GetOwner()->GetActorLocation();
		RippleStart = GetWorld()->GetTimeSeconds();
	}
	if (const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>(); Mode && Mode->RallyPulseSound)
	{
		UGameplayStatics::PlaySound2D(this, Mode->RallyPulseSound, .24f, .78f + .045f * FMath::Min(Count, 8));
	}
}

void URLRallyFocusComponent::UpdateFocus(float Age, double Now)
{
	if (!bDuel) { return; }
	auto* Rival = Opponent.Get();
	const bool bLive = Rival && Rival->IsPoolActive() && Rival->GetPoolActivationSerial() == OpponentSerial;
	if (!bLive && FadeStart < 0.) { ReleaseAfter(.25f); }
	if (!Overlay) { return; }
	const float SinceEnd = FadeStart >= 0. ? Now - FadeStart : 0.f;
	const float Duration = bWon ? .4f : .16f;
	if (SinceEnd >= Duration) { ClearFocus(); return; }
	const float Fade = 1.f - FMath::SmoothStep(0.f, Duration, SinceEnd);
	const FVector Hero = GetOwner()->GetActorLocation();
	if (bLive) { RivalPosition = Rival->GetActorLocation(); }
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
	// M_RallyFocus uses the third channel for pulse age, subject radius and line strength.
	auto Front = Project(PulseOrigin, 0.f);
	Front.B = FMath::Min(float(Now - RippleStart) / .32f, 1.f);
	auto Target = Project(RivalPosition, 0.f);
	Target.B = FMath::Clamp((Beat - 2) * .2f, 0.f, 1.f);
	const float Impact = bWon ? 1.f - FMath::SmoothStep(.035f, .08f, float(GetWorld()->GetRealTimeSeconds() - WinTime))
		: -SinceEnd / Duration;
	Overlay->SetVectorParameterValue(TEXT("PulseOrigin"), Front);
	Overlay->SetVectorParameterValue(TEXT("PlayerPool"), Project(Hero, 175.f));
	Overlay->SetVectorParameterValue(TEXT("RivalPool"), Target);
	Overlay->SetVectorParameterValue(TEXT("Timing"), FLinearColor(
		FMath::SmoothStep(0.f, .2f, Age) * Fade * (bFinalRally && Beat >= 7 ? 1.15f : bFinalRally ? 1.f : .92f),
		Impact, float(Width) / ScreenHeight));
}

void URLRallyFocusComponent::ClearFocus()
{
	if (Overlay && Camera.IsValid()) { Camera->RemoveBlendable(Overlay.Get()); }
	Overlay = nullptr;
}

void URLRallyFocusComponent::ReleaseAfter(float Seconds, bool bSuccess)
{
	CancelDodgeBeat();
	if (FadeStart < 0.)
	{
		bWon = bSuccess;
		if (bDuel && bWon)
		{
			WinTime = GetWorld()->GetRealTimeSeconds();
			PulseOrigin = RivalPosition;
			RippleStart = GetWorld()->GetTimeSeconds();
		}
		FadeStart = GetWorld()->GetTimeSeconds();
	}
	ReleaseAt = GetWorld()->GetTimeSeconds() + Seconds;
}

void URLRallyFocusComponent::KickWallImpact(float Strength)
{
	WallKickTime = GetWorld()->GetTimeSeconds();
	WallKickStrength = Strength;
}

void URLRallyFocusComponent::SetKick(float Amount)
{
	Amount *= FRLUserOptions::Get(this).Shake;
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
		// Process a skipped discharge front on a hitch, never on a cancelled/restarted fight.
		if (bDischarging && (!Player || !Player->IsDead())) { UpdateEscorts(Now - Started); }
		if (bVolley && Player && !Player->IsDead() && Now >= ReleaseAt)
		{
			const int32 Half = (VolleyShooters + 1) / 2;
			FireVolley(bSecondVolley ? Half : 0, bSecondVolley ? VolleyShooters : Half);
			// Commit to the escape position once, when the first group fires.
			if (!bSecondVolley && VolleyShooters > 1 && AimVolley(Half, VolleyShooters, SecondVolleyTell))
			{
				bSecondVolley = true;
				ReleaseAt = Now + SecondVolleyTell;
				return;
			}
		}
		DestroyComponent();
		return;
	}
	if (auto* Ring = DodgeRing.Get())
	{
		if (!Ring->IsPoolActive() || Ring->GetOwner() != Opponent.Get()) { DodgeRing.Reset(); }
		else if (!Opponent.IsValid() || !Opponent->IsPoolActive() || Opponent->GetPoolActivationSerial() != OpponentSerial)
		{
			CancelDodgeBeat();
		}
		else if (PulseAt > 0.)
		{
			if (Now < PulseAt) { Ring->ShowWarning(1.f - float(PulseAt - Now) / .4f, true); }
			else
			{
				PulseAt = 0.;
				const float Distance = FVector::Dist2D(Ring->GetActorLocation(), GetOwner()->GetActorLocation());
				if (!Ring->StartRallyPulse(Distance)) { CancelDodgeBeat(); }
			}
		}
	}
	const float Age = Now - Started;
	const float WallAge = Now - WallKickTime;
	const float KickAge = WallAge < Age ? WallAge : Age;
	const float Amplitude = WallAge < Age ? 10.f * WallKickStrength : 8.f;
	SetKick(KickAge < 0.18f ? Amplitude * FMath::Sin(KickAge * 70.f) * (1.f - KickAge / 0.18f) : 0.f);
	UpdateFocus(Age, Now);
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
	ReleaseAfter(FirstVolleyTell);
	// Split along the duel axis, even when the whole formation is on one side.
	const FVector Right = FVector::CrossProduct(FVector::UpVector, (Opponent->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D());
	Stunned.Sort([Right](const FStunnedEnemy& A, const FStunnedEnemy& B)
	{
		const auto* L = A.Resolve();
		const auto* R = B.Resolve();
		return L && (!R || L->GetActorLocation().Dot(Right) < R->GetActorLocation().Dot(Right));
	});
	// Resolve() sorts expired pool activations to the back. Keep them for visual cleanup.
	while (VolleyShooters < Stunned.Num() && Stunned[VolleyShooters].Resolve()) { ++VolleyShooters; }
	bVolley = AimVolley(0, (VolleyShooters + 1) / 2, FirstVolleyTell);
	return bVolley ? FirstVolleyTell + (VolleyShooters > 1 ? SecondVolleyTell : 0.) : 0.;
}

bool URLRallyFocusComponent::AimVolley(int32 First, int32 End, float Warning)
{
	if (!Opponent.IsValid() || !Opponent->IsPoolActive() || Opponent->GetPoolActivationSerial() != OpponentSerial) { return false; }
	VolleyTarget = GetOwner()->GetActorLocation();
	bool bAimed = false;
	for (int32 Index = First; Index < End; ++Index)
	{
		auto& Entry = Stunned[Index];
		auto* Enemy = Entry.Resolve();
		if (!Enemy || Enemy->IsSpawning()) { continue; }
		const FVector From = Enemy->GetActorLocation();
		const FVector Ray = (VolleyTarget - From).GetSafeNormal2D();
		if (Ray.IsNearlyZero()) { continue; }
		bAimed = true;
		Entry.bVolleyArmed = true;
		Enemy->FindComponentByClass<URLEnemyAttackComponent>()->PrepareShot(Warning);
		Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(1.f);
		Enemy->SetActorRotation(Ray.Rotation());
		const float Length = FVector::Dist2D(From, VolleyTarget) + 220.f;
		Entry.Sight = MakeBeam(From, From + Ray * Length, 5.f, FLinearColor(1.f, 0.015f, 0.004f));
	}
	return bAimed;
}

void URLRallyFocusComponent::FireVolley(int32 First, int32 End)
{
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool || !Definition.IsValid() || !Opponent.IsValid() || !Opponent->IsPoolActive() ||
		Opponent->GetPoolActivationSerial() != OpponentSerial) { return; }
	for (int32 Index = First; Index < End; ++Index)
	{
		auto& Entry = Stunned[Index];
		if (!Entry.bVolleyArmed) { continue; }
		Entry.bVolleyArmed = false;
		if (auto* Sight = Entry.Sight.Get()) { Sight->DestroyComponent(); Entry.Sight.Reset(); }
		auto* Enemy = Entry.Resolve();
		if (!Enemy || Enemy->IsSpawning()) { continue; }
		Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(0.f);
		auto* Attack = Enemy->FindComponentByClass<URLEnemyAttackComponent>();
		if (!Attack || !Attack->GetProjectileClass()) { continue; }
		const FVector Ray = (VolleyTarget - Enemy->GetActorLocation()).GetSafeNormal2D();
		if (Ray.IsNearlyZero()) { continue; }
		const FVector From = Enemy->GetActorLocation() + Ray * (Enemy->GetSimpleCollisionRadius() + 28.f);
		if (auto* Shot = Pool->AcquireProjectile(Attack->GetProjectileClass(), FTransform(Ray.Rotation(), From), Enemy, Enemy))
		{
			Shot->InitializeFromDefinition(Definition.Get(), nullptr, false);
			Shot->SetProjectileSpeed(Shot->GetBaseSpeed() * 3.f, Ray);
			FRLPlaytest::Event(this, bSecondVolley ? TEXT("rally_retarget_shot") : TEXT("rally_volley_shot"));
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
		if (bDischarging)
		{
			if (auto* Link = Entry.Sight.Get()) { Link->DestroyComponent(); Entry.Sight.Reset(); }
			Enemy.TryAbsorbReflectedProjectile((End - Origin).GetSafeNormal2D());
		}
		else
		{
			if (!bTransferAnnounced)
			{
				bTransferAnnounced = true;
				URLCampaignVera::Cue(this, TEXT("R03Transfer"));
			}
			Enemy.FindComponentByClass<URLEnemyAttackComponent>()->ShowOvercharge();
		}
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
				Beam = MakeBeam(From, To, Width, FLinearColor(.54f, .09f, 1.f));
				Entry.Arcs[I] = Beam;
			}
			else
			{
				Beam->SetWorldLocationAndRotation((From + To) * .5, (To - From).Rotation());
				Beam->SetWorldScale3D(FVector(FVector::Dist(From, To) + Width, Width, Width) / 100.);
			}
			if (Beam)
			{
				// Follow the moving tip; fade each segment as the tail passes it.
				const float Tip = 1.f - FMath::SmoothStep(0.f, 1.5f, Head - I - B);
				Beam->SetScalarParameterValueOnMaterials(TEXT("EmissiveIntensity"), (12.f + 20.f * Tip) * (1.f - A));
				Beam->SetScalarParameterValueOnMaterials(TEXT("FadeOpacity"), 1.f - A);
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
			if (bDischarging && Age >= Entry.Arrival + DischargeStun)
			{
				if (auto* Halo = Entry.Halo.Get()) { Halo->DestroyComponent(); Entry.Halo.Reset(); }
				ReleaseEscort(Entry, *Enemy);
				continue;
			}
			Flash = 1.f - FMath::SmoothStep(0.f, .2f, Age - Entry.Arrival);
		}
		const FLinearColor Glow = bDischarging ? FLinearColor(.08f, .7f, 1.f) :
			bTransferring ? FLinearColor(.45f, .08f, 1.f) :
			(bVolley ? FLinearColor(1.f, .012f, .003f) : FLinearColor(.05f, .55f, 1.f));
		if (auto* Halo = Entry.Halo.Get())
		{
			Halo->SetWorldLocationAndRotation(Enemy->GetActorLocation() + FVector(0, 0, Enemy->GetSimpleCollisionHalfHeight() + 20.),
				FRotator(22.f, Age * 250.f, 0.f));
			Halo->SetVectorParameterValueOnMaterials(TEXT("ProjectileColor"), FVector(Glow.R, Glow.G, Glow.B));
			if (bTransferring) { Halo->SetWorldScale3D(FVector(.96f + .6f * Flash, .96f + .6f * Flash, .01f)); }
			const float Intensity = bTransferring ? 8.f + 24.f * Flash * FRLUserOptions::Get(this).Flash : (bVolley ? 5.f : 1.5f);
			Halo->SetScalarParameterValueOnMaterials(TEXT("EmissiveIntensity"), Intensity);
		}
	}
	PushProgress = Progress;
}

void URLRallyFocusComponent::ReleaseEscort(FStunnedEnemy& Entry, ARLEnemyCharacter& Enemy)
{
	Entry.Enemy.Reset();
	Enemy.FindComponentByClass<URLEnemyShieldComponent>()->SetRallyCharge(0.f);
	Enemy.FindComponentByClass<URLEnemyMovementComponent>()->SetFacingLocked(false);
	// A slow frame can skip the last arrival.
	if (bTransferring && !bDischarging && !Entry.bArrived) { Enemy.FindComponentByClass<URLEnemyAttackComponent>()->ShowOvercharge(); }
	// A promoted escort now owns its own movement and firing locks.
	if (Enemy.FindComponentByClass<URLChamberPracticeComponent>()) { return; }
	Enemy.SetTutorialMovementLocked(false);
	Enemy.SetTutorialCombatControlled(false);
}

void URLRallyFocusComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CancelDodgeBeat();
	SetKick(0.f);
	ClearFocus();
	for (auto& Entry : Stunned)
	{
		ClearArcs(Entry);
		if (auto* Halo = Entry.Halo.Get()) { Halo->DestroyComponent(); }
		if (auto* Sight = Entry.Sight.Get()) { Sight->DestroyComponent(); }
		if (auto* Enemy = Entry.Resolve(); Enemy && Reason == EEndPlayReason::Destroyed)
		{
			ReleaseEscort(Entry, *Enemy);
		}
	}
	Super::EndPlay(Reason);
}
