#include "Enemies/Components/RLBossLaserComponent.h"
#include "Combat/RLEnergyCanister.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Player/Components/RLHealthComponent.h"
#include "Player/Components/RLParryComponent.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Data/RLBossLaserDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/RLRobotBossCharacter.h"
#include "Enemies/RLRobotMinionCharacter.h"
#include "Enemies/Components/RLBossSummonComponent.h"
#include "Enemies/Components/RLBossOverloadComponent.h"
#include "Enemies/Components/RLBossAimComponent.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Player/RLPlayerCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

// Keep the visible core in world units, even on long piercing shots.
static void SetLaserProfile(UStaticMeshComponent* Ray, UMaterialInstanceDynamic* Material,
	const FVector& Start, const FVector& End, float Radius, float Stage, float Junction = 0.f)
{
	const FVector Axis = (End-Start).GetSafeNormal2D();
	// Pad only the draw surface for the glow. RayStart and BeamLength stay on the gameplay segment.
	const double Padding = Stage >= 0.f ? 80. : 0.;
	Ray->SetWorldTransform(FTransform((End-Start).Rotation(), (Start+End)*.5,
		FVector((FMath::Max(1., FVector::Dist(Start,End)) + 2.*Padding)/100., Radius*.042f, .018f)));
	if (!Material) { return; }
	Material->SetVectorParameterValue(TEXT("RayStart"), FLinearColor(Start.X, Start.Y, 0, 1));
	// RayDir.z marks a joined tip (-1) or a joined tail (+1).
	Material->SetVectorParameterValue(TEXT("RayDir"), FLinearColor(Axis.X, Axis.Y, Junction, 1));
	Material->SetScalarParameterValue(TEXT("Radius"), Radius);
	Material->SetScalarParameterValue(TEXT("BeamLength"), FVector::Dist2D(Start, End));
	Material->SetScalarParameterValue(TEXT("Stage"), Stage);
}

URLBossLaserComponent::URLBossLaserComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void URLBossLaserComponent::Initialize(USkeletalMeshComponent* InMesh, UStaticMeshComponent* InBeam, UDecalComponent* InDecal, UMaterialInterface* Guide)
{
	Mesh = InMesh; Beam = InBeam; Decal = InDecal;
	if (!Settings || !Mesh || !Beam || !Decal || !Mesh->DoesSocketExist(TEXT("laser")) ||
		!Settings->BeamMaterial || !Settings->DecalMaterial ||
		!FMath::IsFinite(Settings->PreparationDuration) || !FMath::IsFinite(Settings->FiringDuration) ||
		!FMath::IsFinite(Settings->FadeOutDuration) || !FMath::IsFinite(Settings->Cooldown) || !FMath::IsFinite(Settings->Length) ||
		!FMath::IsFinite(Settings->Width) || !FMath::IsFinite(Settings->Damage) || !FMath::IsFinite(Settings->DamageInterval))
	{
		UE_LOG(LogTemp, Error, TEXT("Boss %s laser settings/socket invalid; laser disabled."), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}
	Beam->SetMaterial(0, Settings->BeamMaterial);
	BeamMaterialInstance = Beam->CreateDynamicMaterialInstance(0);
	Decal->SetDecalMaterial(Settings->DecalMaterial);
	DecalMaterialInstance = Decal->CreateDynamicMaterialInstance();
	Decal->FadeScreenSize = 0.0f;
	Decal->SetSortOrder(16);
	if (!ReturnLight && Beam)
	{
		ReturnRay = NewObject<UStaticMeshComponent>(GetOwner());
		ReturnRay->SetupAttachment(GetOwner()->GetRootComponent());
		ReturnRay->SetAbsolute(true, true, true);
		ReturnRay->SetStaticMesh(Beam->GetStaticMesh());
		ReturnRay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReturnRay->SetCanEverAffectNavigation(false);
		ReturnRay->bDisallowNanite = true;
		ReturnRay->SetCastShadow(false);
		ReturnRay->SetReceivesDecals(false);
		ReturnRay->SetVisibility(false);
		ReturnRay->RegisterComponent();
		ReturnMaterial = ReturnRay->CreateDynamicMaterialInstance(0, Settings->BeamMaterial);

		ReturnLight = NewObject<UInstancedStaticMeshComponent>(GetOwner());
		ReturnLight->SetupAttachment(GetOwner()->GetRootComponent());
		ReturnLight->SetAbsolute(true, true, true);
		ReturnLight->SetStaticMesh(Beam->GetStaticMesh());
		ReturnLight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReturnLight->SetCanEverAffectNavigation(false);
		ReturnLight->SetCastShadow(false);
		ReturnLight->RegisterComponent();
		if (auto* Light = Guide ? ReturnLight->CreateDynamicMaterialInstance(0, Guide) : nullptr)
		{
			Light->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(.01f,.58f,1.f));
			Light->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.6f);
		}
	}

	Cancel();
}

float URLBossLaserComponent::Windup() const
{
	if (bHub) { return bProvoked && !bReturnShot ? 1.25f : HubAimTime(AimGuards); }
	return bPractice ? (bReturnShot ? 1.55f : 2.f) : FMath::Max(.1f, Settings->PreparationDuration);
}

namespace
{
bool IsLastGridUnit(const AActor* Robot)
{
	const auto* Mode = Robot->GetWorld()->GetAuthGameMode();
	const auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (!Room || Room->GetApproachEnemies().IsEmpty()) { return false; }
	for (const auto& Weak : Room->GetApproachEnemies())
	{
		const auto* Unit = Weak.Get();
		if (Unit && Unit != Robot && Unit->IsPoolActive()) { return false; }
	}
	return true;
}
}

bool URLBossLaserComponent::CanRequestLaser() const
{
	return bPractice && Cooling <= 0.f && !bVulnerable && IsComponentTickEnabled() && Phase == EPhase::Waiting && !bOpeningPreparationQueued && (bHub || !IsLastGridUnit(GetOwner()));
}

bool URLBossLaserComponent::RequestLaser()
{
	if (!CanRequestLaser()) { return false; }
	bOpeningPreparationQueued = true;
	bProvoked = true;
	UE_LOG(LogTemp, Display, TEXT("R05 laser provoked %s"), *GetNameSafe(GetOwner()));
	return true;
}

void URLBossLaserComponent::BeginHubAim()
{
	auto* Mode = GetWorld()->GetAuthGameMode();
	auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (!Room) { return; }

	// Snapshot the phase so a kill during tracking cannot shorten the warning.
	AimGuards = 0;
	for (const auto& Weak : Room->GetApproachEnemies())
	{
		auto* Guard = Weak.Get();
		if (!Guard || Guard == GetOwner() || !Guard->IsPoolActive() || SeveredGuards.Contains(Weak)) { continue; }
		++AimGuards;
		auto* Attack = Guard->FindComponentByClass<URLEnemyAttackComponent>();
		if (!Attack || !Attack->IsExperimentAttackAllowed()) { continue; }
		Attack->SetExperimentAttackAllowed(false);
		HubGuards.Add(FHubGuard{Weak, Guard->GetPoolActivationSerial()});
	}
	bDouble = AimGuards <= 2;
	const int32 Count = FMath::Min(2, HubGuards.Num());
	for (int32 I = 0; I < Count; ++I)
	{
		HubGuards.Swap(I, I + GuardCursor % (HubGuards.Num() - I));
		HubGuards[I].Unit->FindComponentByClass<URLEnemyAttackComponent>()->PrepareShot(.3f + .07f * I);
	}
	GuardCursor += Count;
	UE_LOG(LogTemp, Display, TEXT("R05 hub guards=%d aim=%.2f shooters=%d"), AimGuards, Windup(), Count);
}

void URLBossLaserComponent::TickHubVolley()
{
	const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || Remaining <= .68f) { return; }
	for (int32 I = 0; I < FMath::Min(2, HubGuards.Num()); ++I)
	{
		auto& Slot = HubGuards[I];
		auto* Guard = Slot.Unit.Get();
		if (!Guard || !Guard->IsPoolActive() || Guard->GetPoolActivationSerial() != Slot.Serial ||
			Slot.Shots >= 3 || Windup() - Remaining < .3f + .07f * I + .15f * Slot.Shots) { continue; }
		auto* Attack = Guard->FindComponentByClass<URLEnemyAttackComponent>();
		if (Attack->FireFormationShot(Player->GetActorLocation(), 0.f))
		{
			++Slot.Shots;
			if (Slot.Shots < 3) { Attack->PrepareShot(.15f); }
		}
	}
}

