#include "Player/Components/RLParryComponent.h"

#include "Combat/RLProjectile.h"
#include "Combat/RLProjectileVisualComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Combat/RLProjectileFieldResponseComponent.h"
#include "Combat/RLProjectileMirrorWall.h"
#include "Components/SphereComponent.h"
#include "Enemies/Components/RLEnemyShieldComponent.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLCampaignVera.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/RLParryFeedbackComponent.h"

namespace
{
	constexpr double OverloadHoldLimit = 0.18;
	constexpr float BacklashDuration = 0.25f;
	constexpr float BacklashDistance = 300.f;
	constexpr double HoldThreshold = 0.14;
	constexpr double AimLimit = 2.5;
	constexpr float AimDilation = 0.15f;
}

bool URLParryComponent::IsHoldingAimInput() const
{
	return PressedAt >= 0. && GetWorld()->GetRealTimeSeconds() - PressedAt >= HoldThreshold;
}

void URLParryComponent::BeginAimInput()
{
	// A second press belongs to the next swing, not the shot the current swing is about to catch.
	if (BufferedSwingUntil >= 0.)
	{
		bBufferedAimHeld = true;
		return;
	}
	const auto* Mode = GetWorld()->GetAuthGameMode<ARLGameModeBase>();
	if (bParryAttemptInProgress && Mode && Mode->CanAimParry())
	{
		PressedAt = GetWorld()->GetRealTimeSeconds();
	}
}

void URLParryComponent::HoldReturn(ARLProjectile* Shot, const FVector& Direction, FVector Incoming)
{
	if (PressedAt < 0. || !Shot->IsPoolActive() || Shot->IsFadingOut() || !Shot->IsReflected() ||
		Shot->IsRallyProjectile()) { return; }

	const float Offset = FMath::FindDeltaAngleDegrees(GetOwner()->GetActorRotation().Yaw, Direction.Rotation().Yaw);
	HeldShots.Add(FHeldShot{Shot, Shot->GetLaunchSerial(), Direction, Shot->GetTravelSpeed(), Offset});
	Shot->SetAimHeld(true);
	if (Shot->IsBossRallyShot())
	{
		auto& Held = HeldShots.Last();
		Held.CaughtAt = GetWorld()->GetRealTimeSeconds();
		Held.Incoming = Incoming.IsNearlyZero() ? -Direction : Incoming;
		Shot->GetVisualComponent()->ApplySpecialColor(FLinearColor(0.62f, 0.07f, 1.f), 8.f);
	}
}

// Count from actual contact, not the input or the start of the parry montage.
bool URLParryComponent::UpdateOverloadHold(bool bReleasing)
{
	for (const auto& Held : HeldShots)
	{
		auto* Shot = Held.Shot.Get();
		if (!Held.IsOverload() || !Shot || Shot->GetLaunchSerial() != Held.Serial ||
			!Shot->IsPoolActive() || Shot->IsFadingOut()) { continue; }
		const double Age = GetWorld()->GetRealTimeSeconds() - Held.CaughtAt;
		auto* Character = CastChecked<ACharacter>(GetOwner());
		const FVector Contact = Character->GetActorLocation() - Held.Incoming * 95.;
		if (Age < OverloadHoldLimit)
		{
			if (bReleasing) { return false; }
			const float Pulse = FMath::Sin(Age * 145.);
			Shot->SetActorLocation(Contact + Character->GetActorRightVector() * (Pulse * 5.f));
			Shot->GetVisualComponent()->ApplySpecialColor(FLinearColor(0.62f, 0.07f, 1.f), 10.f + Pulse * 5.f);
			return true;
		}
		BacklashDirection = Held.Incoming;
		BacklashRemaining = BacklashDuration;
		Character->GetCharacterMovement()->StopMovementImmediately();
		Character->ConsumeMovementInputVector();
		ClearFollowUp();
		FeedbackComponent->RestoreTimeDilation();
		FeedbackComponent->PlayOverloadBurst(Contact);
		FinishAim(false);
		URLCampaignVera::Cue(this, TEXT("R03Hold"));
		SetComponentTickEnabled(true);
		return true;
	}
	return false;
}

