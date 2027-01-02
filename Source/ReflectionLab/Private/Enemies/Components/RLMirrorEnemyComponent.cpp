#include "Enemies/Components/RLMirrorEnemyComponent.h"
#include "Enemies/Components/RLEnemyKitComponent.h"
#include "Combat/RLProjectile.h"
#include "Components/DecalComponent.h"
#include "Data/RLBossChargeDataAsset.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

namespace
{
	constexpr float BankScale = 1.75f;
	constexpr float VolleyCycle = 2.8f;
	constexpr float SniperWarningDuration = 0.65f;
	constexpr int32 FanCount = 7;
	constexpr float FanStep = 12.f;
	const FLinearColor Hostile(1.f, 0.014f, 0.006f);

	FVector FanRay(const FVector& Direction, int32 Index)
	{
		return Direction.RotateAngleAxis((Index - FanCount / 2) * FanStep, FVector::UpVector);
	}
	const FName NorthLink(TEXT("RL.LinkNorth"));
	const FName SouthLink(TEXT("RL.LinkSouth"));
	const FName WestLink(TEXT("RL.LinkWest"));
	const FName EastLink(TEXT("RL.LinkEast"));
	const FName CrossTarget(TEXT("RL.CrossTarget"));
	const FName ControlTarget(TEXT("RL.ControlTarget"));
	const FName ControlNorth(TEXT("RL.ControlNorth"));
	const FName ControlSouth(TEXT("RL.ControlSouth"));
	FName LinkFor(const AActor& Marker)
	{
		for (FName Tag : {NorthLink, SouthLink, WestLink, EastLink, ControlNorth, ControlSouth})
		{
			if (Marker.ActorHasTag(Tag)) { return Tag; }
		}
		return NAME_None;
	}
	const FName FixedGuard(TEXT("RL.FixedGuard"));
	const FName BankSniper(TEXT("RL.BankSniper"));
}

bool URLMirrorEnemyComponent::WantsRole(const AActor& Marker)
{
	return Marker.ActorHasTag(FixedGuard) || Marker.ActorHasTag(BankSniper) || !LinkFor(Marker).IsNone();
}

bool URLMirrorEnemyComponent::IsControlSpawn(const AActor& Marker)
{
	return Marker.ActorHasTag(TEXT("BankControlEnemySpawn")) || Marker.ActorHasTag(TEXT("BankControlFinalEnemySpawn"));
}

void URLMirrorEnemyComponent::Configure(const AActor& Marker, URLProjectileDefinitionDataAsset* Shot, int32 Index, URLLinearChamberComponent* Chamber)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (Marker.ActorHasTag(FixedGuard)) { ConfigureGuard(Marker, Chamber); return; }
	bSniper = Marker.ActorHasTag(BankSniper);
	Definition = Shot;
	const FName Link = LinkFor(Marker);
	const bool bControl = IsControlSpawn(Marker);
	const bool bCrossfire = bControl || Marker.ActorHasTag(TEXT("BankCrossfireEnemySpawn"));
	const FName TargetTag = bCrossfire ? CrossTarget : FName(TEXT("RL.BankTarget"));
	for (AActor* Actor : Marker.GetLevel()->Actors)
	{
		auto* Wall = Cast<ARLProjectileMirrorWall>(Actor);
		// Both rooms use CrossTarget for the same counter and capture feedback.
		// Only link to panels in the marker's own room, even with the gate open.
		if (!IsValid(Wall) || Wall->ActorHasTag(ControlTarget) != bControl) { continue; }
		if (!bSniper && Wall->ActorHasTag(Link)) { LinkedWall = Wall; }
		if (bSniper && Wall->ActorHasTag(TargetTag) && Wall->AllowsBounce(false))
		{
			Mirrors.Add(Wall);
		}
	}
	if (bSniper ? (!Shot || !Enemy->ProjectileClass || Mirrors.IsEmpty()) : !LinkedWall.IsValid()) { return; }

	Enemy->TrialKit->Equip(bSniper ? ERLEnemyKit::Sniper : ERLEnemyKit::Link);
	Enemy->TrialKit->SetLink(LinkedWall.Get());
	const FLinearColor Color = bSniper ? FLinearColor(1.f,0.42f,0.025f) : FLinearColor(1.f,0.015f,0.08f);
	Enemy->ShieldComponent->SetPersonalColor(Color);
	Enemy->SetTutorialMovementLocked(true);
	if (bSniper)
	{
		Enemy->SetTutorialCombatControlled(true);
		Post = Marker.GetActorLocation();
		const FName BoundsTag = bControl ? TEXT("BankControlBounds") : (bCrossfire ? TEXT("BankCrossfireBounds") : TEXT("ApproachBounds"));
		const FVector Center = Chamber->GetSpawnTransform(BoundsTag).GetLocation();
		const FVector Side = Marker.GetActorRightVector().GetSafeNormal2D();
		AlternatePost = Post + Side * ((Center - Post).Dot(Side) > 0. ? 500. : -500.);
	}
	// These cues share the dummy BP's cube and emissive impact material.
	if (Enemy->DeathEffectShardMesh && Enemy->DeathEffectShardMaterial)
	{
		Paint = UMaterialInstanceDynamic::Create(Enemy->DeathEffectShardMaterial, this);
		Paint->SetVectorParameterValue(TEXT("ProjectileColor"), bSniper ? Hostile : Color);
		Paint->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.f);
		auto* Line = NewObject<UStaticMeshComponent>(Enemy);
		Line->SetStaticMesh(Enemy->DeathEffectShardMesh);
		Line->SetMaterial(0, Paint);
		Line->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Line->SetCanEverAffectNavigation(false);
		Line->SetCastShadow(false);
		Line->SetVisibility(false);
		Line->RegisterComponent();
		Lines.Add(Line);
	}
	Schedule(bSniper ? 1.f + Index * VolleyCycle * 0.5f : 0.1f);
}