void URLBossLaserComponent::ReleaseHubGuards()
{
	for (const auto& Slot : HubGuards)
	{
		auto* Guard = Slot.Unit.Get();
		if (Guard && Guard->IsPoolActive() && Guard->GetPoolActivationSerial() == Slot.Serial)
		{
			auto* Attack = Guard->FindComponentByClass<URLEnemyAttackComponent>();
			Attack->CancelShotPose();
			Attack->SetExperimentAttackAllowed(true);
		}
	}
	HubGuards.Reset();
}

void URLBossLaserComponent::BeginPreparation()
{
	Phase = EPhase::Preparing;
	bAimLocked = bFlashCue = bBeamReturned = bReturnChecked = false;
	SweepPress = SweepStarted = -1.;
	const auto* Mode = GetWorld()->GetAuthGameMode();
	const auto* Chamber = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	const auto* Boss = Chamber ? Cast<ARLRobotBossCharacter>(Chamber->GetBoss()) : nullptr;
	bCanReturn = bPractice || (Boss && (GetOwner() == Boss || GetOwner()->GetOwner() == Boss));
	UpdateVisualOpacity(1.0f);
	if (bHub) { BeginHubAim(); }
	Remaining = Windup();
	if (ReturnRay) { ReturnRay->SetVisibility(false); }
	if (ReturnLight) { ReturnLight->ClearInstances(); }
	ReturnLife = 0.f;
	ReturnImpacts.Reset();
	BeamHits.Reset();
	if (bGridChain && !bReturnShot)
	{
		Pattern = NextPattern();
		bInheritedShot = Pattern != Native && !(Native == EModule::Sweep && !bSweepEnabled);
		if (bInheritedShot) { LastInherited = Pattern == EModule::Sweep ? 2 : Pattern == EModule::Double ? 1 : 0; }
		bDouble = Pattern == EModule::Double;
		bSweeping = Pattern == EModule::Sweep;
	}
	if (bPractice)
	{
		UE_LOG(LogTemp, Display, TEXT("R05 aim double=%d follow=%d sweep=%d hot=%d"), bDouble, bReturnShot, bSweeping, bOverheat);
	}
	StopLaserAudio();
	if (Settings->ChargeSound)
	{
		const float Pitch = FMath::Clamp(Settings->ChargeSound->GetDuration() / Remaining, 0.25f, 4.0f);
		ChargeAudio = UGameplayStatics::SpawnSoundAttached(Settings->ChargeSound, Mesh, TEXT("laser"),
			FVector::ZeroVector, EAttachLocation::SnapToTarget, true,
			FMath::Clamp(Settings->ChargeVolume, 0.0f, 1.0f), Pitch);
	}
	UE_LOG(LogTemp, Verbose, TEXT("Laser %s preparing for %.2fs."), *GetNameSafe(GetOwner()), Remaining);
	if (auto* Attack = GetOwner()->FindComponentByClass<URLEnemyAttackComponent>()) { Attack->StopFiring(); }
	if (auto* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetTutorialMovementLocked(true);
		Movement->UpdateFacingPlayer();
	}
	Beam->SetVisibility(false);
	Decal->SetVisibility(true);
	UpdatePreparationPreview();
}

void URLBossLaserComponent::UpdatePreparationPreview()
{
	// Only BeginFiring may fully fill the decal, on the same frame as damage starts.
	UpdateDecalProgress(FMath::Clamp(1.0f - Remaining / Windup(), 0.0f, 0.99f));
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn) { Cancel(true); return; }
	if (!bAimLocked)
	{
		const float LockWindow = bPractice ? .68f : .1f;
		if (Remaining > LockWindow)
		{
			if (auto* Aim = GetOwner()->FindComponentByClass<URLBossAimComponent>()) { Aim->AimAtPlayer(TEXT("laser")); }
		}
		LockedDirection = Mesh->GetSocketTransform(TEXT("laser"), RTS_World).GetUnitAxis(EAxis::X).GetSafeNormal2D();
		if (LockedDirection.IsNearlyZero()) { LockedDirection = GetOwner()->GetActorForwardVector().GetSafeNormal2D(); }
		LockedOrigin = Mesh->GetSocketLocation(TEXT("laser"));
		if (bPractice)
		{
			LockedDirection = (PlayerPawn->GetActorLocation() - LockedOrigin).GetSafeNormal2D(
				UE_SMALL_NUMBER, LockedDirection);
		}
		if (bSweeping) { LockedDirection = LockedDirection.RotateAngleAxis(-26.f, FVector::UpVector); }
		bAimLocked = Remaining <= LockWindow;
		if (bAimLocked && bPractice)
		{
			// The thin, fixed beam marks the sidestep window. Damage still starts at full width.
			Beam->SetVisibility(true);
			if (BeamMaterialInstance) { BeamMaterialInstance->SetScalarParameterValue(TEXT("LaserOpacity"), .38f); }
			if (auto* Move = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>()) { Move->SetFacingLocked(true); }
		}
	}
	if (bCanReturn && !bFlashCue && Remaining <= .22f)
	{
		bFlashCue = true;
		Beam->SetVisibility(true);
		UpdateVisualOpacity(1.f);
		if (Settings->ChargeSound) { UGameplayStatics::PlaySound2D(this, Settings->ChargeSound, .55f, 2.f); }
	}
	UpdateWarning();
}

void URLBossLaserComponent::UpdateDecalProgress(float Progress)
{
	if (DecalMaterialInstance)
	{
		DecalMaterialInstance->SetScalarParameterValue(TEXT("FillProgress"), Progress);
	}
}

