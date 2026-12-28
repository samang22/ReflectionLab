#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLExplosionVisual.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyFeedbackComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLRallyFocusComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Framework/RLPlaytest.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Components/RLHealthComponent.h"

namespace
{
	constexpr double VolleyRetreatLimit = 140.;
	constexpr double ReloadSeconds = 1.35;
}

bool URLChamberPracticeComponent::StartCrossReturn(ARLEnemyCharacter& Receiver, ARLEnemyCharacter& Source,
	bool bAdvanced, UMaterialInterface* ChargeMaterial, TConstArrayView<ARLEnemyCharacter*> Squad, ECrossGroup Group)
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
		Member->CrossGroup = Group;
		Member->bAdvancedPair = bAdvanced;
		Member->bCanProtect = bAdvanced && Group != ECrossGroup::RelayOpening &&
			Group != ECrossGroup::Synchronized && !(Group == ECrossGroup::Asymmetric && Member == Gun);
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
	if (bAdvanced)
	{
		Gun->JointAttack = Group == ECrossGroup::RelayOpening ? EJointAttack::Flank : EJointAttack::Barrage;
		Gun->NextCombo = Now + .55;
	}
	if (Group == ECrossGroup::RelayReserve)
	{
		Gun->JointAttack = EJointAttack::Reserve;
		Gun->JointPhase = EJointPhase::Deploying;
		Gun->PauseEscorts(true);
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
		Charge->ChargePartner = &Source;
		Charge->OnPartnerImpact.BindUObject(Runner, &URLChamberPracticeComponent::OnPartnerImpact);
		Charge->RegisterComponent();
		Charge->InitializeTwinCharge(Runner->ChargeLine, Receiver.ShieldVisual->GetStaticMesh(), Receiver.DeathEffectShardMaterial);
		Receiver.TrialKit->SetCharge(Charge);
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
	const auto* Other = GetPartner();
	return Role != ERole::Rally && bBarrierLocked && Other && ProtectAt == 0. &&
		JointPhase == EJointPhase::None && Other->JointPhase == EJointPhase::None &&
		GetWorld()->GetTimeSeconds() >= InterruptedUntil &&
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
	if (auto* Other = GetPartner()) { Other->CancelProtection(); }
	ExposedAt = 0.;
	RecoverAt = StaggerUntil = InterruptedUntil = BackflowUntil = 0.;
	const bool bSupport = CrossGroup == ECrossGroup::Asymmetric && Role == ERole::CrossReceiver;
	ShieldHits = bAdvancedPair && !bSupport ? 2 : 1;
	bBarrierLocked = true;
	FLinearColor Color;
	GetProjectileTint(Color);
	SetPairColor(Color);
	Enemy->EnemyMovementComponent->SetFacingLocked(false);
	Enemy->SetShieldEmitter(true);
}

