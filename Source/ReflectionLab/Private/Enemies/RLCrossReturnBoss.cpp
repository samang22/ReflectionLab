#include "Enemies/RLCrossReturnBoss.h"

#include "Components/DecalComponent.h"
#include "Components/TextRenderComponent.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLChamberPracticeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"
#include "Enemies/Components/RLTwinReactorComponent.h"
#include "EngineUtils.h"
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
	RepairLeft = RecoveryLeft = InterruptedLeft = BackflowLeft = 0.f;
	VolleyLeft = 0;
	ShotDelay = bPrimaryTwin ? 1.5f : .65f;
	ComboDelay = 3.8f;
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

// The primary owns one reusable strand. Chevrons travel below projectile height.
void ARLCrossReturnBoss::UpdateTransfer(const ARLCrossReturnBoss& Receiver)
{
	const auto* Donor = Receiver.GetLinkedTwin();
	const bool bReverse = Receiver.BackflowLeft > 0.f;
	if (!Donor || (!bReverse && (!Donor->BarrierHits || Receiver.RepairLeft <= 0.f)))
	{
		HideTransfer();
		return;
	}
	constexpr int32 Arrows = 3;
	if (TransferSegments.IsEmpty())
	{
		if (!ShieldVisual->GetStaticMesh() || !DeathEffectShardMaterial) { return; }
		for (int32 I = 0; I < 1 + 2 * Arrows; ++I)
		{
			auto* Segment = NewObject<UStaticMeshComponent>(this);
			Segment->SetStaticMesh(ShieldVisual->GetStaticMesh());
			Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Segment->SetGenerateOverlapEvents(false);
			Segment->SetCanEverAffectNavigation(false);
			Segment->SetCastShadow(false);
			Segment->SetReceivesDecals(false);
			Segment->SetVisibility(false);
			Segment->RegisterComponent();
			TransferSegments.Add(Segment);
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
	Place(0, Start, End, bReverse ? 18. : 9.);
	const double Progress = bReverse ? 1. - Receiver.BackflowLeft / .24f : (RepairDuration - Receiver.RepairLeft) * .85;
	for (int32 I = 0; I < Arrows; ++I)
	{
		const double Phase = FMath::Frac(Progress + double(I)/Arrows);
		const FVector Tip = FMath::Lerp(Start, End, Phase);
		const FVector Tail = Tip - Forward * Arm;
		Place(1 + I*2, Tail + Side * Arm * .68, Tip, 14.);
		Place(2 + I*2, Tail - Side * Arm * .68, Tip, 14.);
	}
}

void ARLCrossReturnBoss::UpdateTwins(float Dt, URLProjectileDefinitionDataAsset* Shot)
{
	auto* Gun = GetLinkedTwin();
	if (!Gun) { HideTransfer(); return; }
	if (!bPrimaryTwin || Gun->IsSpawning() || Dt <= 0.f) { return; }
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
			Unit->RestoreBarrier();
			ComboDelay = 2.f;
		}
	}
	const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	const double Range = ToPlayer.Size2D();
	const bool bPaired = BarrierHits && Gun->BarrierHits;
	if (!bPaired) { UpdateTransfer(BarrierHits ? *Gun : *this); }
	if (bPaired && InterruptedLeft <= 0.f && Dash && !Dash->IsActive())
	{
		const double GunRange = FVector::Dist2D(Gun->GetActorLocation(), Player->GetActorLocation());
		if ((ComboDelay -= Dt) <= 0.f && Gun->InterruptedLeft <= 0.f && !Gun->VolleyLeft && Range > 210.)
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
			const FVector Start = GetActorLocation();
			AddActorWorldOffset(ToPlayer.GetSafeNormal2D() * FMath::Clamp((Range - 455.) * 2., -335., 335.) * Dt, true);
			GetCharacterMovement()->Velocity = (GetActorLocation() - Start) / Dt;
		}
	}
	for (auto* Unit : {this, Gun})
	{
		Unit->RoleIcon->SetWorldLocation(Unit->GetActorLocation() + FVector(0,0,80) + Unit->RoleIcon->GetUpVector()*120.);
		if (Unit->InterruptedLeft > 0.f || Unit->ShotDelay > 0.f || (Unit->Dash && Unit->Dash->IsActive())) { continue; }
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
		HitBarrier(Projectile.GetVelocity(), IsWindingUp() ? 2 : 1);
	}
	Projectile.ReturnToPool();
	return true;
}

void ARLCrossReturnBoss::OnPartnerImpact()
{
	auto* Gun = GetLinkedTwin();
	if (!Gun) { return; }
	const FVector Impact = (Gun->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	HitBarrier(-Impact, 1, 1.1f);
	Gun->HitBarrier(Impact, 1, 1.1f);
}

bool ARLCrossReturnBoss::TryBatBackflow()
{
	auto* Donor = GetLinkedTwin();
	if (!Donor || !Donor->BarrierHits || RepairLeft <= 0.f || BarrierHits || IsSpawning()) { return false; }
	// Renew the melee opening on each hit without extending the barrier repair timer.
	InterruptTwinAttack(TwinHitStun);
	BackflowLeft = .24f;
	Donor->HitBarrier((Donor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D());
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

void ARLCrossReturnBoss::HitBarrier(const FVector& Incoming, int32 Hits, float StunSeconds)
{
	auto* Partner = GetLinkedTwin();
	if (!Partner || StaggerLeft > 0.f || RecoveryLeft > 0.f) { return; }
	InterruptTwinAttack(StunSeconds);
	FeedbackComponent->PlayHitSound();
	Reactor->OnImpact();
	RoleIcon->SetTextRenderColor(FColor::White);
	if (!BarrierHits) { return; }
	BarrierHits = FMath::Max(0, BarrierHits - Hits);
	if (BarrierHits) { return; }
	ShieldComponent->BreakBarrier(Incoming);
	ShotDelay = FMath::Max(.7f, InterruptedLeft);
	RepairLeft = RepairDuration;
	auto* Primary = bPrimaryTwin ? this : Partner;
	if (Partner->BarrierHits)
	{
		Primary->UpdateTransfer(*this);
		return;
	}
	Primary->HideTransfer();
	SetStaggered(true);
	Partner->SetStaggered(true);
	for (TActorIterator<ARLProjectile> It(GetWorld()); It; ++It)
	{
		if (It->IsPoolActive() && !It->IsReflected() && (It->WasLaunchedBy(this) || It->WasLaunchedBy(Partner)))
		{
			It->ReturnToPool();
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
