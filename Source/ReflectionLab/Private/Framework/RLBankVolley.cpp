#include "Framework/RLBankVolley.h"

#include "Combat/RLProjectileMirrorWall.h"
#include "Enemies/Components/RLBossChargeComponent.h"
#include "Enemies/Components/RLEnemyAttackComponent.h"
#include "Enemies/Components/RLEnemyMovementComponent.h"
#include "Enemies/RLDirectionalShieldBoss.h"
#include "Engine/StaticMeshActor.h"

void FRLBankVolley::ForgetGuides()
{
	for (auto& Guide : BankGuides) { Guide.Reset(); }
}

void FRLBankVolley::Stop(ARLDirectionalShieldBoss& Boss, bool bResume, float Elapsed)
{
	for (auto& Guide : BankGuides)
	{
		if (Guide.IsValid()) { Guide->SetActorHiddenInGame(true); }
	}
	VolleyMirror.Reset();
	if (BankShotsLeft && bResume && Boss.IsPoolActive() && !Boss.IsShieldDisabled())
	{
		Boss.FindComponentByClass<URLEnemyMovementComponent>()->SetFacingLocked(false);
		Boss.SetTutorialMovementLocked(false);
		Boss.FindComponentByClass<URLEnemyAttackComponent>()->SetOpeningShotDelay(0.65f);
		Boss.SetTutorialCombatControlled(false);
	}
	BankShotsLeft = 0;
	NextBankAction = Elapsed + 5.f;
}

void FRLBankVolley::Update(const FRLBankVolleyFrame& Frame)
{
	auto& Boss = Frame.Boss;
	auto* Player = Frame.Player;
	auto* Candidate = Frame.Candidate;
	const float Elapsed = Frame.Elapsed;
	if (BankShotsLeft)
	{
		if (!VolleyMirror.IsValid() || VolleyMirror->GetPossessor() != &Boss || Boss.IsShieldDisabled())
		{
			Stop(Boss, true, Elapsed);
			return;
		}
		if (Elapsed < NextBankAction) { return; }
		const bool bFan = BankPattern == EBankPattern::Fan || BankPattern == EBankPattern::RingFan;
		for (int32 Ray = 0; Ray < (bFan ? 3 : 1); ++Ray)
		{
			Frame.Fire(BankStart, BankDirections[Ray]);
		}
		Frame.Attack.PlayLaunchSound(Frame.NormalShot, BankStart);
		Frame.Attack.OnShotSpawned.ExecuteIfBound();
		if (bFan || BankShotsLeft <= 1) { Stop(Boss, true, Elapsed); }
		else if (--BankShotsLeft == 1 && BankPattern == EBankPattern::Retarget)
		{
			// Sample once after the second shot. Never track through the new warning.
			if (!Player || !Aim(Frame, *VolleyMirror.Get(), Player->GetActorLocation()))
			{
				Stop(Boss, true, Elapsed);
				return;
			}
			NextBankAction = Elapsed + 0.6f;
		}
		else { NextBankAction = Elapsed + 0.16f; }
		return;
	}

	// Leave the wall stationary through the telegraph, burst and flight to the first bounce.
	if (!Candidate || !Player || !Frame.NormalShot || Boss.IsShieldDisabled() ||
		Elapsed < NextBankAction || Frame.bAdvancing ||
		Boss.IsThrowingShield() || Boss.IsCounterPending() || Frame.Movement.IsShieldCommitted() || Boss.FindComponentByClass<URLBossChargeComponent>()->IsActive()) { return; }
	static constexpr EBankPattern PhasePatterns[] = { EBankPattern::Burst, EBankPattern::Fan, EBankPattern::Retarget, EBankPattern::RingFan };
	BankPattern = PhasePatterns[Frame.Phase()];
	const float LatestStart = BankPattern == EBankPattern::Retarget ? 0.95f : 1.45f;
	if (Frame.Age > LatestStart && Frame.Progress < 1.f) { return; }
	if (!Aim(Frame, *Candidate, Player->GetActorLocation()))
	{
		Stop(Boss, false, Elapsed);
		return;
	}
	Boss.SetTutorialCombatControlled(true);
	Boss.SetTutorialMovementLocked(true);
	Frame.Movement.SetFacingLocked(true);
	VolleyMirror = Candidate;
	BankShotsLeft = 3;
	NextBankAction = Elapsed + 0.8f;
	if (BankPattern == EBankPattern::RingFan) { Frame.Attack.FireStandaloneRing(); }
}