void URLChamberPracticeComponent::OnPartnerImpact()
{
	auto* Gun = GetPartner();
	if (!Gun) { return; }
	const FVector Impact = (Partner->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D();
	BreakLinkShield(-Impact, 1.1f);
	Gun->BreakLinkShield(Impact, 1.1f);
}

void URLChamberPracticeComponent::OnExposedBatHit()
{
	if (Role == ERole::Rally || bBarrierLocked || StaggerUntil > 0.) { return; }
	// A surviving member can still be interrupted even after the link is gone.
	InterruptPairAttack(PairHitStun);
	if (RecoverAt <= 0.) { return; }
	auto* Other = GetPartner();
	if (!Other || !Other->bBarrierLocked) { return; }
	auto* Gun = Role == ERole::CrossSource ? this : Other;
	Gun->BackflowUntil = GetWorld()->GetTimeSeconds() + .24;
	Gun->bBackflowFromGun = Gun == this;
	Other->BreakLinkShield((Partner->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D());
}

void URLChamberPracticeComponent::InterruptPairAttack(float StunSeconds)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	CancelProtection();
	bDashFanPending = false;
	if (PairCharge) { PairCharge->Cancel(); }
	Enemy->AttackComponent->StopFiring();
	Enemy->GetCharacterMovement()->StopMovementImmediately();
	const double Now = GetWorld()->GetTimeSeconds();
	InterruptedUntil = FMath::Max(InterruptedUntil, Now + StunSeconds);
	NextActionTime = FMath::Max(NextActionTime, InterruptedUntil + .2);
	VolleyLeft = 0;
}

void URLChamberPracticeComponent::BreakLinkShield(const FVector& Direction, float StunSeconds)
{
	auto* Other = GetPartner();
	if (!Other || StaggerUntil > 0.) { return; }
	auto* Gun = Role == ERole::CrossSource ? this : Other;
	const bool bGunnerCommitted = Gun != this && CrossGroup != ECrossGroup::Synchronized && ShieldHits > 1 &&
		(Gun->JointPhase == EJointPhase::WingAim ||
		 (Gun->JointAttack == EJointAttack::Barrage &&
		  (Gun->JointPhase == EJointPhase::FollowUp || Gun->JointPhase == EJointPhase::Burst)));
	if (Gun->JointPhase != EJointPhase::None && !bGunnerCommitted)
	{
		Gun->EndJointAttack(Gun == this ? *Other : *this, GetWorld()->GetTimeSeconds());
	}
	else if (Gun->bAdvancedPair && Gun->NextCombo <= GetWorld()->GetTimeSeconds() + .55)
	{
		// Don't start a wind-up on the same beat as an interrupt.
		Gun->NextCombo = GetWorld()->GetTimeSeconds() + 1.6;
	}
	InterruptPairAttack(StunSeconds);
	if (PairCharge && !bGunnerCommitted) { Other->PauseEscorts(false); }
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Enemy->FeedbackComponent->PlayHitSound();
	if (!bBarrierLocked) { return; }
	if (--ShieldHits > 0)
	{
		Enemy->ShieldComponent->SetRallyCharge(.5f);
		UpdateMarker(FText::FromString(TEXT("1")), FLinearColor::White);
		return;
	}
	bBarrierLocked = false;
	Enemy->ShieldComponent->BreakBarrier(Direction);
	UpdateMarker(GetProjectileIcon(), FLinearColor::White);
	const double Now = GetWorld()->GetTimeSeconds();
	ExposedAt = Now;
	RecoverAt = Now + (bAdvancedPair ? 4. : 5.);
	if (CrossGroup == ECrossGroup::Asymmetric && Gun != this && Gun->bBarrierLocked)
	{
		// An orange return cuts the power feed instead of ordering a protection volley.
		Gun->BackflowUntil = Now + .24;
		Gun->bBackflowFromGun = false;
		Gun->InterruptPairAttack(1.2f);
		FRLPlaytest::Event(this, TEXT("twin_supply_cut"));
	}
	if (!Other->bBarrierLocked)
	{
		const bool bQuickBreak = Now - Other->ExposedAt <= 1.5;
		BeginPairStagger(Now + 3.);
		Other->BeginPairStagger(Now + 3.);
		if (bQuickBreak) { (Role == ERole::CrossSource ? this : Other)->DischargePair(EDischarge::QuickBreak); }
	}
	else if (Other->bCanProtect)
	{
		Other->QueueProtection(Now);
	}
}

void URLChamberPracticeComponent::QueueProtection(double Now)
{
	// Replace any cooperative wind-up. Only the edge into single exposure can arm this.
	InterruptPairAttack(0.f);
	const bool bGun = Role == ERole::CrossSource;
	auto* Gun = bGun ? this : GetPartner();
	Gun->PauseEscorts(true);
	if (bGun)
	{
		ProtectAt = FMath::Max(Now, InterruptedUntil) + .85;
		CastChecked<ARLEnemyCharacter>(GetOwner())->AttackComponent->PrepareShot(ProtectAt - Now);
	}
	else if (PairCharge && PairCharge->StartTwinCharge())
	{
		ProtectAt = Now + PairCharge->GetWarningDuration();
	}
	else
	{
		Gun->PauseEscorts(false);
		return;
	}
	UpdateMarker(FText::FromString(bGun ? TEXT("+ !") : TEXT("X !")), FLinearColor(1.f, .68f, .06f));
}

void URLChamberPracticeComponent::CancelProtection()
{
	if (ProtectAt == 0.) { return; }
	CastChecked<ARLEnemyCharacter>(GetOwner())->AttackComponent->CancelShotPose();
	ProtectAt = 0.;
	ProtectionShots = 0;
	if (PairCharge) { PairCharge->Cancel(); }
	auto* Gun = Role == ERole::CrossSource ? this : GetPartner();
	if (Gun) { Gun->PauseEscorts(false); }
	NextActionTime = GetWorld()->GetTimeSeconds() + .85;
	RestorePairMarker();
}

void URLChamberPracticeComponent::RestorePairMarker()
{
	FLinearColor Tint;
	GetProjectileTint(Tint);
	if (ShieldHits == 1 && !(CrossGroup == ECrossGroup::Asymmetric && Role == ERole::CrossReceiver))
	{
		UpdateMarker(FText::FromString(TEXT("1")), FLinearColor::White);
	}
	else { UpdateMarker(GetProjectileIcon(), Tint); }
}

void URLChamberPracticeComponent::DischargePair(EDischarge Kind)
{
	NextOverloadAt = GetWorld()->GetTimeSeconds() + PairHitStun;
	const bool bBoth = Kind == EDischarge::QuickBreak;
	const float Radius = bBoth ? 850.f : OverloadRadius;
	auto* Gun = CastChecked<ARLEnemyCharacter>(GetOwner());
	const FVector A = Gun->GetActorLocation();
	const FVector B = bBoth ? Partner->GetActorLocation() : A;
	if (Gun->DeathEffectShardMesh && Gun->DeathEffectShardMaterial)
	{
		const FLinearColor DischargeColor(.05f, .86f, 1.f);
		auto* Energy = UMaterialInstanceDynamic::Create(Gun->DeathEffectShardMaterial, GetWorld());
		Energy->SetVectorParameterValue(TEXT("ProjectileColor"), DischargeColor);
		Energy->SetScalarParameterValue(TEXT("EmissiveIntensity"), bBoth ? 4.f : 7.f);
		auto EmitBurst = [&](const FVector& Center)
		{
			if (auto* Burst = GetWorld()->SpawnActor<ARLExplosionVisual>(Center, FRotator::ZeroRotator))
			{
				if (!bBoth) { Burst->ConfigureOverloadPulse(); }
				const FVector Scale = bBoth ? Gun->DeathEffectShardScale : FVector(.52, .065, .065);
				Burst->Initialize(Gun->DeathEffectShardMesh, Energy, Scale, Radius, DischargeColor, !bBoth);
			}
		};
		EmitBurst(A);
		if (bBoth) { EmitBurst(B); }
	}
	TArray<TWeakObjectPtr<ARLEnemyCharacter>> Stunned;
	for (const auto& Entry : Escorts)
	{
		auto* Unit = Entry.Enemy.Get();
		if (!Unit || !Unit->IsPoolActive() || Unit->IsSpawning() || Unit->GetPoolActivationSerial() != Entry.Serial) { continue; }
		const FVector Point = Unit->GetActorLocation();
		if (FMath::Min(FVector::DistSquared2D(A, Point), FVector::DistSquared2D(B, Point)) > FMath::Square(Radius)) { continue; }
		// Two overlapping pulses still only strip one barrier or deal one hit per escort.
		if (bBoth && !Unit->TryAbsorbReflectedProjectile((Point - (A+B)*.5).GetSafeNormal2D()))
		{
			UGameplayStatics::ApplyDamage(Unit, 2.f, nullptr, Gun, nullptr);
		}
		if (Unit->IsPoolActive() && Unit->GetPoolActivationSerial() == Entry.Serial) { Stunned.Add(Unit); }
	}
	if (!bBoth) { FRLPlaytest::Event(this, TEXT("twin_overload"), Stunned.Num()); }
	if (auto* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		auto* PulseEffect = NewObject<URLRallyFocusComponent>(Player);
		PulseEffect->RegisterComponent();
		PulseEffect->StartStunPulse((A+B)*.5, Stunned, 1.2f);
	}
}

void URLChamberPracticeComponent::BeginPairStagger(double Until)
{
	CancelProtection();
	PauseEscorts(false);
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
	JointPhase = EJointPhase::None;
	ClearWingAim(false);
	if (Role == ERole::CrossSource)
	{
		for (const auto& Entry : Escorts)
		{
			auto* Escort = Entry.Enemy.Get();
			if (Escort && Escort->IsPoolActive() && Escort->GetPoolActivationSerial() == Entry.Serial)
			{
				Escort->AttackComponent->PauseAutoFire(1.f);
			}
		}
	}
	CancelProtection();
	PauseEscorts(false);
	if (Partner.IsValid() && Partner->GetPoolActivationSerial() == PartnerSerial)
	{
		TransferOrigin = Partner->GetActorLocation();
		TransferUntil = GetWorld()->GetTimeSeconds() + .45;
	}
	Partner.Reset();
	bEnraged = true;
	bBarrierLocked = false;
	StaggerUntil = RecoverAt = InterruptedUntil = BackflowUntil = 0.;
	VolleyLeft = 0;
	if (Link) { Link->SetVisibility(false); Pulse->SetVisibility(false); }
	if (PairCharge)
	{
		PairCharge->Cancel();
		PairCharge->ChargePartner.Reset();
		PairCharge->OnPartnerImpact.Unbind();
	}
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
	for (auto& Wing : Wings)
	{
		if (auto* Guard = ResolveEscort(Wing.EscortIndex); Guard && Guard->TrialKit->GetRole() == ERLEnemyKit::Escort)
		{
			Guard->TrialKit->ResetKit();
		}
		if (auto* Guide = Wing.Guide.Get()) { Guide->DestroyComponent(); }
	}
	if (IsValid(PairCharge)) { PairCharge->Cancel(); PairCharge->DestroyComponent(); }
	if (IsValid(ChargeLine)) { ChargeLine->DestroyComponent(); }
	if (IsValid(Link)) { Link->DestroyComponent(); }
	if (IsValid(Pulse)) { Pulse->DestroyComponent(); }
}

UStaticMeshComponent* URLChamberPracticeComponent::MakeSegment(UMaterialInterface* Material)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Part = NewObject<UStaticMeshComponent>(Enemy);
	Part->SetStaticMesh(Enemy->ShieldVisual->GetStaticMesh());
	Part->SetMaterial(0, Material);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCastShadow(false);
	Part->RegisterComponent();
	return Part;
}

