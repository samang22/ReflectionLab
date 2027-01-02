#include "Enemies/RLCrossReturnBoss.h"

#include "Components/DecalComponent.h"
#include "Components/TextRenderComponent.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Enemies/Components/RLTwinReactorComponent.h"
#include "EngineUtils.h"
#include "Framework/RLPlaytest.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileSpecialComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/Components/RLEnemyFeedbackComponent.h"
#include "Player/Components/RLHealthComponent.h"

ARLCrossReturnBoss::ARLCrossReturnBoss()
{
	Reactor = CreateDefaultSubobject<URLTwinReactorComponent>(TEXT("TwinReactor"));
	Reactor->SetupAttachment(GetRootComponent());
	CreateReactorRig();
	StaggerPresentation = CreateDefaultSubobject<URLExplosiveBossPresentationComponent>(TEXT("TwinStaggerPresentation"));
	SourceMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SourceMarker"));
	SourceMarker->SetupAttachment(GetRootComponent());
	SourceMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SourceMarker->SetCanEverAffectNavigation(false);
	SourceMarker->SetCastShadow(false);
	SourceMarker->bDisallowNanite = true;
	SourceMarker->SetRelativeLocation(FVector(0, 0, 105));
	SourceMarker->SetRelativeScale3D(FVector(0.32f));
}

void ARLCrossReturnBoss::LinkTwin(ARLCrossReturnBoss& Partner, bool bPrimary, UMaterialInterface* ChargeMaterial)
{
	ResetCombat();
	Twin = &Partner;
	TwinActivationSerial = Partner.GetPoolActivationSerial();
	LinkedActivationSerial = GetPoolActivationSerial();
	bPrimaryTwin = bPrimary;
	SetTutorialMovementLocked(true);
	SetTutorialCombatControlled(true);
	SourceMarker->SetMaterial(0, bPrimary ? LeftMarkerMaterial : RightMarkerMaterial);
	SourceMarker->SetVisibility(false);
	if (!RoleIcon) { RoleIcon = URLChamberPracticeComponent::CreateMarker(*this, 164.f, 96.f); }
	RoleIcon->SetText(GetProjectileOriginIcon());
	RoleIcon->SetAbsolute(true,true,true);
	RoleIcon->SetWorldLocation(GetActorLocation() + FVector(0,0,80) + RoleIcon->GetUpVector()*120.);
	if (bPrimary && !Dash && ChargeMaterial)
	{
		Preview = NewObject<UDecalComponent>(this);
		Preview->SetVisibility(false);
		Preview->RegisterComponent();
		Dash = NewObject<URLBossChargeComponent>(this);
		Dash->Settings = NewObject<URLBossChargeDataAsset>(Dash);
		Dash->Settings->DecalMaterial = ChargeMaterial;
		Dash->Settings->Speed = 2200.f;
		Dash->Settings->BrakingDuration = .1f;
		Dash->Settings->RecoveryDuration = .55f;
		Dash->RegisterComponent();
		Dash->InitializeTwinCharge(Preview, ShieldVisual->GetStaticMesh(), DeathEffectShardMaterial);
	}
	if (bPrimary && Dash)
	{
		Dash->ChargePartner = &Partner;
		Dash->PartnerBodyRadius = 145.f; // Just inside the 148.5 cm barrier, even during rescue.
		Dash->OnPartnerImpact.BindUObject(this, &ARLCrossReturnBoss::OnPartnerImpact);
	}
	if (!bPrimary) { HealthComponent->InitializeHealth(Partner.HealthComponent->GetMaxHealth()); }
	Reactor->BindPair(*this, Partner);
	RestoreBarrier();
}

ARLCrossReturnBoss* ARLCrossReturnBoss::GetLinkedTwin() const
{
	auto* Unit = Twin.Get();
	return IsPoolActive() && LinkedActivationSerial == GetPoolActivationSerial() &&
		Unit && Unit->IsPoolActive() && Unit->GetPoolActivationSerial() == TwinActivationSerial ? Unit : nullptr;
}