void URLParryComponent::TickBacklash(float DeltaSeconds)
{
	const float Step = FMath::Min(BacklashRemaining, DeltaSeconds);
	BacklashRemaining -= Step;
	FHitResult Hit;
	GetOwner()->AddActorWorldOffset(BacklashDirection * (BacklashDistance * Step / BacklashDuration), true, &Hit);
	if (Hit.bBlockingHit) { BacklashDirection = FVector::ZeroVector; }
	if (!IsInBacklash()) { SetComponentTickEnabled(false); }
}

void URLParryComponent::UpdateAim()
{
	auto* World = GetWorld();
	const auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
	HeldShots.RemoveAll([](const FHeldShot& Held)
	{
		auto* Shot = Held.Shot.Get();
		return !Shot || Shot->GetLaunchSerial() != Held.Serial || !Shot->IsPoolActive() || Shot->IsFadingOut();
	});
	if (!HeldPlate.IsValid() || !HeldPlate->IsPlateHeld()) { HeldPlate.Reset(); }
	if ((HeldShots.IsEmpty() && !HeldPlate.IsValid()) || !Mode || !Mode->CanAimParry() || !CanParry())
	{
		FinishAim(true);
		return;
	}
	if (UpdateOverloadHold()) { return; }
	const double Age = World->GetRealTimeSeconds() - PressedAt;
	if (Age < HoldThreshold) { return; }
	if (!bAiming)
	{
		FeedbackComponent->RestoreTimeDilation();
		PreviousDilation = UGameplayStatics::GetGlobalTimeDilation(World);
		UGameplayStatics::SetGlobalTimeDilation(World, PreviousDilation * AimDilation);
		bAiming = true;
	}

	const auto* Pawn = CastChecked<APawn>(GetOwner());
	const FVector Forward = Pawn->GetControlRotation().Vector().GetSafeNormal2D();
	if (HeldPlate.IsValid())
	{
		bDoubleBankOnTarget = HeldPlate->PreviewPlate(Forward, AimPath);
		if (Age >= AimLimit) { FinishAim(false); }
		return;
	}
	FVector Start = Pawn->GetActorLocation();
	Start.Z = HeldShots[0].Shot->GetActorLocation().Z;
	float Radius = 0.f;
	for (const auto& Held : HeldShots)
	{
		Radius = FMath::Max(Radius, Held.Shot->GetCollisionSphere()->GetScaledSphereRadius());
	}
	// Keep the held ball on this side of cover, even when aiming at point blank range.
	const FVector Desired = Start + Forward * 90.f;
	FCollisionQueryParams Query(NAME_None, false, Pawn);
	FHitResult Block;
	if (World->SweepSingleByChannel(Block, Start, Desired, FQuat::Identity, ECC_WorldDynamic,
		FCollisionShape::MakeSphere(Radius), Query))
	{
		Start = Block.Location - Forward * 2.f;
	}
	else { Start = Desired; }

	for (const auto& Held : HeldShots)
	{
		Held.Shot->SetActorLocationAndRotation(Start, Forward.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
	}
	BuildAimPath(Start, Forward, Radius);
	if (Age >= AimLimit) { FinishAim(false); }
}

void URLParryComponent::BuildAimPath(const FVector& Start, const FVector& Direction, float Radius)
{
	AimPath.Reset();
	bDoubleBankOnTarget = false;
	AimPath.Add(Start);
	for (auto& Bank : PreviewBanks) { Bank.Reset(); }
	FVector From = Start;
	FVector Ray = Direction;
	FCollisionQueryParams Query(NAME_None, false, GetOwner());
	FCollisionResponseParams Response;
	Response.CollisionResponse.SetAllChannels(ECR_Ignore);
	Response.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Block);
	Response.CollisionResponse.SetResponse(URLEnemyShieldComponent::CollisionChannel, ECR_Block);
	for (int32 Bounce = 0; Bounce <= 2; ++Bounce)
	{
		FHitResult Hit;
		const FVector To = From + Ray * 5500.f;
		if (!GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_WorldDynamic,
			FCollisionShape::MakeSphere(Radius * (1.f + 0.1f * Bounce)), Query, Response))
		{
			AimPath.Add(To);
			break;
		}
		AimPath.Add(Hit.Location);
		if (Bounce == 2)
		{
			// The returning plate and the body barrier belong to the same actor.
			const auto* Boss = Cast<ARLDirectionalShieldBoss>(Hit.GetActor());
			bDoubleBankOnTarget = Boss && Boss->IsPoolActive() && Boss->IsShieldEmitterActive() &&
				Boss->OnBankHit.IsBound() && !Boss->IsFrontalShield(Hit.GetComponent());
			break;
		}
		auto* Wall = Cast<ARLProjectileMirrorWall>(Hit.GetActor());
		if (!Wall || Wall->GetPossessor() || !Wall->AllowsBounce(true) || Hit.bStartPenetrating ||
			Bounce >= Wall->GetBounceLimit()) { break; }
		PreviewBanks[Bounce] = Wall;
		const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
		Ray = Wall->AssistPlayerBank(Hit.Location, Ray.MirrorByVector(Normal));
		From = Hit.Location + Normal * (Radius * 0.1f + 1.f);
	}
}