void URLBossLaserComponent::ResolveLaserReturn(float Previous, float Next)
{
	auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	auto* Mode = GetWorld()->GetAuthGameMode();
	auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (!Player || !Room || Next <= Previous) { return; }
	const FVector Pos = ReturnStart;
	const FVector Aim = ReturnDirection;
	struct FContact
	{
		TWeakObjectPtr<AActor> Actor;
		double Along;
	};
	TArray<FContact, TInlineAllocator<16>> Hits;
	const float HalfWidth = BeamRadius * (bReturnPerfect ? 1.8f : 1.3f);
	auto AddContact = [&](AActor* Actor, float Radius)
	{
		if (BeamHits.Contains(Actor)) { return; }
		const FVector Offset = Actor->GetActorLocation() - Pos;
		const double Along = FVector::DotProduct(Offset, Aim);
		const double ChordSq = FMath::Square(double(Radius + HalfWidth)) - (Offset - Aim*Along).SizeSquared2D();
		if (Along <= 0 || ChordSq < 0.) { return; }
		const double Chord = FMath::Sqrt(ChordSq);
		if (Along + Chord >= Previous && Along - Chord <= Next)
		{
			Hits.Add(FContact{Actor, FMath::Max(double(Previous), Along - Chord)});
		}
	};
	auto AddUnit = [&](ARLEnemyCharacter* Unit)
	{
		if (!Unit || !Unit->IsPoolActive() || Unit->IsSpawning() || (bLinked && Unit == GetOwner())) { return; }
		const auto* Shield = Unit->FindComponentByClass<URLEnemyShieldComponent>();
		AddContact(Unit, Unit->IsShieldEmitterActive() ? Shield->GetShieldRadius() : Unit->GetSimpleCollisionRadius());
	};
	if (bPractice)
	{
		for (const auto& Weak : Room->GetApproachEnemies()) { AddUnit(Weak.Get()); }
		for (const auto& Weak : Room->GetGridCells())
		{
			if (auto* Cell = Weak.Get(); Cell && Cell->IsArmed() && Cell->IsSupply()) { AddContact(Cell, 74.f); }
		}
	}
	else if (auto* Boss = Room->GetBoss())
	{
		AddUnit(Boss);
		if (auto* Summons = Boss->FindComponentByClass<URLBossSummonComponent>())
		{
			for (const auto& Weak : Summons->GetMinions())
			{
				if (auto* Minion = Weak.Get(); Minion && Minion->GetOwner() == Boss) { AddUnit(Minion); }
			}
		}
	}
	Hits.Sort([](const FContact& A, const FContact& B) { return A.Along < B.Along; });
	for (const auto& Hit : Hits)
	{
		auto* Actor = Hit.Actor.Get();
		if (!Actor) { continue; }
		const FVector Point = Pos + Aim*Hit.Along;
		if (auto* Cell = Cast<ARLEnergyCanister>(Actor))
		{
			if (BeamHits.Contains(Cell) || !Cell->ReceiveBeam()) { continue; }
			BeamHits.Add(Cell);
		}
		else if (auto* Unit = Cast<ARLEnemyCharacter>(Actor); Unit && Unit->IsPoolActive())
		{
			auto* Shield = Unit->FindComponentByClass<URLEnemyShieldComponent>();
			const bool bRobot = Unit->IsA<ARLRobotBossCharacter>() || Unit->IsA<ARLRobotMinionCharacter>();
			if (bRobot && Unit->IsShieldEmitterActive())
			{
				if (Shield->IsGridRobot()) { Shield->HitRobotArmor(bReturnPerfect ? 6 : 3, Aim); }
				else { Shield->TryAbsorbReflectedProjectile(Aim); }
			}
			else
			{
				if (Unit->IsShieldEmitterActive()) { Shield->DisruptSupply(Aim); }
				const float Damage = bReturnPerfect ? (bRobot ? 2.f : Unit->FindComponentByClass<URLHealthComponent>()->GetCurrentHealth()) : 1.f;
				UGameplayStatics::ApplyDamage(Unit, Damage, Player->GetController(), Player, nullptr);
			}
		}
		else { continue; }
		// A lethal self-return can end the encounter and release the caster during damage callbacks.
		if (Phase != EPhase::Firing || !bBeamReturned) { return; }
		BeamHits.Add(Actor);
		ReturnImpacts.Add({Point, GetWorld()->GetRealTimeSeconds()});
		ReturnLife = .32f;
		UE_LOG(LogTemp, Display, TEXT("R05 pulse hit %s distance=%.0f perfect=%d"), *GetNameSafe(Actor), Hit.Along, bReturnPerfect);
		if (!bReturnPerfect && SweepStarted < 0.)
		{
			ReturnLimit = Hit.Along;
			bReturnStopped = true;
			break;
		}
	}
}

void URLBossLaserComponent::DrawReturnLight(float DeltaTime)
{
	ReturnLife = FMath::Max(0.f, ReturnLife - DeltaTime);
	if (!ReturnLight) { return; }
	ReturnLight->ClearInstances();
	if (ReturnLife <= 0.f) { ReturnImpacts.Reset(); return; }
	const double Now = GetWorld()->GetRealTimeSeconds();
	const float SinceRelease = Now - ReturnStartedAt - (bReturnPerfect ? .09f : .05f);
	const float Age = FMath::Clamp(SinceRelease/.30f, 0.f, 1.f);
	float Fade = FMath::Sqrt(1.f-Age);
	const FVector Axis = ReturnDirection;
	auto Stroke = [this, &Fade](FVector A, FVector B, float Size)
	{
		const FVector V = B-A;
		ReturnLight->AddInstance(FTransform(V.Rotation(), (A+B)*.5,
			FVector(V.Size()/100., Size*Fade/100., Size*Fade/100.)), true);
	};
	// Short asymmetric streaks travel out from the bat and the contact points.
	for (int32 I = 0; I < 12 && SinceRelease >= 0.f && Age < 1.f; ++I)
	{
		const float Sign = I%2 ? -1.f : 1.f;
		const float Speed = 100.f + (I*71)%135;
		const FVector Dir = Axis.RotateAngleAxis(Sign*(16.f + (I*37)%63), FVector::UpVector);
		const FVector Tip = ReturnStart + Axis*45.f + Dir*(45.f + Speed*Age);
		Stroke(Tip-Dir*(Speed*.25f*Fade), Tip, 4.f + I%4);
	}
	for (const FReturnImpact& Impact : ReturnImpacts)
	{
		const float HitAge = FMath::Clamp(float(Now-Impact.Time)/.24f, 0.f, 1.f);
		if (HitAge >= 1.f) { continue; }
		Fade = FMath::Sqrt(1.f-HitAge);
		for (int32 I = 0; I < 16; ++I)
		{
			const FVector Dir = Axis.RotateAngleAxis(I*22.5f + (I*13)%11, FVector::UpVector);
			const float Speed = (bReturnPerfect ? 170.f : 85.f) + (I*41)%70;
			const FVector Tip = Impact.Point + Dir*(18.f + HitAge*Speed);
			Stroke(Tip-Dir*(36.f*Fade), Tip, 5.f + I%3);
		}
	}
	ReturnLight->MarkRenderStateDirty();
}

void URLBossLaserComponent::BeginFiring()
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn) { Cancel(true); return; }
	if (auto* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>()) { Movement->SetFacingLocked(true); }
	Phase = EPhase::Firing;
	if (bHub)
	{
		UE_LOG(LogTemp, Display, TEXT("R05 volley=%d+%d"), HubGuards.Num() ? HubGuards[0].Shots : 0,
			HubGuards.Num() > 1 ? HubGuards[1].Shots : 0);
		ReleaseHubGuards();
		if (AimGuards <= 4)
		{
			// Allow a distant interception to cancel the split before the flank shots spawn.
			SplitDelay = FMath::Max(.35f, float(FVector::Dist2D(PlayerPawn->GetActorLocation(), LockedOrigin))/2400.f);
			SplitOrigin = LockedOrigin;
			SplitDirection = LockedDirection;
		}
	}
	if (bPractice)
	{
		LastShot = GetWorld()->GetTimeSeconds();
		SweepStart = LockedDirection;
		if (GuideLine) { GuideLine->SetVisibility(false); }
	}
	if (bPractice)
	{
		UpdateVisualOpacity(1.f);
		UE_LOG(LogTemp, Display, TEXT("R05 shot caster=%s sweep=%d follow=%d hot=%d bait=%d"),
			*GetNameSafe(GetOwner()), bSweeping, bReturnShot, bOverheat, bProvoked);
	}
	if (IsValid(ChargeAudio)) { ChargeAudio->Stop(); ChargeAudio = nullptr; }
	if (Settings->FireSound)
	{
		FireAudio = UGameplayStatics::SpawnSoundAttached(Settings->FireSound, Mesh, TEXT("laser"),
			FVector::ZeroVector, EAttachLocation::SnapToTarget, true,
			FMath::Clamp(Settings->FireVolume, 0.0f, 1.0f));
	}
	Head = 0.f;
	BeamRadius = FMath::Max(1.f, Settings->Width) * (bProvoked ? .65f : .5f);
	TravelLimit = TravelRange(LockedOrigin, LockedDirection);
	bReturnStopped = false;
	Decal->SetVisibility(false);
	Beam->SetVisibility(true);
	SetLaserProfile(Beam, BeamMaterialInstance, LockedOrigin, LockedOrigin+LockedDirection, BeamRadius, 0.f);
}

namespace RLLaserPulse
{
	constexpr float Length = 600.f;
	constexpr float Speed = 2400.f;
	constexpr float PerfectSpeed = 3200.f;
}

float URLBossLaserComponent::TravelRange(const FVector& Start, const FVector& Direction) const
{
	auto* Mode = GetWorld()->GetAuthGameMode();
	auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	const FBox2D Area = Room ? Room->GetProjectilePlayArea() : FBox2D(ForceInit);
	double Limit = Settings->Length;
	if (Area.bIsValid && Area.IsInside(FVector2D(Start)))
	{
		for (int32 I = 0; I < 2; ++I)
		{
			if (FMath::Abs(Direction[I]) < UE_SMALL_NUMBER) { continue; }
			const double Edge = Direction[I] > 0 ? Area.Max[I] : Area.Min[I];
			Limit = FMath::Min(Limit, (Edge-Start[I])/Direction[I]);
		}
	}
	return Limit;
}