bool ARLCrossReturnBoss::GetProjectileOriginTint(FLinearColor& OutTint) const
{
	if (!GetLinkedTwin()) { return false; }
	OutTint = bPrimaryTwin ? FLinearColor(0.12f, 0.85f, 1) : FLinearColor(1, 0.32f, 0.04f);
	return true;
}

FText ARLCrossReturnBoss::GetProjectileOriginIcon() const
{
	return bPrimaryTwin ? INVTEXT("X") : INVTEXT("+");
}

void ARLCrossReturnBoss::RestoreBarrier()
{
	BarrierHits = MaxHits;
	bBackflowSpent = false;
	FlankLeft = 0.f;
	FlankCooldown = .55f;
	RepairLeft = RecoveryLeft = InterruptedLeft = BackflowLeft = 0.f;
	VolleyLeft = 0;
	ShotDelay = bPrimaryTwin ? 1.5f : .65f;
	ComboDelay = 3.8f;
	// Reserve the last phase opening before the default .65 s artillery burst.
	CrossfireDelay = .5f;
	FLinearColor Color;
	GetProjectileOriginTint(Color);
	ShieldComponent->SetPersonalColor(Color);
	SetShieldEmitter(true);
	EnemyMovementComponent->SetFacingLocked(false);
	RoleIcon->SetVisibility(!Reactor->IsDeployed());
	RoleIcon->SetTextRenderColor(Color.ToFColorSRGB());
}

bool ARLCrossReturnBoss::IsWindingUp() const
{
	return Dash && Dash->IsPreparingCharge();
}

void ARLCrossReturnBoss::HideTransfer()
{
	for (const auto& Segment : TransferSegments) { Segment->SetVisibility(false); }
}

// Both transfer modes share one set of chevrons below projectile height.
void ARLCrossReturnBoss::UpdateTransfer(const ARLCrossReturnBoss& Receiver, bool bGuard)
{
	const auto* Donor = Receiver.GetLinkedTwin();
	const bool bReverse = Receiver.BackflowLeft > 0.f;
	if (!Donor || (!bGuard && !bReverse && (!Donor->BarrierHits || Receiver.RepairLeft <= 0.f)))
	{
		HideTransfer();
		return;
	}
	if (bGuardLink != bGuard)
	{
		HideTransfer();
		bGuardLink = bGuard;
	}
	constexpr int32 Arrows = 3;
	if (TransferSegments.IsEmpty())
	{
		if (!ShieldVisual->GetStaticMesh() || !DeathEffectShardMaterial) { return; }
		for (int32 I = 0; I < 1 + 2 * Arrows; ++I)
		{
			TransferSegments.Add(MakeGuide());
		}
	}
	if (!TransferSegments[0]->IsVisible())
	{
		FLinearColor Color;
		Donor->GetProjectileOriginTint(Color);
		for (int32 I = 0; I < TransferSegments.Num(); ++I)
		{
			auto* Segment = TransferSegments[I].Get();
			if (I < 2)
			{
				auto* Mat = Cast<UMaterialInstanceDynamic>(Segment->GetMaterial(0));
				if (!Mat) { Mat = Segment->CreateDynamicMaterialInstance(0, DeathEffectShardMaterial); }
				if (!Mat) { HideTransfer(); return; }
				Mat->SetVectorParameterValue(TEXT("ProjectileColor"), Color);
				Mat->SetScalarParameterValue(TEXT("EmissiveIntensity"), I == 0 ? 1.1f : 3.5f);
			}
			else { Segment->SetMaterial(0, TransferSegments[1]->GetMaterial(0)); }
			Segment->SetVisibility(true);
		}
	}
	const FVector Size = TransferSegments[0]->GetStaticMesh()->GetBounds().BoxExtent * 2.;
	const auto Place = [&](int32 Index, FVector A, FVector B, double Width)
	{
		const FVector Delta = B - A;
		TransferSegments[Index]->SetWorldTransform(FTransform(Delta.Rotation(), (A+B)*.5,
			FVector(Delta.Size(), Width, Width) / Size.ComponentMax(FVector::OneVector)));
	};
	FVector Start = Donor->GetActorLocation() - FVector(0,0,40);
	FVector End = Receiver.GetActorLocation() - FVector(0,0,40);
	if (bReverse) { Swap(Start, End); }
	const FVector Forward = (End - Start).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	const double Length = FVector::Dist2D(Start, End);
	const double Arm = FMath::Min(42., Length * .085);
	const FVector Gap = bGuard ? Side * (IsCrossfireWarning() ? 28. : 14.) : FVector::ZeroVector;
	Place(0, Start + Gap, End + Gap, bReverse || GuardFlash > 0.f ? 18. : IsCrossfireWarning() ? 4. : 9.);
	const double Progress = bGuard ? GetWorld()->GetTimeSeconds() * .65 :
		bReverse ? 1. - Receiver.BackflowLeft / .24f : (RepairDuration - Receiver.RepairLeft) * .85;
	for (int32 I = 0; I < Arrows; ++I)
	{
		const double Phase = FMath::Frac(Progress + double(I)/Arrows);
		const FVector Tip = FMath::Lerp(Start, End, Phase) + (IsCrossfireWarning() ? Gap : FVector::ZeroVector);
		const FVector Tail = Tip - Forward * Arm;
		const double Thickness = IsCrossfireWarning() ? 6. : 14.;
		Place(1 + I*2, Tail + Side * Arm * .68, Tip, Thickness);
		Place(2 + I*2, Tail - Side * Arm * .68, Tip, Thickness);
	}
}