void URLMirrorEnemyComponent::ConfigureGuard(const AActor& Marker, URLLinearChamberComponent* Chamber)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Enemy->SetTutorialMovementLocked(true);
	Enemy->AttackComponent->SetChamberBurst(3, 0.18f);
	Enemy->EnemyMovementComponent->EnableGuardFacing(Enemy->AttackComponent.Get());
	Enemy->SetActorRotation(Marker.GetActorRotation());
	if (!Enemy->DeathEffectShardMesh || !Enemy->DeathEffectShardMaterial) { return; }

	auto* Panel = NewObject<UStaticMeshComponent>(Enemy);
	Panel->SetupAttachment(Enemy->GetRootComponent());
	Panel->SetStaticMesh(Enemy->DeathEffectShardMesh);
	Panel->SetRelativeLocation(FVector(Enemy->ShieldVisualRadius + 24.f, 0, 0));
	Panel->SetRelativeScale3D(FVector(0.16f, 2.8f, 1.65f));
	Panel->SetCanEverAffectNavigation(false);
	Panel->SetCastShadow(false);
	Panel->ComponentTags.Add(TEXT("RL.FixedGuard"));
	Panel->SetCollisionObjectType(URLEnemyShieldComponent::CollisionChannel);
	Panel->SetCollisionResponseToAllChannels(ECR_Ignore);
	Panel->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Panel->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	auto* Material = UMaterialInstanceDynamic::Create(Enemy->DeathEffectShardMaterial, this);
	Material->SetVectorParameterValue(TEXT("ProjectileColor"), FLinearColor(1.f, 0.32f, 0.025f));
	Material->SetScalarParameterValue(TEXT("EmissiveIntensity"), 1.4f);
	Panel->SetMaterial(0, Material);
	// Retain the authored blocking plane even with the segmented glass fitted.
	Panel->SetHiddenInGame(Enemy->TrialKit->Equip(ERLEnemyKit::Guard));
	Panel->RegisterComponent();
	Lines.Add(Panel);
	if (!Chamber || !Chamber->GetChargeMaterial()) { return; }
	GuardRoom = Chamber;
	Paint = Material;
	ChargeLine = NewObject<UDecalComponent>(Enemy);
	ChargeLine->SetVisibility(false);
	ChargeLine->RegisterComponent();
	Charge = NewObject<URLBossChargeComponent>(Enemy);
	auto* Settings = NewObject<URLBossChargeDataAsset>(Charge);
	Settings->DecalMaterial = Chamber->GetChargeMaterial();
	Settings->PreparationDuration = 0.7f;
	Settings->Distance = 650.f;
	Settings->Speed = 1800.f;
	Settings->BrakingDuration = 0.1f;
	Settings->RecoveryDuration = 0.9f;
	Settings->Cooldown = 5.f;
	Charge->Settings = Settings;
	Charge->bGuardCharge = true;
	Charge->RegisterComponent();
	Charge->InitializeShieldCharge(ChargeLine);
	Enemy->TrialKit->SetCharge(Charge);
	Schedule(0.15f);
}