void URLBossLaserComponent::CheckIncoming(const FVector& From, const FVector& To)
{
	auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	FVector End = To;
	bool bHit = false;
	if (Player && !bReturnChecked)
	{
		auto* Parry = Player->GetParryComponent();
		FVector Center = Player->GetActorLocation();
		Center.Z = From.Z;
		const FVector Near = FMath::ClosestPointOnSegment(Center, From, To);
		const double Gap = FVector::Dist(Near, Center);
		// Aim chooses the outgoing direction. A tail crossing the bat is never a second chance.
		if (bCanReturn && Parry && Parry->IsActive() && Gap <= Parry->GetReflectionRange() + BeamRadius &&
			FVector::DotProduct(Center-From, LockedDirection) >= 0.)
		{
			const FVector Aim = Player->GetActorForwardVector().GetSafeNormal2D();
			if (!Aim.IsNearlyZero() && Parry->TryParryLaser(Near, bReturnPerfect))
			{
				bReturnChecked = bBeamReturned = true;
				SplitDelay = -1.f;
				ReturnDirection = Aim;
				ReturnStart = End = Near;
				TurnAt = FVector::Dist2D(LockedOrigin, Near);
				ReturnLimit = TravelRange(Near, Aim);
				ReturnStartedAt = GetWorld()->GetRealTimeSeconds();
				if (bHub) { SweepPress = Parry->GetAimPressTime(); }
				ReturnLife = .32f;
				UE_LOG(LogTemp, Display, TEXT("R05 pulse turn distance=%.0f perfect=%d"), TurnAt, bReturnPerfect);
			}
		}
		if (!bBeamReturned && Gap <= BeamRadius + Player->GetSimpleCollisionRadius())
		{
			bReturnChecked = bHit = true;
		}
	}
	if (bPractice) { ResolvePracticeBeam(From, End, BeamRadius); }
	if (bHit && IsValid(Player) && Phase == EPhase::Firing)
	{
		Player->TryRewardPerfectDodge(Settings->Damage);
		UGameplayStatics::ApplyDamage(Player, FMath::Max(0.f, Settings->Damage),
			Cast<APawn>(GetOwner())->GetController(), GetOwner(), nullptr);
	}
}

void URLBossLaserComponent::CutSupplyLines(TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Members,
	float Reach, float HalfWidth)
{
	if (!bLinked) { return; }
	FVector Hub = GetOwner()->GetActorLocation();
	Hub.Z = ReturnStart.Z;
	const FVector Tip = ReturnStart + ReturnDirection * Reach;
	bool bCut = false;
	for (const auto& Weak : Members)
	{
		auto* Guard = Weak.Get();
		if (!Guard || Guard == GetOwner() || !Guard->IsPoolActive() || SeveredGuards.Contains(Weak)) { continue; }
		FVector End = Guard->GetActorLocation();
		End.Z = Hub.Z;
		// The shared socket is inside the hub. A shot through it must not cut every cable.
		const FVector Socket = Hub + (End - Hub).GetSafeNormal2D() * 185.f;
		FVector BeamPoint, WirePoint;
		FMath::SegmentDistToSegmentSafe(ReturnStart, Tip, Socket, End, BeamPoint, WirePoint);
		if (FVector::DistSquared(BeamPoint, WirePoint) > FMath::Square(HalfWidth)) { continue; }
		SeveredGuards.Add(Weak);
		LastCutPoint = WirePoint;
		Guard->FindComponentByClass<URLEnemyShieldComponent>()->DisruptSupply(ReturnDirection);
		ReturnImpacts.Add({WirePoint, GetWorld()->GetRealTimeSeconds()});
		ReturnLife = .32f;
		bCut = true;
		UE_LOG(LogTemp, Display, TEXT("R05 supply cut %s total=%d"), *Guard->GetName(), SeveredGuards.Num());
	}
	if (bCut)
	{
		RefreshLinesAt = 0.;
		UpdateHub(Members);
	}
}

bool URLBossLaserComponent::UpdatePlayerSweep()
{
	auto* Player = Cast<ARLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const auto* Parry = Player ? Player->GetParryComponent() : nullptr;
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bSamePress = Parry && Parry->GetAimPressTime() == SweepPress;
	if (SweepStarted < 0.)
	{
		if (!bSamePress) { SweepPress = -1.; return false; }
		if (!Parry->IsHoldingAimInput() || Now - ReturnStartedAt < (bReturnPerfect ? .09 : .05))
		{
			return false;
		}
		SweepStarted = Now;
		SweepAxis = ReturnDirection;
		SweepAngle = 0.f;
		Beam->SetVisibility(false);
		UE_LOG(LogTemp, Display, TEXT("R05 player sweep perfect=%d"), bReturnPerfect);
	}
	const double Age = Now - SweepStarted;
	if (!bSamePress || Age >= (bReturnPerfect ? .9 : .5))
	{
		UE_LOG(LogTemp, Display, TEXT("R05 sweep end age=%.3f angle=%.1f hits=%d"), Age, SweepAngle, BeamHits.Num());
		ReturnRay->SetVisibility(false);
		FinishPracticeShot();
		return true;
	}

	const float HalfArc = bReturnPerfect ? 90.f : 45.f;
	const float Desired = FMath::FindDeltaAngleDegrees(float(SweepAxis.Rotation().Yaw), float(Player->GetControlRotation().Yaw));
	const float Angle = FMath::Clamp(Desired, -HalfArc, HalfArc);
	const float HalfWidth = BeamRadius * (bReturnPerfect ? 1.8f : 1.3f);
	const FVector Center(Player->GetActorLocation().X, Player->GetActorLocation().Y, ReturnStart.Z);
	auto* Mode = GetWorld()->GetAuthGameMode();
	auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	// Sample the swept arc so a fast mouse flick cannot skip thin wires.
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Abs(Angle - SweepAngle) / 2.f));
	const float Length = FMath::Lerp(Head, Settings->Length, FMath::Clamp(float(Age / .12), 0.f, 1.f));
	float Reach = 0.f;
	for (int32 I = 1; I <= Steps; ++I)
	{
		ReturnDirection = SweepAxis.RotateAngleAxis(FMath::Lerp(SweepAngle, Angle, float(I)/Steps), FVector::UpVector);
		ReturnStart = Center + ReturnDirection * 75.f;
		Reach = FMath::Min(Length, TravelRange(ReturnStart, ReturnDirection));
		if (Room && bLinked) { CutSupplyLines(Room->GetApproachEnemies(), Reach, HalfWidth); }
		ResolveLaserReturn(0.f, Reach);
		if (Phase != EPhase::Firing || !bBeamReturned) { return true; }
	}
	SweepAngle = Angle;
	ReturnRay->SetVisibility(true);
	SetLaserProfile(ReturnRay, ReturnMaterial, ReturnStart, ReturnStart + ReturnDirection * Reach, HalfWidth, 1.f, 1.f);
	return true;
}

void URLBossLaserComponent::AdvanceReturn(float Distance)
{
	const float Old = Head;
	Head += Distance;
	if (!bReturnStopped && Old < ReturnLimit)
	{
		ResolveLaserReturn(Old, FMath::Min(Head, ReturnLimit));
		if (Phase != EPhase::Firing || !bBeamReturned) { return; }
	}
	// Both segments share one length budget, including shots parried near the muzzle.
	const float Tail = Head - RLLaserPulse::Length;
	const float InLength = FMath::Clamp(-Tail, 0.f, TurnAt);
	Beam->SetVisibility(InLength > 0.f);
	if (InLength > 0.f)
	{
		SetLaserProfile(Beam, BeamMaterialInstance, ReturnStart-LockedDirection*InLength, ReturnStart, BeamRadius, 0.f, -1.f);
	}
	const float OutBegin = FMath::Max(0.f, Tail);
	const float OutEnd = FMath::Min(Head, ReturnLimit);
	if (ReturnRay)
	{
		ReturnRay->SetVisibility(OutEnd > OutBegin);
		if (OutEnd > OutBegin)
		{
			SetLaserProfile(ReturnRay, ReturnMaterial, ReturnStart+ReturnDirection*OutBegin,
				ReturnStart+ReturnDirection*OutEnd, BeamRadius*(bReturnPerfect ? 1.8f : 1.3f), 1.f,
				1.f - FMath::SmoothStep(0.f, 95.f, OutBegin));
		}
	}
}