void URLChamberPracticeComponent::UpdateLink(FVector Endpoint, bool bOtherShield, double Now)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Link)
	{
		UStaticMesh* Mesh = Enemy->ShieldVisual->GetStaticMesh();
		if (!Mesh || !Enemy->DeathEffectShardMaterial) { return; }
		LinkMaterial = UMaterialInstanceDynamic::Create(Enemy->DeathEffectShardMaterial, this);
		Link = MakeSegment(LinkMaterial);
		Pulse = MakeSegment(LinkMaterial);
	}
	const bool bBackflow = Now < BackflowUntil;
	const bool bRelay = JointPhase == EJointPhase::FollowUp;
	const bool bSync = bRelay && CrossGroup == ECrossGroup::Synchronized;
	const bool bCharging = bEnraged || bBackflow || bRelay || bBarrierLocked != bOtherShield;
	Link->SetVisibility(bBackflow || StaggerUntil == 0.);
	Pulse->SetVisibility(bCharging);
	if (StaggerUntil > 0. && !bBackflow) { return; }
	const FVector Lift(0, 0, 42);
	const FVector A = Enemy->GetActorLocation() + Lift;
	const FVector B = Endpoint + Lift;
	const FVector Size = Link->GetStaticMesh()->GetBounds().BoxExtent * 2.;
	const double Width = bCharging ? 10. : 6.;
	Link->SetWorldTransform(FTransform((B-A).Rotation(), (A+B)*.5,
		FVector((B-A).Size(), Width, Width) / Size.ComponentMax(FVector::OneVector)));
	const FLinearColor Color = bCharging ? (bBarrierLocked && !bRelay ? FLinearColor(1,.29f,.01f) : FLinearColor(.03f,.82f,1)) :
		FLinearColor(.18f,.48f,1.f);
	LinkMaterial->SetVectorParameterValue(TEXT("ProjectileColor"), bSync ? FLinearColor(1.f,.65f,.1f) :
		bEnraged ? FLinearColor(1,.08f,.02f) :
		(bBackflow ? FLinearColor::White : Color));
	LinkMaterial->SetScalarParameterValue(TEXT("EmissiveIntensity"), bCharging ? 2.4f : 1.35f);
	if (bCharging)
	{
		const double Progress = bRelay ? FMath::Clamp((Now - RelayLeadAt) / (RelayShotAt - RelayLeadAt), 0., 1.) :
			bEnraged ? 1. - (TransferUntil - Now) / .45 :
			(bBackflow ? 1. - (BackflowUntil - Now) / .24 : FMath::Frac(Now * 1.7));
		const bool bFromGun = !bRelay && (bBackflow ? bBackflowFromGun : bBarrierLocked);
		Pulse->SetWorldLocation(FMath::Lerp(A, B, bSync ? .5 : (bFromGun ? Progress : 1.-Progress)));
		Pulse->SetWorldScale3D(FVector(bEnraged ? 62. : ((bBackflow || bRelay) ? 44. : 23.)) / Size.ComponentMax(FVector::OneVector));
	}
}