void URLMirrorEnemyComponent::UpdateGuard()
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Room = GuardRoom.Get();
	if (!Room || !Charge) { return; }
	const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Player && !Charge->IsActive() && Now >= NextChargeTime &&
		!Enemy->EnemyMovementComponent->IsHoldingGuardAim() && !Enemy->AttackComponent->HasPendingBurstShots())
	{
		const FVector Delta = Player->GetActorLocation() - Enemy->GetActorLocation();
		FHitResult Block;
		if (Delta.SizeSquared2D() <= FMath::Square(550.f) &&
			Delta.GetSafeNormal2D().Dot(Enemy->GetActorForwardVector()) > 0.95 &&
			(!GetWorld()->LineTraceSingleByChannel(Block, Enemy->GetActorLocation(), Player->GetActorLocation(),
				ECC_Pawn, FCollisionQueryParams(SCENE_QUERY_STAT(GuardCharge), false, Enemy)) || Block.GetActor() == Player) &&
			Room->ReserveCharge(*Enemy))
		{
			Charge->Settings->Speed = 1800.f * Enemy->EnemyMovementComponent->GetMirrorMoveRate();
			if (Charge->StartShieldCharge()) { NextChargeTime = Now + Charge->Settings->Cooldown / Enemy->AttackComponent->GetCleanupAttackRate(); }
		}
	}
	const bool bWarn = Charge->IsPreparingCharge();
	bBright = bWarn && !bBright;
	Paint->SetVectorParameterValue(TEXT("ProjectileColor"), bWarn ? Hostile : FLinearColor(1.f, 0.32f, 0.025f));
	Paint->SetScalarParameterValue(TEXT("EmissiveIntensity"), bBright ? 5.f : 1.4f);
	Schedule(bWarn ? 0.1f : 0.15f);
}

void URLMirrorEnemyComponent::Schedule(float Seconds)
{
	GetWorld()->GetTimerManager().SetTimer(Timer, this, &ThisClass::Advance, Seconds);
}

void URLMirrorEnemyComponent::ShowLine(int32 Index, FVector From, FVector To)
{
	if (!Lines.IsValidIndex(Index)) { return; }
	auto* Line = Lines[Index].Get();
	const float Width = bSniper ? 22.f : 10.f;
	Line->SetWorldLocationAndRotation((From + To) * 0.5, (To - From).Rotation());
	Line->SetWorldScale3D(FVector(FVector::Distance(From, To), Width, Width) / 100.f);
	Line->SetVisibility(true);
}

bool URLMirrorEnemyComponent::Aim(const FVector& Target)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	Origin = Enemy->MuzzlePoint->GetComponentLocation();
	const float Radius = Enemy->ProjectileClass->GetDefaultObject<ARLProjectile>()->GetCollisionSphere()->GetUnscaledSphereRadius()
		* BankScale * FMath::Max(0.1f, Definition->VisualScale);
	double Best = TNumericLimits<double>::Max();
	for (const auto& Weak : Mirrors)
	{
		auto* Wall = Weak.Get();
		if (!Wall || !Wall->GetActorEnableCollision()) { continue; }
		const FVector Center = Wall->GetActorLocation();
		FVector N = Wall->GetActorRightVector();
		if ((Origin - Center).Dot(N) < 0) { N *= -1; }
		const FVector Plane = Center + N * (50.f * FMath::Abs(Wall->GetActorScale3D().Y) + Radius);
		const double A = (Origin - Plane).Dot(N);
		const double B = (Target - Plane).Dot(N);
		if (A <= 0 || B <= 0) { continue; }
		const FVector Axis = Wall->GetActorForwardVector();
		const double Limit = 50. * FMath::Abs(Wall->GetActorScale3D().X) - Radius - 5.;
		if (Limit <= 0) { continue; }
		// The fan aims on impact, so favor a short, unobstructed launch.
		const double Along = FMath::Clamp((Origin - Center).Dot(Axis), -Limit * 0.7, Limit * 0.7);
		FVector Point = Plane + Axis * Along;
		Point.Z = Origin.Z;
		const double Score = FVector::Dist2D(Origin, Point) + 0.3 * FVector::Dist2D(Point, Target);
		if (Score >= Best) { continue; }
		Best = Score;
		Bounce = Point;
	}
	if (Best == TNumericLimits<double>::Max() || !Enemy->AttackComponent->TryStartCrossfireAttack(true)) { return false; }
	Enemy->EnemyMovementComponent->SetFacingLocked(true);
	Enemy->SetActorRotation((Bounce - Origin).Rotation());
	ShowLine(0, Origin, Bounce);
	return true;
}

