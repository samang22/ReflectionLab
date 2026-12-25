#pragma once

#include "CoreMinimal.h"
#include "Framework/RLPlaytest.h"
#include "Components/ActorComponent.h"
#include "RLRunStatsComponent.generated.h"

class ARLPlayerCharacter;

// Session statistics belong to the run. The game instance owns the persistent record.
UCLASS()
class REFLECTIONLAB_API URLRunStatsComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	FRLPlaytest Playtest;
	void BeginAttempt(int32 Round, int32 Wave, bool bBoss);
	int32 GetAttemptPeakCombo() const { return AttemptPeakCombo; }
	void EndAttempt(const TCHAR* Result);
	void ResetRun();
	void BindPlayer(ARLPlayerCharacter* Player);
	void StartSegment();
	void SaveSegment();
	void RecordBossDeath(int32 Round);
	void RecordCampaignClear(int32 Round, int32 RoundCount);
	void StopClock();
	void ResumeClock();
	float GetElapsedSeconds() const;
	float GetSegmentSeconds() const;
	int32 GetBestCombo() const { return BestCombo; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	int32 AttemptPeakCombo = 0;
	UFUNCTION()
	void HandleParryChainChanged(int32 Count);
	UFUNCTION()
	void RecordParry(int32 Combo, int32 MultiCount, int32 Enhancement, bool bPerfect, bool bClose);

	TWeakObjectPtr<ARLPlayerCharacter> BoundPlayer;
	int32 BestCombo = 0;
	int32 CampaignClears = 0;
	float RunStartTimeSeconds = -1.f;
	float RunEndTimeSeconds = 0.f;
	float SegmentStartTimeSeconds = 0.f;
};
