#include "Enemies/Components/RLEnemyAttackSchedule.h"
#include "Data/RLEnemyAttackVariation.h"
#include "Engine/World.h"

void FRLEnemyAttackSchedule::SetChamberBurst(int32 Count, float Gap)
{
	ChamberCount = FMath::Max(1, Count);
	ChamberGap = FMath::Max(0.01f, Gap);
}

float FRLEnemyAttackSchedule::Start(float InitialDelay, float Jitter)
{
	bFiring = true;
	const float Delay = OpeningDelay >= 0.f ? OpeningDelay : InitialDelay + Jitter;
	OpeningDelay = -1.f;
	return FMath::Max(0.01f, Delay);
}

void FRLEnemyAttackSchedule::Stop(UWorld* World)
{
	bFiring = false;
	if (World)
	{
		World->GetTimerManager().ClearTimer(AttackTimer);
		CancelShot(World->GetTimerManager());
	}
	RemainingShots = 0;
}

void FRLEnemyAttackSchedule::ResetOverrides()
{
	OpeningDelay = -1.f;
	ChamberCount = 0;
}

void FRLEnemyAttackSchedule::QueueBurst(FTimerManager& Timers, FTimerDelegate Callback, float Delay)
{
	Timers.SetTimer(AttackTimer, MoveTemp(Callback), Delay, false);
}

void FRLEnemyAttackSchedule::QueueShot(FTimerManager& Timers, FTimerDelegate Callback, float Delay)
{
	Timers.SetTimer(ShotTimer, MoveTemp(Callback), Delay, false);
}

void FRLEnemyAttackSchedule::CancelShot(FTimerManager& Timers)
{
	Timers.ClearTimer(ShotTimer);
}

bool FRLEnemyAttackSchedule::NeedsEarlierBurst(FTimerManager& Timers, float Delay) const
{
	return Timers.GetTimerRemaining(AttackTimer) > Delay;
}

void FRLEnemyAttackSchedule::BeginInterval(double Now, float Interval)
{
	BurstStart = Now;
	BurstInterval = Interval;
}

float FRLEnemyAttackSchedule::NextBurstDelay(double Now) const
{
	// Cadence is measured from the first shot, including time spent firing the burst.
	return FMath::Max(0.1f, BurstInterval - static_cast<float>(Now - BurstStart));
}

void FRLEnemyAttackSchedule::BeginShots(int32 Count)
{
	RemainingShots = HasChamberBurst() ? ChamberCount : FMath::Max(1, Count);
}

float FRLEnemyAttackSchedule::ShotDelay(float Gap, float Variation) const
{
	return HasChamberBurst() ? ChamberGap : FRLEnemyAttackVariation::SampleInterval(Gap, Variation, 0.01f);
}
