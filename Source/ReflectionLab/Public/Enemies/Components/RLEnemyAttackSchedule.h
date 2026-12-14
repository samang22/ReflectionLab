#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"

// Per-enemy cadence. Timer callbacks remain weak UObject delegates on the attack component.
class FRLEnemyAttackSchedule
{
public:
	bool IsFiring() const { return bFiring; }
	bool HasShots() const { return RemainingShots > 0; }
	bool HasChamberBurst() const { return ChamberCount > 0; }
	void SetChamberBurst(int32 Count, float Gap);
	void SetOpeningDelay(float Delay) { OpeningDelay = Delay; }
	float Start(float InitialDelay, float Jitter);
	void Stop(UWorld* World);
	void ResetOverrides();
	void QueueBurst(FTimerManager& Timers, FTimerDelegate Callback, float Delay);
	void QueueShot(FTimerManager& Timers, FTimerDelegate Callback, float Delay);
	void CancelShot(FTimerManager& Timers);
	bool NeedsEarlierBurst(FTimerManager& Timers, float Delay) const;
	void BeginInterval(double Now, float Interval);
	float NextBurstDelay(double Now) const;
	void BeginShots(int32 Count);
	void ConsumeShot() { --RemainingShots; }
	float ShotDelay(float Gap, float Variation) const;

private:
	FTimerHandle AttackTimer;
	FTimerHandle ShotTimer;
	double BurstStart = 0.0;
	float BurstInterval = 3.f;
	float OpeningDelay = -1.f;
	int32 ChamberCount = 0;
	float ChamberGap = 0.18f;
	int32 RemainingShots = 0;
	bool bFiring = false;
};