void URLMirrorEnemyComponent::PulseWarning()
{
	bBright = !bBright;
	if (Paint) { Paint->SetScalarParameterValue(TEXT("EmissiveIntensity"), bBright ? 4.f : 0.85f); }
}

void URLMirrorEnemyComponent::Advance()
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Enemy->IsPoolActive()) { return; }
	if (Enemy->IsSpawning()) { Schedule(0.1f); return; }
	if (Charge) { UpdateGuard(); return; }
	if (!bSniper)
	{
		if (auto* Wall = LinkedWall.Get())
		{
			if (Wall->GetPossessor()) { return; }
			Wall->SetPossession(Enemy);
			ShowLine(0, Enemy->GetActorLocation(), Wall->GetActorLocation());
		}
		return;
	}
	if (Enemy->EnemyMovementComponent->IsShiftingSniper()) { Schedule(0.05f); return; }
	if (!bAiming)
	{
		const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		if (!Player) { Schedule(0.4f); return; }
		const FVector Target = Player->GetActorLocation();
		const FVector Lead = (Player->GetVelocity() * SniperWarningDuration).GetClampedToMaxSize2D(450.f);
		bAiming = Aim(Target + FVector(Lead.X, Lead.Y, 0)) || Aim(Target);
		if (bAiming)
		{
			Enemy->AttackComponent->PrepareShot(SniperWarningDuration);
			bBright = false;
			PulseWarning();
			GetWorld()->GetTimerManager().SetTimer(PulseTimer, this, &ThisClass::PulseWarning, 0.15f, true);
		}
		Schedule(bAiming ? SniperWarningDuration : 0.4f);
		return;
	}
	bAiming = false;
	GetWorld()->GetTimerManager().ClearTimer(PulseTimer);
	for (const auto& Line : Lines) { Line->SetVisibility(false); }
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	const FTransform Launch((Bounce - Origin).Rotation(), Origin, FVector(BankScale));
	if (auto* Shot = Pool ? Pool->AcquireProjectile(Enemy->ProjectileClass, Launch, Enemy, Enemy) : nullptr)
	{
		Shot->InitializeFromDefinition(Definition, nullptr);
		Shot->SetProjectileSpeed(FMath::Max(950.f, static_cast<float>(FVector::Dist2D(Origin, Bounce))), Bounce - Origin);
		Shot->OnMirrorSeed.BindUObject(this, &ThisClass::ScatterOnImpact);
		Enemy->AttackComponent->PlayLaunchSound(Definition, Origin);
		Enemy->AttackComponent->OnShotSpawned.ExecuteIfBound();
		Enemy->EnemyMovementComponent->HoldSniperShotFacing();
		if (++ShotsAtPost == 2)
		{
			ShotsAtPost = 0;
			bAlternatePost = !bAlternatePost;
			Enemy->EnemyMovementComponent->ShiftSniper(bAlternatePost ? AlternatePost : Post);
			Enemy->EnemyMovementComponent->SetFacingLocked(false);
			Schedule(0.1f);
			return;
		}
	}
	Enemy->EnemyMovementComponent->SetFacingLocked(false);
	Schedule(VolleyCycle / Enemy->AttackComponent->GetCleanupAttackRate() - SniperWarningDuration);
}

