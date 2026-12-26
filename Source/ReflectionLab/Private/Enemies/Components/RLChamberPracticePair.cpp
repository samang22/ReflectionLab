#include "Enemies/Components/RLChamberPracticeComponent.h"

#include "Combat/RLProjectile.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Components/RLHealthComponent.h"

bool URLChamberPracticeComponent::StartCrossReturn(ARLEnemyCharacter& Receiver, ARLEnemyCharacter& Source,
	bool bAdvanced, UMaterialInterface* ChargeMaterial, TConstArrayView<ARLEnemyCharacter*> Squad)
{
	if (&Receiver == &Source) { return false; }
	for (auto* Unit : {&Receiver, &Source})
	{
		if (!Unit->IsPoolActive() || !Unit->AttackComponent->GetProjectileClass() ||
			Unit->FindComponentByClass<URLChamberPracticeComponent>()) { return false; }
	}
	const double Now = Source.GetWorld()->GetTimeSeconds();
	auto* Gun = Attach(Source, ERole::CrossSource);
	auto* Runner = Attach(Receiver, ERole::CrossReceiver);
	for (auto* Member : {Gun, Runner})
	{
		auto& Unit = Member == Gun ? Source : Receiver;
		auto& Other = Member == Gun ? Receiver : Source;
		Member->Marker->SetAbsolute(true, true, true);
		Member->Marker->SetWorldSize(88.f);
		Member->Marker->SetWorldLocation(Unit.GetActorLocation() + FVector(0, 0, 112));
		Member->Partner = &Other;
		Member->PartnerSerial = Other.GetPoolActivationSerial();
		Member->bAdvancedPair = bAdvanced;
		Member->OriginalMaxHealth = Unit.HealthComponent->GetMaxHealth();
		Unit.HealthComponent->InitializeHealth(bAdvanced ? 12.f : 8.f);
		Unit.SetTutorialCombatControlled(true);
		Unit.AttackComponent->EnableBatCounter();
		Member->ResetPairShield();
		Member->NextActionTime = Now + (Member == Gun ? .85 : 1.6);
		Member->SetComponentTickEnabled(true);
	}
	Gun->NextCombo = Now + 3.2;
	for (int32 Index = 2; Index < Squad.Num(); ++Index)
	{
		if (auto* Escort = Squad[Index]) { Gun->Escorts.Add({Escort, Escort->GetPoolActivationSerial()}); }
	}
	if (ChargeMaterial)
	{
		Runner->ChargeLine = NewObject<UDecalComponent>(&Receiver);
		Runner->ChargeLine->SetVisibility(false);
		Runner->ChargeLine->RegisterComponent();
		auto* Charge = NewObject<URLBossChargeComponent>(&Receiver);
		Runner->PairCharge = Charge;
		auto* Settings = NewObject<URLBossChargeDataAsset>(Charge);
		Settings->DecalMaterial = ChargeMaterial;
		Settings->Speed = 2050.f;
		Settings->BrakingDuration = .1f;
		Settings->RecoveryDuration = .55f;
		Charge->Settings = Settings;
		Charge->bGuardCharge = true;
		Charge->RegisterComponent();
		Charge->InitializeShieldCharge(Runner->ChargeLine);
	}
	return true;
}

URLChamberPracticeComponent* URLChamberPracticeComponent::GetPartner() const
{
	auto* Unit = Partner.Get();
	if (!Unit || !Unit->IsPoolActive() || Unit->GetPoolActivationSerial() != PartnerSerial) { return nullptr; }
	auto* Other = Unit->FindComponentByClass<URLChamberPracticeComponent>();
	return Other && Other->Partner.Get() == GetOwner() ? Other : nullptr;
}

bool URLChamberPracticeComponent::CanProvokePair() const
{
	return Role != ERole::Rally && bBarrierLocked && GetPartner() &&
		!CastChecked<ARLEnemyCharacter>(GetOwner())->IsSpawning() && (!PairCharge || !PairCharge->IsActive());
}