void ARLCrossReturnBoss::UpdateTwins(float Dt, URLProjectileDefinitionDataAsset* Shot)
{
	auto* Gun = GetLinkedTwin();
	if (!Gun) { HideTransfer(); HideTwinGuides(); return; }
	if (!bPrimaryTwin || Gun->IsSpawning() || Dt <= 0.f) { return; }
	TwinShot = Shot;
	for (auto* Unit : {this, Gun})
	{
		if (Unit->BackflowLeft <= 0.f) { continue; }
		Unit->BackflowLeft = FMath::Max(0.f, Unit->BackflowLeft - Dt);
		if (StaggerLeft > 0.f) { UpdateTransfer(*Unit); }
	}
	if (StaggerLeft > 0.f)
	{
		StaggerLeft -= Dt;
		Gun->StaggerLeft = StaggerLeft;
		if (StaggerLeft <= 0.f) { EndExposure(); }
		return;
	}
	if (RecoveryLeft > 0.f)
	{
		RecoveryLeft -= Dt;
		Gun->RecoveryLeft = RecoveryLeft;
		for (auto* Unit : {this, Gun})
		{
			if (RecoveryLeft <= 0.f) { Unit->RestoreBarrier(); }
			else { Unit->ShieldComponent->ShowFormingShield(1.f - RecoveryLeft / .8f); }
		}
		if (RecoveryLeft <= 0.f) { UpdateTwinGuides(*Gun); }
		return;
	}
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) { return; }
	for (auto* Unit : {this, Gun})
	{
		Unit->ShotDelay -= Dt;
		if (Unit->InterruptedLeft > 0.f && (Unit->InterruptedLeft -= Dt) <= 0.f && Unit->BarrierHits)
		{
			FLinearColor Color;
			Unit->GetProjectileOriginTint(Color);
			Unit->RoleIcon->SetTextRenderColor(Color.ToFColorSRGB());
		}
		if (Unit->RepairLeft > 0.f && (Unit->RepairLeft -= Dt) <= 0.f)
		{
			HideTransfer();
			ClearPatterns();
			Unit->RestoreBarrier();
			ComboDelay = 2.f;
		}
	}
	const double Range = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
	const bool bPaired = BarrierHits && Gun->BarrierHits;
	if (!bPaired) { UpdateTransfer(BarrierHits ? *Gun : *this); }
	GuardFlash = FMath::Max(0.f, GuardFlash - Dt);
	UnlockFlash = FMath::Max(0.f, UnlockFlash - Dt);
	if (bRescueDash && !IsRescueDash()) { bRescueDash = false; }
	UpdateRescue(Dt, *Gun, Shot);
	const bool bCoordinating = UpdateCrossfire(Dt, *Gun, *Player, Shot);
	UpdateTwinGuides(*Gun);
	if (bCoordinating) { return; }
	if (bPaired && InterruptedLeft <= 0.f && Dash && !Dash->IsActive() && !AttackComponent->IsBatCounterPending())
	{
		const double GunRange = FVector::Dist2D(Gun->GetActorLocation(), Player->GetActorLocation());
		if ((ComboDelay -= Dt) <= 0.f && Gun->InterruptedLeft <= 0.f && !Gun->VolleyLeft &&
			!Gun->AttackComponent->IsBatCounterPending() && Range > 210.)
		{
			if (Dash->StartTwinCharge(GunRange + Range))
			{
				Gun->VolleyLeft = 3;
				Gun->ShotDelay = 0.f;
				ComboDelay = 4.f;
			}
		}
		if (!Dash->IsActive())
		{
			UpdateFlank(Dt, *Gun, Player->GetActorLocation());
		}
	}
	for (auto* Unit : {this, Gun})
	{
		Unit->RoleIcon->SetWorldLocation(Unit->GetActorLocation() + FVector(0,0,80) + Unit->RoleIcon->GetUpVector()*120.);
		if (Unit->AttackComponent->IsBatCounterPending()) { Unit->ShotDelay = 1.f; continue; }
		if ((Unit == Gun && (CoverVolleys || RescueRounds)) || Unit->InterruptedLeft > 0.f || Unit->ShotDelay > 0.f ||
			(Unit->Dash && Unit->Dash->IsActive())) { continue; }
		bool bFired = false;
		if (!Unit->BarrierHits)
		{
			bFired = Unit->AttackComponent->FireControlledShot(1050.f, Shot);
			Unit->ShotDelay = .7f;
		}
		else if (Unit == Gun)
		{
			if (!Gun->VolleyLeft) { Gun->VolleyLeft = 3; }
			bFired = Gun->AttackComponent->FireControlledShot(1050.f, Shot);
			Gun->ShotDelay = --Gun->VolleyLeft ? .21f :
				(IsWindingUp() ? Dash->GetWarningDuration() + .6f : 2.1f);
		}
		else
		{
			bFired = AttackComponent->FireControlledShot(820.f, Shot, 18.f);
			ShotDelay = 2.35f;
		}
		if (bFired) { Unit->Reactor->OnDischarge(); }
	}
}