void URLBossLaserComponent::AdvancePulse(float DeltaTime)
{
	using namespace RLLaserPulse;
	if (bBeamReturned && SweepPress >= 0. && UpdatePlayerSweep()) { return; }
	if (bBeamReturned) { AdvanceReturn(DeltaTime*(bReturnPerfect ? PerfectSpeed : Speed)); }
	else
	{
		const float Previous = Head;
		Head += DeltaTime*Speed;
		// Subdivide only the rotating shot so its tip follows the arc at low frame rates.
		const int32 Steps = bSweeping ? FMath::Max(1, FMath::CeilToInt((Head-Previous)/40.f)) : 1;
		FVector From = LockedOrigin + LockedDirection*FMath::Min(Previous,TravelLimit);
		for (int32 I=1; I<=Steps && !bBeamReturned && Previous < TravelLimit; ++I)
		{
			const float Next = FMath::Lerp(Previous, Head, float(I)/Steps);
			if (bSweeping)
			{
				LockedDirection = SweepStart.RotateAngleAxis(52.f*FMath::Min(1.f, Next/(Speed*1.65f)), FVector::UpVector);
				TravelLimit = TravelRange(LockedOrigin, LockedDirection);
			}
			const FVector To = LockedOrigin + LockedDirection*FMath::Min(Next,TravelLimit);
			CheckIncoming(From, To);
			if (Phase != EPhase::Firing) { return; }
			From = To;
			if (Next >= TravelLimit) { break; }
		}
		if (bBeamReturned)
		{
			const float Carry = FMath::Max(0.f, Head-TurnAt);
			Head = 0.f;
			AdvanceReturn(Carry*(bReturnPerfect ? PerfectSpeed/Speed : 1.f));
		}
		else
		{
			const float Tail = FMath::Max(0.f,Head-Length);
			const float Tip = FMath::Min(Head,TravelLimit);
			if (Tip > Tail)
			{
				SetLaserProfile(Beam, BeamMaterialInstance, LockedOrigin+LockedDirection*Tail,
					LockedOrigin+LockedDirection*Tip, BeamRadius, 0.f);
			}
			else { Beam->SetVisibility(false); }
		}
	}
	if (Phase != EPhase::Firing || Head < (bBeamReturned ? ReturnLimit : TravelLimit) + Length) { return; }
	if (bPractice) { FinishPracticeShot(); }
	else { Cancel(true); }
}

void URLBossLaserComponent::UpdateWarning()
{
	const FVector Origin = LockedOrigin;
	const FVector End = Origin + LockedDirection * FMath::Max(1.0f, Settings->Length);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BossLaser), false, GetOwner());
	const float Length = FVector::Dist(Origin, End);
	const float Width = FMath::Max(1.0f, Settings->Width) * (bProvoked ? 1.3f : 1.f);
	if (GuideTint && IsPreparing() && (bProvoked || bSweeping))
	{
		// A moving ray previews the sweep direction while the decal marks its start.
		const float Angle = bSweeping ? 52.f * FMath::Frac((Windup()-Remaining) * 1.5f) : 0.f;
		const FVector Ray = LockedDirection.RotateAngleAxis(Angle, FVector::UpVector);
		GuideTint->SetVectorParameterValue(TEXT("ProjectileColor"), bProvoked ? FLinearColor(1,.8f,.02f) : FLinearColor(1,.2f,.025f));
		GuideTint->SetScalarParameterValue(TEXT("EmissiveIntensity"), 3.f);
		GuideLine->SetWorldTransform(FTransform(Ray.Rotation(), Origin + Ray * (Length*.5f), FVector(Length/100.f,.09f,.07f)));
		GuideLine->SetVisibility(true);
	}
	SetLaserProfile(Beam, BeamMaterialInstance, Origin, End, Width*.5f,
		IsPreparing() ? (bFlashCue ? -1.f : -2.f) : 0.f);
	FHitResult FloorHit;
	FVector FloorCenter = (Origin + End) * 0.5f;
	// A piercing beam's midpoint can lie beyond the arena floor. Probe beneath
	// the caster instead, so the warning is still projected during preparation.
	const FVector FloorProbe = GetOwner()->GetActorLocation();
	const auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	FloorCenter.Z = FloorProbe.Z - (Enemy ? Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.0f) + 30.0f;
	if (GetWorld()->LineTraceSingleByChannel(FloorHit, FloorProbe + FVector(0,0,100), FloorProbe - FVector(0,0,2000), ECC_WorldStatic, Query))
	{
		FloorCenter.Z = FloorHit.ImpactPoint.Z + 30.0f;
	}
	Decal->SetWorldLocation(FloorCenter);
	Decal->SetWorldRotation(FRotator(-90.0f, LockedDirection.Rotation().Yaw, 0.0f));
	Decal->DecalSize = FVector(64.0f, Width * 0.5f, FMath::Max(1.0f, Length) * 0.5f);
}

void URLBossLaserComponent::ResolvePracticeBeam(const FVector& Origin, const FVector& End, float HalfWidth)
{
	auto* Mode = GetWorld()->GetAuthGameMode();
	auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (!Room) { return; }
	auto Inside = [&](FVector Point, float Radius)
	{
		Point.Z = Origin.Z;
		return FVector::DistSquared(Point, FMath::ClosestPointOnSegment(Point, Origin, End)) <= FMath::Square(HalfWidth + Radius);
	};
	int32 Units = 0, Cells = 0;
	for (const auto& Member : Room->GetApproachEnemies())
	{
		auto* Target = Member.Get();
		if (!Target || Target == GetOwner() || !Target->IsPoolActive() || Target->IsSpawning()) { continue; }
		if (!Inside(Target->GetActorLocation(), Target->IsShieldEmitterActive() ? 98.f : Target->GetSimpleCollisionRadius())) { continue; }
		if (BeamHits.Contains(Target)) { continue; }
		BeamHits.Add(Target);
		if (Target->IsShieldEmitterActive())
		{
			auto* Shield = Target->FindComponentByClass<URLEnemyShieldComponent>();
			if (Shield->IsGridRobot()) { Shield->HitRobotArmor(3, LockedDirection); }
			else { Shield->DisruptSupply(LockedDirection); }
		}
		else
		{
			UGameplayStatics::ApplyDamage(Target, 1.f, nullptr, GetOwner(), nullptr);
		}
		++Units;
	}
	for (const auto& Weak : Room->GetGridCells())
	{
		if (auto* Cell = Weak.Get(); Cell && !BeamHits.Contains(Cell) && Inside(Cell->GetActorLocation(), 74.f) && Cell->ReceiveBeam())
		{
			BeamHits.Add(Cell);
			++Cells;
		}
	}
	if (!Units && !Cells) { return; }
	UE_LOG(LogTemp, Display, TEXT("R05 beam caster=%s units=%d cells=%d"), *GetNameSafe(GetOwner()), Units, Cells);
}

void URLBossLaserComponent::UpdateVisualOpacity(float Opacity)
{
	if (BeamMaterialInstance) { BeamMaterialInstance->SetScalarParameterValue(TEXT("LaserOpacity"), Opacity); }
	if (DecalMaterialInstance) { DecalMaterialInstance->SetScalarParameterValue(TEXT("LaserOpacity"), Opacity); }
}

void URLBossLaserComponent::BeginFadeOut()
{
	if (Settings->FadeOutDuration <= 0.0f) { Cancel(true); return; }
	Phase = EPhase::Fading;
	Remaining = Settings->FadeOutDuration;
	// Keep the final geometry frozen; fading is visual-only and never applies damage.
}

void URLBossLaserComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Enemy || !Enemy->IsPoolActive() || (Enemy->IsSpawning() && !bOpeningPreparationQueued))
	{
		Cancel();
		return;
	}
	if (Enemy->IsSpawning()) { return; }
	const auto* Overload = GetOwner()->FindComponentByClass<URLBossOverloadComponent>();
	if (Overload && Overload->WantsOverload()) { return; }
	const auto* Charge = GetOwner()->FindComponentByClass<URLBossChargeComponent>();
	if (Charge && Charge->IsActive()) { return; }
	Remaining -= FMath::Max(0.0f, DeltaTime);
	if (ReturnLife > 0.f) { DrawReturnLight(DeltaTime); }
	if (bPractice)
	{
		if (SplitDelay >= 0.f && (SplitDelay -= DeltaTime) <= 0.f)
		{
			SplitDelay = -1.f;
			const int32 Fired = Enemy->FindComponentByClass<URLEnemyAttackComponent>()->FireBeamFlankShots(
				SplitOrigin, SplitDirection, Settings->Length);
			UE_LOG(LogTemp, Display, TEXT("R05 flank=%d"), Fired);
		}
		if (Cooling > 0.f)
		{
			Cooling = FMath::Max(0.f, Cooling - DeltaTime);
			if (Cooling <= .5f) { Enemy->FindComponentByClass<URLEnemyShieldComponent>()->SetCooling(false); }
			if (Cooling <= 0.f && IsLastGridUnit(Enemy) && !bOverheat)
			{
				Enemy->FindComponentByClass<URLEnemyAttackComponent>()->Fire();
			}
		}
		UpdatePanels();
		if (Cooling > 0.f) { return; }
	}
	if (bVulnerable && Remaining <= (bInheritedShot ? .6f : 0.f))
	{
		bVulnerable = false;
		Enemy->SetShieldEmitter(true);
	}
	if (Phase == EPhase::Waiting)
	{
		if (bOpeningPreparationQueued)
		{
			if (const APawn* Target = UGameplayStatics::GetPlayerPawn(this, 0); IsValid(Target) && !HasActivePeerLaser())
			{
				bOpeningPreparationQueued = false;
				BeginPreparation();
			}
		}
		else if (!bBeatControlled && Remaining <= 0.0f && !HasActivePeerLaser()) { BeginPreparation(); }
	}
	else if (Phase == EPhase::Preparing)
	{
		if (bHub) { TickHubVolley(); }
		// Practice robots allow a longer sidestep after lock.
		UpdatePreparationPreview();
		if (Phase == EPhase::Preparing && Remaining <= 0.0f) { BeginFiring(); }
	}
	else if (Phase == EPhase::Firing)
	{
		AdvancePulse(DeltaTime);
	}
	else if (Phase == EPhase::Fading)
	{
		if (Remaining <= 0.0f) { Cancel(true); }
		else { UpdateVisualOpacity(FMath::Clamp(Remaining / Settings->FadeOutDuration, 0.0f, 1.0f)); }
	}
}

void URLBossLaserComponent::ResetPractice()
{
	if (bPractice && PreviousHealth > 0.f)
	{
		GetOwner()->FindComponentByClass<URLHealthComponent>()->SetMaxHealth(PreviousHealth);
	}
	if (SupplyLines) { SupplyLines->ClearInstances(); }
	ReleaseHubGuards();
	if (ReturnLight) { ReturnLight->ClearInstances(); ReturnRay->SetVisibility(false); }
	ReturnLife = 0.f;
	ReturnImpacts.Reset();
	bBeamReturned = bFlashCue = false;
	GuardCursor = 0;
	SplitDelay = -1.f;
	bHub = bLinked = false;
	SeveredGuards.Reset();
	SweepPress = SweepStarted = -1.;
	RefreshLinesAt = 0.;
	if (Panels) { Panels->ClearInstances(); }
	PanelState = INDEX_NONE;
	PreviousHealth = Cooling = 0.f;
	HubTripTime = -10.;
	TransferTime = -10.;
	bGridChain = bInheritedShot = bAlternate = false;
	Modules = LastInherited = 0;
	bPractice = bDouble = bSweepRole = bSweepEnabled = bSweeping = false;
	bReturnShot = bProvoked = bOverheat = bVulnerable = false;
	LastShot = -100.;
	BeamHits.Reset();
	if (GuideLine) { GuideLine->SetVisibility(false); }
}

void URLBossLaserComponent::UpdateHub(TConstArrayView<TWeakObjectPtr<ARLEnemyCharacter>> Members)
{
	if (!bLinked || Members.Num() < 2) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bRefresh = SupplyLines && Now >= RefreshLinesAt;
	if (bRefresh)
	{
		RefreshLinesAt = Now + .1;
		SupplyLines->ClearInstances();
	}
	bool bPowered = false;
	const FVector Center = GetOwner()->GetActorLocation() - FVector(0, 0, GetOwner()->GetSimpleCollisionHalfHeight() - 122.f);
	for (const auto& Weak : Members)
	{
		const auto* Guard = Weak.Get();
		if (!Guard || Guard == GetOwner() || !Guard->IsPoolActive() || SeveredGuards.Contains(Weak)) { continue; }
		bPowered = true;
		if (!bRefresh) { continue; }
		const FVector Delta = Guard->GetActorLocation() - Center;
		SupplyLines->AddInstance(FTransform(Delta.Rotation(), Center + Delta*.5f,
			FVector(Delta.Size()/100.f,.08f,.08f)), true);
	}
	if (bPowered) { return; }
	if (SupplyLines) { SupplyLines->ClearInstances(); }
	bLinked = false;
	bDouble = true;
	auto* Armor = GetOwner()->FindComponentByClass<URLEnemyShieldComponent>();
	Armor->LockHub(false);
	if (!SeveredGuards.IsEmpty())
	{
		HubTripTime = Now;
		Armor->HitRobotArmor(6, ReturnDirection);
		BeamHits.Add(GetOwner());
		bDouble = false;
		UE_LOG(LogTemp, Display, TEXT("R05 hub overload after supply cuts"));
	}
	if (Phase == EPhase::Waiting) { Remaining = FMath::Min(Remaining, .55f); }
	UE_LOG(LogTemp, Display, TEXT("R05 hub disconnected, double laser enabled"));
}

void URLBossLaserComponent::AdvanceGrid(bool bEmergency, bool bEnableSweep, bool bFinal)
{
	bDouble |= bEmergency;
	bSweepEnabled |= bEnableSweep;
	if (bFinal && !bOverheat && Phase == EPhase::Waiting) { Remaining = FMath::Min(Remaining, 2.f); }
	bOverheat |= bFinal;
}

void URLBossLaserComponent::FinishPracticeShot()
{
	if (bHub && !bBeamReturned && AimGuards >= 3 && AimGuards <= 4)
	{
		const bool bRing = GetOwner()->FindComponentByClass<URLEnemyAttackComponent>()->FireStandaloneRing();
		UE_LOG(LogTemp, Display, TEXT("R05 hub ring=%d"), bRing);
	}
	if (bDouble && !bReturnShot && !bSweeping && (bHub || bGridChain || !IsLastGridUnit(GetOwner())))
	{
		bReturnShot = true;
		GetOwner()->FindComponentByClass<URLEnemyMovementComponent>()->SetFacingLocked(false);
		BeginPreparation();
		return;
	}
	if (bLinked)
	{
		Cancel(false);
		Remaining = 1.25f;
		return;
	}
	Cancel(true);
	auto* Armor = GetOwner()->FindComponentByClass<URLEnemyShieldComponent>();
	if (bGridChain)
	{
		bAlternate = !bInheritedShot;
		if (bInheritedShot) { Remaining *= 1.3f; }
	}
	if (!bOverheat)
	{
		Cooling = 2.3f;
		Armor->SetCooling(true);
		GetOwner()->FindComponentByClass<URLEnemyAttackComponent>()->PauseAutoFire(Cooling);
		UE_LOG(LogTemp, Display, TEXT("R05 cooling %s layers=%d"), *GetNameSafe(GetOwner()), Armor->RobotLayers());
	}
	if (bOverheat)
	{
		auto* Shield = GetOwner()->FindComponentByClass<URLEnemyShieldComponent>();
		if (Shield->IsEmitterActive())
		{
			Shield->SetEmitter(false);
			UE_LOG(LogTemp, Display, TEXT("R05 overheat exposed %s"), *GetNameSafe(GetOwner()));
			bVulnerable = true;
		}
	}
}