void URLChamberPracticeComponent::SetPairColor(FLinearColor Color)
{
	CastChecked<ARLEnemyCharacter>(GetOwner())->ShieldComponent->SetPersonalColor(Color);
	UpdateMarker(GetProjectileIcon(), Color);
}

void URLChamberPracticeComponent::ResetPairShield()
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	RecoverAt = StaggerUntil = 0.;
	ShieldHits = bAdvancedPair ? 2 : 1;
	bBarrierLocked = true;
	FLinearColor Color;
	GetProjectileTint(Color);
	SetPairColor(Color);
	Enemy->EnemyMovementComponent->SetFacingLocked(false);
	Enemy->SetShieldEmitter(true);
}

void URLChamberPracticeComponent::BreakLinkShield(const FVector& Direction)
{
	auto* Other = GetPartner();
	if (!Other) { return; }
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (PairCharge) { PairCharge->Cancel(); }
	PauseEscorts(false);
	Other->PauseEscorts(false);
	Enemy->AttackComponent->StopFiring();
	Enemy->GetCharacterMovement()->StopMovementImmediately();
	const double Now = GetWorld()->GetTimeSeconds();
	NextActionTime = Now + .65;
	VolleyLeft = 0;
	if (--ShieldHits > 0)
	{
		Enemy->ShieldComponent->SetRallyCharge(.5f);
		UpdateMarker(FText::FromString(TEXT("1")), FLinearColor::White);
		return;
	}
	bBarrierLocked = false;
	Enemy->ShieldComponent->BreakBarrier(Direction);
	UpdateMarker(GetProjectileIcon(), FLinearColor::White);
	RecoverAt = Now + (bAdvancedPair ? 4. : 5.);
	if (!Other->bBarrierLocked)
	{
		BeginPairStagger(Now + 3.);
		Other->BeginPairStagger(Now + 3.);
	}
}

void URLChamberPracticeComponent::BeginPairStagger(double Until)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	StaggerUntil = RecoverAt = Until;
	NextActionTime = Until + .6;
	NextCombo = Until + 2.;
	VolleyLeft = 0;
	if (PairCharge) { PairCharge->Cancel(); }
	Enemy->AttackComponent->StopFiring();
	Enemy->GetCharacterMovement()->StopMovementImmediately();
	Enemy->EnemyMovementComponent->SetFacingLocked(true);
	UpdateMarker(FText::FromString(TEXT("***")), FLinearColor(1.f,.8f,.03f));
}

void URLChamberPracticeComponent::Enrage()
{
	if (bEnraged) { return; }
	PauseEscorts(false);
	Partner.Reset();
	bEnraged = true;
	bBarrierLocked = false;
	StaggerUntil = RecoverAt = 0.;
	VolleyLeft = 0;
	if (Link) { Link->SetVisibility(false); Pulse->SetVisibility(false); }
	if (PairCharge) { PairCharge->Cancel(); }
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Enemy->EnemyMovementComponent->SetFacingLocked(false);
	Enemy->AttackComponent->StopFiring();
	Enemy->ShieldComponent->BreakBarrier(FVector::UpVector);
	UpdateMarker(FText::FromString(TEXT("!!")), FLinearColor::Red);
	Marker->SetWorldSize(110.f);
	NextActionTime = NextDash = NextCombo = GetWorld()->GetTimeSeconds() + .65;
}

void URLChamberPracticeComponent::PauseEscorts(bool bPause)
{
	if (Role != ERole::CrossSource || bEscortsPaused == bPause) { return; }
	bEscortsPaused = bPause;
	for (const auto& Entry : Escorts)
	{
		auto* Enemy = Entry.Enemy.Get();
		if (Enemy && Enemy->IsPoolActive() && Enemy->GetPoolActivationSerial() == Entry.Serial)
		{
			Enemy->AttackComponent->SetExperimentAttackAllowed(!bPause);
		}
	}
}