bool URLMirrorEnemyComponent::ScatterOnImpact(ARLProjectileMirrorWall& Wall, const FHitResult& Hit)
{
	auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || !Mirrors.Contains(&Wall) || (Wall.GetPossessor() && !Wall.ActorHasTag(CrossTarget))) { return false; }

	const FVector FaceNormal = Hit.ImpactNormal.GetSafeNormal2D();
	if (FaceNormal.IsNearlyZero()) { return false; }
	const FVector FanOrigin = Hit.Location + FaceNormal * 6.f;
	Wall.PlayRicochetFeedback(Hit, (Bounce - Origin).GetSafeNormal() * Definition->ProjectileSpeed);
	// Keep both outer rays on the arena side, even for a target close to the wall.
	const FVector Tangent = FVector::CrossProduct(FVector::UpVector, FaceNormal);
	const FVector Delta = Player->GetActorLocation() - FanOrigin;
	const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Delta.Dot(Tangent), Delta.Dot(FaceNormal)));
	const double Limit = 88. - FanStep * (FanCount / 2);
	const FVector FanDirection = FaceNormal.RotateAngleAxis(FMath::Clamp(Angle, -Limit, Limit), FVector::UpVector);
	LaunchFan(&Wall, FanOrigin, FanDirection, nullptr);
	return true;
}

void URLMirrorEnemyComponent::LaunchFan(TWeakObjectPtr<ARLProjectileMirrorWall> Wall, const FVector& Start, const FVector& Direction, APawn* Player)
{
	auto* Enemy = CastChecked<ARLEnemyCharacter>(GetOwner());
	auto* Pool = GetWorld()->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool || !Enemy->IsPoolActive()) { return; }

	TSharedPtr<ARLProjectile::FFanCounter> Counter;
	if (!Player)
	{
		// The shooter may have fired another shot when a distant pellet is parried.
		Counter = MakeShared<ARLProjectile::FFanCounter>();
		Counter->BindWeakLambda(this, [this, Wall, Start](APawn& Parrier)
		{
			if (!Wall.IsValid() || &Parrier != UGameplayStatics::GetPlayerPawn(this, 0)) { return; }
			const FVector Back = (GetOwner()->GetActorLocation() - Start).GetSafeNormal2D();
			if (Back.IsNearlyZero()) { return; }
			Wall->FlashCounter();
			LaunchFan(Wall, Start, Back, &Parrier);
		});
	}
	for (int32 i = 0; i < FanCount; ++i)
	{
		const FVector Ray = FanRay(Direction, i);
		const FTransform Launch(Ray.Rotation(), Start);
		if (auto* Shot = Pool->AcquireProjectile(Enemy->ProjectileClass, Launch, Enemy, Enemy))
		{
			Shot->InitializeFromDefinition(Definition, nullptr);
			if (!Player) { Shot->SetFanCounter(Counter); }
			else if (!Shot->Reflect(Player, Player, Ray, {})) { Shot->ReturnToPool(); }
		}
	}
	Enemy->AttackComponent->PlayLaunchSound(Definition, Start);
}

void URLMirrorEnemyComponent::OnKilled()
{
	auto* Wall = LinkedWall.Get();
	auto* Operator = CastChecked<ARLEnemyCharacter>(GetOwner());
	if (!Wall || Wall->GetPossessor() != Operator) { return; }
	// Only a kill triggers capture. A reset or ordinary pool release just clears the link.
	ReleaseWall();
	constexpr float Radius = 900.f;
	const FVector Center = Wall->GetActorLocation();
	Wall->PlayCapturePulse(Operator->DeathEffectShardMesh, Operator->DeathEffectShardMaterial, Radius, true);
	for (TActorIterator<ARLEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Operator || !It->IsPoolActive() || It->IsSpawning() || !It->IsShieldEmitterActive()) { continue; }
		const FVector Offset = It->GetActorLocation() - Center;
		if (Offset.SizeSquared2D() <= FMath::Square(Radius))
		{
			It->FindComponentByClass<URLEnemyShieldComponent>()->BreakBarrier(Offset);
		}
	}
}

void URLMirrorEnemyComponent::ReleaseWall()
{
	if (auto* Wall = LinkedWall.Get(); Wall && Wall->GetPossessor() == GetOwner()) { Wall->SetPossession(nullptr); }
	LinkedWall.Reset();
}

void URLMirrorEnemyComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(Timer);
		GetWorld()->GetTimerManager().ClearTimer(PulseTimer);
	}
	ReleaseWall();
	if (!bDestroyingHierarchy)
	{
		if (IsValid(Charge)) { Charge->Cancel(); Charge->DestroyComponent(); }
		if (IsValid(ChargeLine)) { ChargeLine->DestroyComponent(); }
		for (const auto& Line : Lines) { if (IsValid(Line)) { Line->DestroyComponent(); } }
	}
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