void URLChamberPracticeComponent::StartVolley(int32 Count, double Now)
{
	VolleyLeft = Count;
	if (bEnraged) { RetreatRemaining = VolleyRetreatLimit; }
	NextActionTime = Now + URLEnemyAttackComponent::ShotWindup;
	CastChecked<ARLEnemyCharacter>(GetOwner())->AttackComponent->PrepareShot(URLEnemyAttackComponent::ShotWindup);
}

void URLChamberPracticeComponent::UpdatePair(ARLEnemyCharacter& Enemy, APawn& Player, float Dt, double Now)
{
	auto* Other = GetPartner();
	if (!Other && !bEnraged) { Enrage(); }
	const bool bGun = Role == ERole::CrossSource;
	if (Other && bGun)
	{
		UpdateLink(Partner->GetActorLocation(), Other->bBarrierLocked, Now);
		if (bAdvancedPair && CrossGroup != ECrossGroup::Asymmetric && CrossGroup != ECrossGroup::Synchronized &&
			bBarrierLocked && Other->bBarrierLocked && Now >= InterruptedUntil)
		{
			MoveWings(Player, Dt);
		}
		if (JointPhase != EJointPhase::None)
		{
			UpdateJointAttack(*Other, Player, Dt, Now);
			return;
		}
		if (bEscortsPaused && ProtectAt == 0. && (!Other->PairCharge || !Other->PairCharge->IsActive())) { PauseEscorts(false); }
	}
	else if (Other && Other->JointPhase != EJointPhase::None) { return; }
	if (TransferUntil > 0.)
	{
		if (Now < TransferUntil) { UpdateLink(TransferOrigin, false, Now); }
		else
		{
			TransferUntil = 0.;
			if (Link) { Link->SetVisibility(false); Pulse->SetVisibility(false); }
		}
	}
	if (ReloadUntil > 0.)
	{
		if (Now < ReloadUntil)
		{
			if (!VolleyLeft && Now >= ReloadUntil - URLEnemyAttackComponent::ShotWindup) { StartVolley(6, Now); }
			return;
		}
		ReloadUntil = 0.;
		UpdateMarker(FText::FromString(TEXT("!!")), FLinearColor::Red);
	}
	if (RecoverAt > 0. && Now >= RecoverAt) { ResetPairShield(); }
	if (Now < InterruptedUntil || StaggerUntil > 0. || (PairCharge && PairCharge->IsActive()) || Dt <= 0.f) { return; }
	auto* Attack = Enemy.AttackComponent.Get();
	if (ProtectAt > 0.)
	{
		if (!bGun || !Other || Other->bBarrierLocked) { CancelProtection(); }
		else if (Now >= ProtectAt)
		{
			Attack->FireControlledShot(1080.f);
			ProtectAt = Now + .16;
			if (++ProtectionShots == 5) { CancelProtection(); }
		}
		return;
	}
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
	const double Interval = bSupplying ? 1.65 : 1.;
	// Move into a firing lane and leave room for a return, even for the pursuer.
	const double Gap = Distance - (bGun ? 850. : 400.);
	const double Speed = (bGun ? 210. : 315.) * Rate;
	const bool bEnragedGun = bGun && bEnraged;
	const double RetreatSpeed = bEnragedGun ? FMath::Min(Speed, RetreatRemaining / Dt) : Speed;
	FVector Velocity = Forward * FMath::Clamp(Gap * 2., -RetreatSpeed, Speed);
	if (bGun && Distance < 1150.)
	{
		Velocity += FVector::CrossProduct(FVector::UpVector, Forward) * (155. * Rate * FMath::Sin(Now * 1.35));
	}
	if ((!VolleyLeft || bEnraged) && !bEscortsPaused) { Enemy.AddActorWorldOffset(Velocity * Dt, true); }
	Enemy.GetCharacterMovement()->Velocity = (Enemy.GetActorLocation() - Start) / Dt;
	if (!Enemy.IsPoolActive()) { return; }
	if (bEnragedGun)
	{
		const double Retreat = FVector::DotProduct(Start - Enemy.GetActorLocation(), Forward);
		RetreatRemaining = FMath::Max(0., RetreatRemaining - FMath::Max(0., Retreat));
	}

	if (bGun && Other && bBarrierLocked && Other->bBarrierLocked && !bEscortsPaused &&
		Now >= Other->InterruptedUntil && Now >= NextCombo && !VolleyLeft && !Attack->IsBatCounterPending())
	{
		auto* Runner = Partner.Get();
		const double ReturnDistance = FVector::Dist2D(Runner->GetActorLocation(), Player.GetActorLocation());
		if (!Runner->IsSpawning() && !Runner->AttackComponent->IsBatCounterPending())
		{
			if (JointAttack != EJointAttack::Charge)
			{
				PauseEscorts(true);
				JointPhase = EJointPhase::Deploying;
				UpdateJointAttack(*Other, Player, Dt, Now);
				return;
			}
			if (Other->PairCharge && Distance < 1450. && ReturnDistance < 1250. && ReturnDistance > 210.)
			{
				if (Other->PairCharge->StartTwinCharge(Distance + ReturnDistance))
				{
					Other->VolleyLeft = 0;
					Runner->AttackComponent->CancelShotPose();
					PauseEscorts(true);
					if (bAdvancedPair) { JointAttack = EJointAttack::Barrage; }
					const double LaunchAt = Now + Other->PairCharge->GetWarningDuration();
					NextCombo = LaunchAt + 4.;
					Other->NextActionTime = LaunchAt + 1.5;
					StartVolley(3, Now);
				}
			}
			else if (bAdvancedPair && Now > NextCombo + 1.5)
			{
				JointAttack = EJointAttack::Barrage;
			}
		}
	}
	if (bDashFanPending)
	{
		if (!VolleyLeft) { StartVolley(1, Now); return; }
		if (Now < NextActionTime) { return; }
		VolleyLeft = 0;
		bDashFanPending = false;
		Attack->FireControlledShot(720.f, nullptr, 25.f);
		NextActionTime = Now + 1.1;
		return;
	}
	if (bEnraged && PairCharge && Now >= NextDash && Distance > 180.)
	{
		// Both solo rushes retain the full cue, with the existing fan between them.
		const bool bFollowUp = Now < NextCombo;
		PairCharge->Settings->RecoveryDuration = bFollowUp ? .55f : .18f;
		PairCharge->Settings->Distance = FMath::Min(1400., Distance + 210.);
		if (PairCharge->StartTwinCharge())
		{
			VolleyLeft = 0;
			Attack->CancelShotPose();
			bDashFanPending = true;
			if (!bFollowUp) { NextCombo = Now + 2. * PairCharge->GetWarningDuration() + 3.2; }
			NextDash = bFollowUp ? NextCombo : Now + 1.1;
			NextActionTime = Now + 1.1;
			return;
		}
	}
	// Spend the end of the cooldown aiming. A pursuer entering range late still winds up.
	if (!VolleyLeft)
	{
		if (Now >= NextActionTime - URLEnemyAttackComponent::ShotWindup && (bGun || Distance < 780. || bEnraged))
		{
			StartVolley(bGun ? (bEnraged ? 6 : 3) : 1, Now);
		}
		return;
	}
	if (Now < NextActionTime) { return; }
	if (bGun)
	{
		const bool bFan = bEnraged && VolleyLeft == 1;
		Attack->FireControlledShot(945.f, nullptr, bFan ? 17.f : 0.f);
		if (--VolleyLeft > 0) { NextActionTime = Now + (bEnraged ? .16 : .21); }
		else if (bEnraged)
		{
			Enemy.GetCharacterMovement()->StopMovementImmediately();
			ReloadUntil = NextActionTime = Now + ReloadSeconds;
			UpdateMarker(FText::FromString(TEXT("...")), FLinearColor(.05f,.86f,1.f));
		}
		else if (Other && Other->PairCharge && Other->PairCharge->IsPreparingCharge())
		{
			NextActionTime = Now + Other->PairCharge->GetWarningDuration() + .6;
		}
		else { NextActionTime = Now + (bEscortsPaused ? 2.8 : 2.1 * Interval); }
	}
	else
	{
		VolleyLeft = 0;
		if (Distance >= 780. && !bEnraged) { return; }
		Attack->FireControlledShot(648.f, nullptr, bEnraged ? 24.f : 18.f);
		NextActionTime = Now + 2.35 * Interval;
	}
}