void URLChamberPracticeComponent::CleanupPair()
{
	PauseEscorts(false);
	if (IsValid(PairCharge)) { PairCharge->Cancel(); PairCharge->DestroyComponent(); }
	if (IsValid(ChargeLine)) { ChargeLine->DestroyComponent(); }
	if (IsValid(Link)) { Link->DestroyComponent(); }
	if (IsValid(Pulse)) { Pulse->DestroyComponent(); }
}

void URLChamberPracticeComponent::UpdateLink(const ARLEnemyCharacter& Other, double Now)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Link)
	{
		UStaticMesh* Mesh = Enemy->ShieldVisual->GetStaticMesh();
		if (!Mesh || !Enemy->DeathEffectShardMaterial) { return; }
		LinkMaterial = UMaterialInstanceDynamic::Create(Enemy->DeathEffectShardMaterial, this);
		auto MakeSegment = [&]()
		{
			auto* Part = NewObject<UStaticMeshComponent>(Enemy);
			Part->SetStaticMesh(Mesh);
			Part->SetMaterial(0, LinkMaterial);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetGenerateOverlapEvents(false);
			Part->SetCanEverAffectNavigation(false);
			Part->SetCastShadow(false);
			Part->RegisterComponent();
			return Part;
		};
		Link = MakeSegment();
		Pulse = MakeSegment();
	}
	const bool bCharging = bBarrierLocked != Other.IsShieldEmitterActive();
	Link->SetVisibility(StaggerUntil == 0.);
	Pulse->SetVisibility(bCharging && StaggerUntil == 0.);
	if (StaggerUntil > 0.) { return; }
	const FVector Lift(0, 0, 42);
	const FVector A = Enemy->GetActorLocation() + Lift;
	const FVector B = Other.GetActorLocation() + Lift;
	const FVector Size = Link->GetStaticMesh()->GetBounds().BoxExtent * 2.;
	const double Width = bCharging ? 10. : 6.;
	Link->SetWorldTransform(FTransform((B-A).Rotation(), (A+B)*.5,
		FVector((B-A).Size(), Width, Width) / Size.ComponentMax(FVector::OneVector)));
	const FLinearColor Color = bCharging ? (bBarrierLocked ? FLinearColor(1,.29f,.01f) : FLinearColor(.03f,.82f,1)) :
		FLinearColor(.18f,.48f,1.f);
	LinkMaterial->SetVectorParameterValue(TEXT("ProjectileColor"), Color);
	LinkMaterial->SetScalarParameterValue(TEXT("EmissiveIntensity"), bCharging ? 2.4f : 1.35f);
	if (bCharging)
	{
		const double Progress = FMath::Frac(Now * 1.7);
		Pulse->SetWorldLocation(FMath::Lerp(A, B, bBarrierLocked ? Progress : 1.-Progress));
		Pulse->SetWorldScale3D(FVector(23.) / Size.ComponentMax(FVector::OneVector));
	}
}

void URLChamberPracticeComponent::StartVolley(int32 Count, double Now)
{
	VolleyLeft = Count;
	NextActionTime = Now;
}