void URLBossLaserComponent::QueueOpeningPreparation(const AActor* Marker, UMaterialInterface* Guide)
{
	ResetPractice();
	bHub = bLinked = Marker && Marker->ActorHasTag(TEXT("RL.LaserHub"));
	if (bHub && !SupplyLines && Guide && Beam)
	{
		SupplyLines = NewObject<UInstancedStaticMeshComponent>(GetOwner());
		SupplyLines->SetupAttachment(GetOwner()->GetRootComponent());
		SupplyLines->SetAbsolute(true, true, true);
		SupplyLines->SetStaticMesh(Beam->GetStaticMesh());
		SupplyLines->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SupplyLines->SetCanEverAffectNavigation(false);
		SupplyLines->SetCastShadow(false);
		SupplyLines->RegisterComponent();
		if (auto* Light = SupplyLines->CreateDynamicMaterialInstance(0, Guide))
		{
			Light->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(1.f,.55f,.04f));
			Light->SetScalarParameterValue(TEXT("EmissiveIntensity"), .9f);
		}
	}
	bDouble = Marker && Marker->ActorHasTag(TEXT("RL.Double"));
	bSweepRole = Marker && Marker->ActorHasTag(TEXT("RL.Sweep"));
	bGridChain = Marker && Marker->ActorHasTag(TEXT("GridChainRobotSpawn"));
	Native = Pattern = bSweepRole ? EModule::Sweep : bDouble ? EModule::Double : EModule::Basic;
	Modules = uint8(Native);
	PreviousHealth = GetOwner()->FindComponentByClass<URLHealthComponent>()->GetMaxHealth();
	if (!Panels && Guide && Beam)
	{
		Panels = NewObject<UInstancedStaticMeshComponent>(GetOwner());
		Panels->SetupAttachment(GetOwner()->GetRootComponent());
		Panels->SetStaticMesh(Beam->GetStaticMesh());
		Panels->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Panels->SetCanEverAffectNavigation(false);
		Panels->SetCastShadow(false);
		Panels->SetReceivesDecals(false);
		Panels->RegisterComponent();
		PanelMaterial = Panels->CreateDynamicMaterialInstance(0, Guide);
	}
	if (!GuideLine && Guide && Beam)
	{
		GuideLine = NewObject<UStaticMeshComponent>(GetOwner());
		GuideLine->SetupAttachment(GetOwner()->GetRootComponent());
		GuideLine->SetStaticMesh(Beam->GetStaticMesh());
		GuideLine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GuideLine->SetCastShadow(false);
		GuideLine->SetCanEverAffectNavigation(false);
		GuideLine->SetVisibility(false);
		GuideLine->RegisterComponent();
		GuideTint = GuideLine->CreateDynamicMaterialInstance(0, Guide);
	}
	bPractice = true;
	bOpeningPreparationQueued = IsComponentTickEnabled() && Phase == EPhase::Waiting;
}

bool URLBossLaserComponent::TryPrepareOnBeat()
{
	const auto* Enemy = Cast<ARLEnemyCharacter>(GetOwner());
	const auto* Overload = GetOwner()->FindComponentByClass<URLBossOverloadComponent>();
	const auto* Charge = GetOwner()->FindComponentByClass<URLBossChargeComponent>();
	if (!bBeatControlled || !IsComponentTickEnabled() || !Enemy || !Enemy->IsPoolActive() ||
		Enemy->IsSpawning() || Phase != EPhase::Waiting ||
		(Overload && Overload->WantsOverload()) || (Charge && Charge->IsActive()))
	{
		return false;
	}
	BeginPreparation();
	return true;
}

bool URLBossLaserComponent::HasActivePeerLaser() const
{
	if (!bSerializeWithPeers || !GetWorld()) { return false; }
	if (bPractice)
	{
		auto* Mode = GetWorld()->GetAuthGameMode();
		const auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
		if (!Room) { return false; }
		const double Now = GetWorld()->GetTimeSeconds();
		int32 Busy = 0;
		for (const auto& Weak : Room->GetApproachEnemies())
		{
			auto* Unit = Weak.Get();
			if (!Unit || Unit == GetOwner() || !Unit->IsPoolActive()) { continue; }
			const auto* Peer = Unit->FindComponentByClass<URLBossLaserComponent>();
			if (!Peer || !Peer->bPractice) { continue; }
			if (Peer->Phase == EPhase::Waiting)
			{
				if (Peer->NextPattern() == EModule::Sweep && Peer->Remaining <= 0.f && NextPattern() != EModule::Sweep) { return true; }
				continue;
			}
			if (Peer->bSweeping || NextPattern() == EModule::Sweep || ++Busy >= 2) { return true; }
			if ((bGridChain ? NextPattern() == EModule::Double : bDouble) && Peer->bDouble) { return true; }
			// Keep the following shot clear of both halves of a double.
			if (Peer->IsPreparing() && Peer->Remaining > Windup() - 1.25f) { return true; }
			if (Peer->bDouble && !Peer->bReturnShot) { return true; }
			if (Now - Peer->LastShot + Windup() < 1.25) { return true; }
		}
		return false;
	}
	for (TActorIterator<ARLEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == GetOwner() || !It->IsPoolActive() || It->IsSpawning()) { continue; }
		const auto* Peer = It->FindComponentByClass<URLBossLaserComponent>();
		if (Peer && Peer->bSerializeWithPeers && (Peer->IsPreparing() || Peer->IsFiring() || Peer->IsFading())) { return true; }
	}
	return false;
}

void URLBossLaserComponent::Cancel(bool bResumeCombat)
{
	StopLaserAudio();
	if (!bResumeCombat && ReturnLight)
	{
		ReturnLight->ClearInstances();
		ReturnRay->SetVisibility(false);
		ReturnLife = 0.f;
	}
	ReleaseHubGuards();
	const bool bWasActive = Phase != EPhase::Waiting;
	Phase = EPhase::Waiting;
	bAimLocked = false;
	bOpeningPreparationQueued = false;
	bReturnShot = bProvoked = bSweeping = false;
	if (GuideLine) { GuideLine->SetVisibility(false); }
	Remaining = bPractice ? (bOverheat ? 2.f : 3.5f) : (Settings ? FMath::Max(0.1f, Settings->Cooldown) : 10.0f);
	if (ReturnRay) { ReturnRay->SetVisibility(false); }
	UpdateVisualOpacity(1.0f);
	UpdateDecalProgress(0.0f);
	if (Beam) { Beam->SetVisibility(false); }
	if (Decal) { Decal->SetVisibility(false); }
	if (!bWasActive) { return; }
	if (auto* Movement = GetOwner()->FindComponentByClass<URLEnemyMovementComponent>())
	{
		Movement->SetFacingLocked(false);
		if (bResumeCombat && !bHub) { Movement->SetTutorialMovementLocked(false); }
	}
	if (bResumeCombat)
	{
		if (auto* Attack = GetOwner()->FindComponentByClass<URLEnemyAttackComponent>()) { Attack->StartFiring(); }
	}
}

URLBossLaserComponent::EModule URLBossLaserComponent::NextPattern() const
{
	if (!bGridChain) { return bDouble ? EModule::Double : EModule::Basic; }
	if (bAlternate)
	{
		for (int32 Step = 1; Step <= 3; ++Step)
		{
			const uint8 Bit = 1 << ((LastInherited + Step) % 3);
			if ((Modules & Bit) && Bit != uint8(Native) && (Bit != uint8(EModule::Sweep) || bSweepEnabled))
			{
				return EModule(Bit);
			}
		}
	}
	return Native == EModule::Sweep && !bSweepEnabled ? EModule::Basic : Native;
}