bool ARLCrossReturnBoss::TryHandleReflectedProjectile(ARLProjectile& Projectile)
{
	auto* Partner = GetLinkedTwin();
	if (Partner && BarrierHits && !IsSpawning() && Projectile.IsReflected() && Projectile.WasLaunchedBy(Partner) &&
		!Projectile.IsGuardProjectile() && !Projectile.IsExplosive() &&
		!Projectile.GetSpecialComponent()->ExplodesOnEnemyImpact() && Projectile.GetDamageAmount() > 0.f)
	{
		auto* Primary = bPrimaryTwin ? this : Partner;
		const uint32 Volley = Projectile.GetPairedVolley();
		uint8 Bit = 0;
		if (Volley && Primary->ReturnWindow > 0.f)
		{
			if (Volley == Primary->CrossfireId) { Bit = bPrimaryTwin ? 1 : 2; }
			else if (Primary->bSecondVolley && Volley == Primary->CrossfireId + 1) { Bit = bPrimaryTwin ? 4 : 8; }
		}
		if (!(Primary->CrossfireReturns & Bit) && Projectile.TrySpendTwinHit())
		{
			if (Partner->RepairLeft > 0.f && Partner->bBackflowSpent)
			{
				Partner->bBackflowSpent = false;
				FRLPlaytest::Event(this, TEXT("twin_reverse_ready"));
			}
			HitBarrier(Projectile.GetVelocity(), IsWindingUp() ? 2 : 1);
			if (Bit) { Primary->AcceptCrossfireReturn(Bit); }
		}
	}
	Projectile.ReturnToPool();
	return true;
}