void URLChamberPracticeComponent::UpdatePair(ARLEnemyCharacter& Enemy, APawn& Player, float Dt, double Now)
{
	auto* Other = GetPartner();
	if (!Other && !bEnraged) { Enrage(); }
	// Camera-space offset keeps the glyph above the barrier when the actor turns.
	Marker->SetWorldLocation(Enemy.GetActorLocation() + FVector(0, 0, 68.) + Marker->GetUpVector() * 108.);
	const bool bGun = Role == ERole::CrossSource;
	if (Other && bGun)
	{
		UpdateLink(*Partner.Get(), Now);
		if (bEscortsPaused && (!Other->PairCharge || !Other->PairCharge->IsActive())) { PauseEscorts(false); }
	}
	if (RecoverAt > 0. && Now >= RecoverAt) { ResetPairShield(); }
	if (StaggerUntil > 0. || (PairCharge && PairCharge->IsActive()) || Dt <= 0.f) { return; }
	auto* Attack = Enemy.AttackComponent.Get();
	if (Attack->IsBatCounterPending())
	{
		VolleyLeft = 0;
		NextActionTime = Now + .8;
		return;
	}

	const FVector Start = Enemy.GetActorLocation();
	const FVector Aim = Player.GetActorLocation() - Start;
	const double Distance = Aim.Size2D();
	const FVector Forward = Aim.GetSafeNormal2D();
	const double Rate = bEnraged ? 1.3 : 1.;
	const bool bSupplying = Other && bBarrierLocked && !Other->bBarrierLocked;
	const double Interval = bEnraged ? .65 : (bSupplying ? 1.65 : 1.);
	// Move into a firing lane and leave room for a return, even for the pursuer.
	const double Gap = Distance - (bGun ? 850. : 400.);
	const double Speed = (bGun ? 210. : 315.) * Rate;
	FVector Velocity = Forward * FMath::Clamp(Gap * 2., -Speed, Speed);
	if (bGun && Distance < 1150.)
	{
		Velocity += FVector::CrossProduct(FVector::UpVector, Forward) * (155. * Rate * FMath::Sin(Now * 1.35));
	}
	if (!VolleyLeft && !bEscortsPaused) { Enemy.AddActorWorldOffset(Velocity * Dt, true); }
	Enemy.GetCharacterMovement()->Velocity = (Enemy.GetActorLocation() - Start) / Dt;
	if (!Enemy.IsPoolActive()) { return; }

	if (bGun && Other && bBarrierLocked && Other->bBarrierLocked && Other->PairCharge &&
		Now >= NextCombo && !VolleyLeft && !Attack->IsBatCounterPending())
	{
		auto* Runner = Partner.Get();
		const double ReturnDistance = FVector::Dist2D(Runner->GetActorLocation(), Player.GetActorLocation());
		if (!Runner->IsSpawning() && !Runner->AttackComponent->IsBatCounterPending() &&
			Distance < 1450. && ReturnDistance < 1250. && ReturnDistance > 210.)
		{
			auto* Settings = Other->PairCharge->Settings.Get();
			Settings->Distance = ReturnDistance + 260.;
			Settings->PreparationDuration = .65f + float(Distance + ReturnDistance) / 1050.f;
			if (Other->PairCharge->StartShieldCharge())
			{
				PauseEscorts(true);
				NextCombo = Now + Settings->PreparationDuration + 4.;
				Other->NextActionTime = Now + Settings->PreparationDuration + 1.5;
				StartVolley(3, Now);
			}
		}
	}
	if (bEnraged && PairCharge && Now >= NextDash && Distance > 180.)
	{
		// A short second wind-up follows the first dash. Give the player a longer gap after both.
		const bool bFollowUp = Now < NextCombo;
		PairCharge->Settings->PreparationDuration = bFollowUp ? .5f : .72f;
		PairCharge->Settings->RecoveryDuration = bFollowUp ? .55f : .18f;
		PairCharge->Settings->Distance = FMath::Min(1400., Distance + 210.);
		if (PairCharge->StartShieldCharge())
		{
			if (!bFollowUp) { NextCombo = Now + 4.4; }
			NextDash = bFollowUp ? NextCombo : Now + 1.1;
			NextActionTime = Now + 1.1;
			return;
		}
	}
	if (Now < NextActionTime) { return; }
	if (bGun)
	{
		if (!VolleyLeft) { StartVolley(bEnraged ? 5 : 3, Now); }
		const bool bFan = bEnraged && VolleyLeft == 1;
		Attack->FireControlledShot(1050.f, nullptr, bFan ? 17.f : 0.f);
		NextActionTime = Now + (--VolleyLeft > 0 ? .21 : (bEscortsPaused ? 2.8 : 2.1 * Interval));
	}
	else if (Distance < 780. || bEnraged)
	{
		Attack->FireControlledShot(720.f, nullptr, bEnraged ? 24.f : 18.f);
		NextActionTime = Now + 2.35 * Interval;
	}
}