void URLBossLaserComponent::PassModules()
{
	if (!bGridChain) { return; }
	const auto* Mode = GetWorld()->GetAuthGameMode();
	const auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (!Room) { return; }
	URLBossLaserComponent* Receiver = nullptr;
	for (const auto& Weak : Room->GetApproachEnemies())
	{
		auto* Unit = Weak.Get();
		if (!Unit || Unit == GetOwner() || !Unit->IsPoolActive()) { continue; }
		auto* Candidate = Unit->FindComponentByClass<URLBossLaserComponent>();
		if (!Candidate || !Candidate->bGridChain) { continue; }
		if (!Receiver || Unit->GetSquaredDistanceTo(GetOwner()) < Receiver->GetOwner()->GetSquaredDistanceTo(GetOwner()))
		{
			Receiver = Candidate;
		}
	}
	if (!Receiver) { return; }
	Receiver->Modules |= Modules;
	Receiver->bAlternate = true;
	Receiver->TransferOrigin = GetOwner()->GetActorLocation();
	Receiver->TransferTime = GetWorld()->GetTimeSeconds();
	UE_LOG(LogTemp, Display, TEXT("R05 inheritance %s mask=%d"), *GetNameSafe(Receiver->GetOwner()), Receiver->Modules);
}

float URLBossLaserComponent::GetShutdownAge() const
{
	if (!bPractice) { return -1.f; }
	// A severed hub trips before the held beam ends. Don't replay the recoil on cooldown.
	if (HubTripTime >= 0.)
	{
		const float Age = float(GetWorld()->GetTimeSeconds() - HubTripTime);
		if (Age < 1.f && Cooling <= 0.f) { return Age; }
		if (Cooling > 0.f && Age < 3.4f) { return FMath::Max(FMath::Min(Age, 1.4f), 2.3f - Cooling); }
	}
	return Cooling > 0.f ? 2.3f - Cooling : -1.f;
}

void URLBossLaserComponent::UpdatePanels()
{
	if (!PanelMaterial || !Panels) { return; }
	const auto* Shield = GetOwner()->FindComponentByClass<URLEnemyShieldComponent>();
	const int32 Count = !bLinked && Shield->IsEmitterActive() ? Shield->RobotLayers() : 0;
	const float Travel = (GetWorld()->GetTimeSeconds() - TransferTime) / .65f;
	const float Age = GetShutdownAge();
	const bool bVent = Cooling > .5f || (Age >= 0.f && Cooling <= 0.f);
	const int32 Key = Count + Modules * 8;
	if (Age < 0.f && Travel >= 1.f && PanelState == Key) { return; }
	PanelState = Age >= 0.f || Travel < 1.f ? INDEX_NONE : Key;
	PanelMaterial->SetVectorParameterValue(TEXT("ProjectileColor"), bVent ? FLinearColor(1.f,.34f,.02f) : FLinearColor(.04f,.8f,1.f));
	PanelMaterial->SetScalarParameterValue(TEXT("EmissiveIntensity"), bVent ? 3.f + 1.5f * FMath::Sin(Cooling*23.f) : 1.65f);
	TArray<FTransform, TInlineAllocator<64>> Shapes;
	auto Line = [&Shapes](FVector A, FVector B, float Thickness)
	{
		Shapes.Emplace((B-A).Rotation(), (A+B)*.5f, FVector(FVector::Distance(A,B),Thickness,Thickness)/100.f);
	};
	const float Open = Age < 0.f ? 0.f : FMath::SmoothStep(0.f,.24f,Age) * FMath::SmoothStep(0.f,.5f,Cooling);
	const float Orbit = Shield->GetShieldRadius() * .80f;
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector Axis = FVector::ForwardVector.RotateAngleAxis(60.f*I, FVector::UpVector);
		const FVector Center = Axis*(Orbit + 16.f*Open) + FVector(0,0,58);
		FVector Vertex = Axis * 19.f;
		for (int32 J = 0; J < 6; ++J)
		{
			const FVector Next = Vertex.RotateAngleAxis(60.f, FVector::UpVector);
			Line(Center+Vertex, Center+Next, 3.6f);
			Vertex = Next;
		}
	}
	for (int32 I=0; I<3; ++I)
	{
		if (!(Modules & (1 << I)) || (1 << I) == uint8(Native)) { continue; }
		const FVector P(-32, (I-1)*35, 90);
		if (I == 2)
		{
			Line(P+FVector(-12,-10,0), P+FVector(12,0,0), 5.f);
			Line(P+FVector(12,0,0), P+FVector(-12,10,0), 5.f);
		}
		else
		{
			for (int32 N=0; N<=I; ++N) { Line(P+FVector(-12,N*10,0), P+FVector(12,N*10,0), 5.f); }
		}
	}
	if (bVent)
	{
		const FTransform& Frame = Panels->GetComponentTransform();
		const auto Joint = [&](FName Name)
		{
			return Frame.InverseTransformPosition(Mesh->GetSocketLocation(Name));
		};
		const FVector Core = Joint(TEXT("head_0")) + FVector(0,0,35);
		const float TripAge = float(GetWorld()->GetTimeSeconds() - HubTripTime);
		if (TripAge < .23f)
		{
			const FVector Cut = Frame.InverseTransformPosition(LastCutPoint);
			const float T = FMath::Clamp(TripAge / .18f, 0.f, 1.f);
			Line(FMath::Lerp(Cut, Core, T*T), FMath::Lerp(Cut, Core, FMath::Min(1.f, T*T+.23f)), 10.f);
		}
		// A short electrical discharge above the chassis, never a floor damage ring.
		const float Burst = (Age - .13f) / .32f;
		if (Burst > 0.f && Burst < 1.f)
		{
			for (int32 I=0; I<9; ++I)
			{
				const FVector Axis = FVector::ForwardVector.RotateAngleAxis(I*40.f + (I%3)*7.f, FVector::UpVector);
				const FVector Side(-Axis.Y, Axis.X, 0);
				const FVector Tip = Core + Axis*(60.f + (135.f + I%4*13.f)*FMath::Sqrt(Burst));
				const FVector Kink = Tip - Axis*38.f + Side*(I%2 ? 14.f : -14.f);
				Line(Tip, Kink, 5.f*(1.f-Burst));
				Line(Kink, Tip-Axis*82.f, 7.f*(1.f-Burst));
			}
		}
		// Staggered arcs across both shoulders while the gun is disabled.
		for (int32 Side : {-1, 1})
		{
			const float P = FMath::Frac(Age*3.2f + Side*.22f);
			if (P > .62f) { continue; }
			const FVector A = Joint(Side > 0 ? TEXT("armr_9") : TEXT("arml_6")) + FVector(0,0,28);
			const FVector B = Joint(Side > 0 ? TEXT("armr_001_8") : TEXT("arml_001_5")) + FVector(0,Side*12,26);
			const FVector K = (A+B)*.5 + FVector(15.f*FMath::Sin(Age*100.f),0,16);
			Line(A,K,4.f);
			Line(K,B,3.f);
		}
		for (int32 I=0; I<10; ++I)
		{
			const float T = FMath::Frac((2.3f-Cooling)*1.9f + I*.21f);
			const FVector P = Core + FVector(-30.f - T*30.f, (I%2 ? 1.f : -1.f)*(42.f+T*28.f), T*72.f);
			Line(P, P+FVector(-6,0,10), 6.f*(1.f-T)+1.f);
		}
	}
	if (Travel < 1.f)
	{
		const FVector Source = GetOwner()->GetActorTransform().InverseTransformPosition(TransferOrigin);
		for (int32 I=0; I<6; ++I)
		{
			const FVector P = FMath::Lerp(Source, FVector::ZeroVector, FMath::Max(0.f, Travel-I*.035f)) + FVector(0,0,80);
			Line(P,P+FVector(0,0,18),16.f-2.f*I);
		}
	}
	if (Panels->GetInstanceCount() != Shapes.Num())
	{
		Panels->ClearInstances();
		for (const auto& Shape : Shapes) { Panels->AddInstance(Shape); }
	}
	else
	{
		for (int32 I=0; I<Shapes.Num(); ++I)
		{
			Panels->UpdateInstanceTransform(I,Shapes[I],false,I==Shapes.Num()-1,true);
		}
	}
}

void URLBossLaserComponent::StopLaserAudio()
{
	if (IsValid(ChargeAudio)) { ChargeAudio->Stop(); }
	if (IsValid(FireAudio)) { FireAudio->Stop(); }
	ChargeAudio = nullptr;
	FireAudio = nullptr;
}

void URLBossLaserComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Cancel();
	Super::EndPlay(EndPlayReason);
}