void ARLCrossReturnBoss::OnPartnerImpact()
{
	auto* Gun = GetLinkedTwin();
	if (!Gun) { return; }
	const FVector Impact = (Gun->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const bool bRescueImpact = bRescueDash && Gun->RepairLeft > 0.f;
	bRescueDash = false;
	HitBarrier(-Impact, bRescueImpact ? 2 : 1, 1.1f);
	if (!bRescueImpact) { Gun->HitBarrier(Impact, 1, 1.1f); }
	else { FRLPlaytest::Event(this, TEXT("twin_rescue_crash")); }
}

bool ARLCrossReturnBoss::TryBatBackflow()
{
	auto* Donor = GetLinkedTwin();
	if (!Donor || !Donor->BarrierHits || RepairLeft <= 0.f || BarrierHits || IsSpawning()) { return false; }
	// Renew the melee opening on each hit without extending the barrier repair timer.
	InterruptTwinAttack(TwinHitStun);
	if (bBackflowSpent)
	{
		Reactor->OnImpact();
		return true;
	}
	bBackflowSpent = true;
	FRLPlaytest::Event(this, TEXT("twin_reverse"));
	BackflowLeft = .24f;
	Donor->HitBarrier((Donor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), 1, TwinHitStun, true);
	auto* Primary = bPrimaryTwin ? this : Donor;
	Primary->UpdateTransfer(*this);
	return true;
}

void ARLCrossReturnBoss::InterruptTwinAttack(float StunSeconds)
{
	const bool bInterrupt = IsWindingUp();
	if (Dash) { Dash->Cancel(); }
	StopFiring();
	GetCharacterMovement()->StopMovementImmediately();
	VolleyLeft = 0;
	InterruptedLeft = FMath::Max(InterruptedLeft, StunSeconds);
	ShotDelay = FMath::Max(ShotDelay, bInterrupt ? 1.f : InterruptedLeft + .2f);
}

void ARLCrossReturnBoss::HitBarrier(const FVector& Incoming, int32 Hits, float StunSeconds, bool bBackflow)
{
	auto* Partner = GetLinkedTwin();
	if (!Partner || StaggerLeft > 0.f || RecoveryLeft > 0.f) { return; }
	auto* Primary = bPrimaryTwin ? this : Partner;
	const bool bGuarded = HasTwinGuard();
	const bool bUnlock = Partner->HasTwinGuard();
	// A reverse pulse cannot cancel the rescue rush. A genuine cross-return can.
	if (!(bBackflow && IsRescueDash() && BarrierHits > Hits)) { InterruptTwinAttack(StunSeconds); }
	FeedbackComponent->PlayHitSound();
	Reactor->OnImpact();
	RoleIcon->SetTextRenderColor(FColor::White);
	if (!BarrierHits) { return; }
	if (bGuarded && Hits >= BarrierHits)
	{
		Primary->GuardFlash = .28f;
		Partner->Reactor->OnDischarge();
		FRLPlaytest::Event(this, TEXT("twin_guard_block"));
	}
	BarrierHits = FMath::Max(bGuarded ? 1 : 0, BarrierHits - Hits);
	if (BarrierHits) { return; }
	ShieldComponent->BreakBarrier(Incoming);
	ShotDelay = FMath::Max(.7f, InterruptedLeft);
	RepairLeft = RepairDuration;
	bBackflowSpent = false;
	if (Partner->BarrierHits)
	{
		FRLPlaytest::Event(this, bPrimaryTwin ? TEXT("twin_first_runner") : TEXT("twin_first_gun"));
		if (bUnlock)
		{
			Primary->UnlockFlash = .32f;
			Primary->GuardFlash = 0.f;
			Partner->Reactor->OnImpact();
		}
		Primary->UpdateTransfer(*this);
		if (AtOrBelow(.75f)) { Primary->StartRescue(*this); }
		return;
	}
	// Only a completed double break changes the memory. A repair does not.
	bFirstBrokenLastStagger = false;
	Partner->bFirstBrokenLastStagger = true;
	FRLPlaytest::Event(this, TEXT("twin_stagger"));
	Primary->ClearPatterns();
	Primary->HideTransfer();
	SetStaggered(true);
	Partner->SetStaggered(true);
	for (TActorIterator<ARLProjectile> It(GetWorld()); It; ++It)
	{
		if (It->IsPoolActive() && !It->IsReflected() && (It->WasLaunchedBy(this) || It->WasLaunchedBy(Partner)))
		{
			It->ReturnForCleanup();
		}
	}
}

void ARLCrossReturnBoss::SetStaggered(bool bEnabled)
{
	if (Dash) { Dash->Cancel(); }
	VolleyLeft = 0;
	RepairLeft = InterruptedLeft = 0.f;
	StaggerLeft = bEnabled ? 7.f : 0.f;
	RecoveryLeft = bEnabled ? 0.f : .8f;
	StopFiring();
	GetCharacterMovement()->StopMovementImmediately();
	EnemyMovementComponent->SetFacingLocked(true);
	RoleIcon->SetVisibility(false);
	if (bEnabled)
	{
		HealthFloor = FMath::Max(0.f, HealthComponent->GetCurrentHealth() - .25f * HealthComponent->GetMaxHealth());
		StaggerPresentation->StartStagger();
	}
	else { StaggerPresentation->StopStagger(); }
}

void ARLCrossReturnBoss::EndExposure()
{
	HideTransfer();
	SetStaggered(false);
	if (auto* Partner = GetLinkedTwin())
	{
		Partner->HideTransfer();
		Partner->SetStaggered(false);
	}
}

float ARLCrossReturnBoss::TakeBatHit(float DamageAmount, APawn* Attacker)
{
	if (StaggerLeft <= 0.f) { return 0.f; }
	return Super::TakeBatHit(FMath::Min(DamageAmount, HealthComponent->GetCurrentHealth() - HealthFloor), Attacker);
}

void ARLCrossReturnBoss::ApplyCombatDamage(float DamageAmount)
{
	auto* Partner = GetLinkedTwin();
	if (!Partner || StaggerLeft <= 0.f) { return; }
	auto* Primary = bPrimaryTwin ? this : Partner;
	auto* Secondary = bPrimaryTwin ? Partner : this;
	const float HP = Primary->HealthComponent->GetCurrentHealth();
	const float Applied = FMath::Clamp(DamageAmount, 0.f, HP - Primary->HealthFloor);
	// Keep both hit readouts in sync. Only the primary dispatches the joint death.
	if (Applied < HP) { Secondary->HealthComponent->ApplyDamage(Applied); }
	Primary->HealthComponent->ApplyDamage(Applied);
	if (Applied < HP && HP - Applied <= Primary->HealthFloor + KINDA_SMALL_NUMBER) { Primary->EndExposure(); }
}

void ARLCrossReturnBoss::ResetCombat()
{
	ClearPatterns();
	bFirstBrokenLastStagger = false;
	TwinShot.Reset();
	StopFiring();
	Reactor->Stow();
	HideTransfer();
	if (Dash)
	{
		Dash->Cancel();
		Dash->ChargePartner.Reset();
		Dash->OnPartnerImpact.Unbind();
	}
	if (RoleIcon) { RoleIcon->SetVisibility(false); }
	StaggerPresentation->StopStagger();
	StaggerLeft = RepairLeft = RecoveryLeft = InterruptedLeft = BackflowLeft = 0.f;
	EnemyMovementComponent->SetFacingLocked(false);
	Twin.Reset();
}

void ARLCrossReturnBoss::StopTwins()
{
	if (auto* Partner = GetLinkedTwin()) { Partner->ResetCombat(); }
	ResetCombat();
}

void ARLCrossReturnBoss::Die()
{
	auto* Partner = GetLinkedTwin();
	if (Partner) { Reactor->CollapseWith(*Partner->Reactor, DeathEffectShardMesh, DeathEffectShardMaterial); }
	StopTwins();
	if (Partner)
	{
		Partner->HealthComponent->ApplyDamage(Partner->HealthComponent->GetCurrentHealth());
	}
	Super::Die();
}