bool URLParryComponent::ReleaseAimInput()
{
	bBufferedAimHeld = false;
	// Releasing between ticks must still enforce the limit without moving a tapped shot.
	if (UpdateOverloadHold(true)) { return false; }
	return FinishAim(false);
}

bool URLParryComponent::FinishAim(bool bDiscard)
{
	PressedAt = -1.;
	if (bAiming && GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), PreviousDilation);
	}
	const bool bRedirect = bAiming && AimPath.Num() >= 2;
	const FVector Axis = bRedirect ? (AimPath[1] - AimPath[0]).GetSafeNormal2D() : FVector::ZeroVector;
	bAiming = false;
	AimPath.Reset();
	bDoubleBankOnTarget = false;
	auto Pending = MoveTemp(HeldShots);
	bool bReleased = false;
	if (HeldPlate.IsValid() && HeldPlate->IsPlateHeld())
	{
		HeldPlate->LaunchPlate(Axis, bDiscard);
		bReleased = !bDiscard;
	}
	HeldPlate.Reset();
	if (!IsInBacklash() && !bParryActive && BatFollowUpUntil < 0. && FastParryUntil < 0. && BufferedSwingUntil < 0.)
	{
		SetComponentTickEnabled(false);
	}
	for (const auto& Held : Pending)
	{
		auto* Shot = Held.Shot.Get();
		if (!Shot || !Shot->IsPoolActive() || Shot->GetLaunchSerial() != Held.Serial || Shot->IsFadingOut()) { continue; }
		if (bDiscard || (IsInBacklash() && Held.IsOverload())) { Shot->ReturnToPool(); continue; }
		if (Held.IsOverload()) { Shot->GetVisualComponent()->UpdateProjectileMaterial(); }
		const FVector Ray = Axis.IsNearlyZero() ? Held.Direction : Axis.RotateAngleAxis(Held.Offset, FVector::UpVector);
		if (bRedirect && PreviewBanks[0].IsValid() && PreviewBanks[1].IsValid())
		{
			Shot->GetFieldResponse()->SetAimedBanks(PreviewBanks[0].Get(), PreviewBanks[1].Get());
		}
		if (bRedirect) { Shot->MarkAimedReturn(); }
		Shot->SetProjectileSpeed(Held.Speed, Ray);
		Shot->SetAimHeld(false);
		bReleased = true;
	}
	for (auto& Bank : PreviewBanks) { Bank.Reset(); }
	return bReleased && bRedirect;
}