bool FRLBankVolley::Aim(const FRLBankVolleyFrame& Frame, ARLProjectileMirrorWall& Wall, const FVector& Target)
{
	auto& Boss = Frame.Boss;
	const float Radius = Frame.Radius();
	FVector Normal = Wall.GetActorRightVector().GetSafeNormal2D();
	if ((Boss.GetActorLocation() - Wall.GetActorLocation()).Dot(Normal) < 0.) { Normal *= -1.; }
	const FVector Plane = Wall.GetActorLocation() + Normal * (50. * FMath::Abs(Wall.GetActorScale3D().Y) + Radius);
	const FVector VirtualTarget = Target - 2. * (Target - Plane).Dot(Normal) * Normal;
	const FVector Aim = (VirtualTarget - Boss.GetActorLocation()).GetSafeNormal2D();
	if (Aim.Dot(Normal) >= -0.01) { return false; }
	const FRotator PreviousFacing = Boss.GetActorRotation();
	Boss.SetActorRotation(Aim.Rotation());
	BankStart = Boss.GetShieldShotTransform(Radius).GetLocation();
	const double DistanceToPlane = (BankStart - Plane).Dot(Normal);
	const bool bFan = BankPattern == EBankPattern::Fan || BankPattern == EBankPattern::RingFan;
	const FVector Across = Wall.GetActorForwardVector().GetSafeNormal2D();
	// Keep all three targets inside the arena, shifting the spread inward near corners.
	const double HalfWidth = FMath::Max(0., FMath::Abs(Wall.GetActorScale3D().X) * 50. - Radius - 10.);
	const double Spread = FMath::Min(300., HalfWidth * 0.4);
	const double Lateral = (Target - Plane).Dot(Across);
	const double Left = Lateral < -HalfWidth + Spread ? 2. * Spread : -Spread;
	const double Right = Lateral > HalfWidth - Spread ? -2. * Spread : Spread;
	const double Offsets[] = { 0., Left, Right };
	for (int32 Ray = 0; Ray < (bFan ? 3 : 1); ++Ray)
	{
		const FVector Offset = Across * Offsets[Ray];
		FVector& Direction = BankDirections[Ray];
		Direction = (VirtualTarget + Offset - BankStart).GetSafeNormal2D();
		if (DistanceToPlane < 10. || Direction.Dot(Normal) >= -0.01 || Direction.Dot(Aim) <= 0.)
		{
			Boss.SetActorRotation(PreviousFacing);
			return false;
		}
		const FVector Bounce = BankStart - Direction * (DistanceToPlane / Direction.Dot(Normal));
		const FVector Points[] = { BankStart, Bounce, FVector(Target.X, Target.Y, BankStart.Z) + Offset };
		for (int32 Index = 0; Index < 2; ++Index)
		{
			if (!BankGuides[Ray * 2 + Index].IsValid())
			{
				auto* Line = Frame.MakeGuide();
				if (!Line) { Boss.SetActorRotation(PreviousFacing); return false; }
				BankGuides[Ray * 2 + Index] = Line;
			}
			auto* Line = BankGuides[Ray * 2 + Index].Get();
			const FVector Segment = Points[Index+1] - Points[Index];
			Line->SetActorLocationAndRotation(Points[Index] + Segment * 0.5, Segment.Rotation());
			Line->SetActorScale3D(FVector(Segment.Size(), 9., 6.) / 100.);
			Line->SetActorHiddenInGame(false);
		}
	}
	return true;
}
