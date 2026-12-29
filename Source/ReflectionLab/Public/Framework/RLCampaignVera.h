#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RLCampaignVera.generated.h"

class ARLGameModeBase;
enum class ERLChamberEncounter : uint8;

// One director for the current run. Combat actors report outcomes, never control the audio queue.
UCLASS()
class REFLECTIONLAB_API URLCampaignVera : public UActorComponent
{
	GENERATED_BODY()

public:
	static void Cue(const UObject* Context, FName Row);
	void EnterRound(int32 Number, ERLChamberEncounter Encounter, bool bBossStart);
	void BeginWave(int32 Index, bool bBoss);
	void Update(ARLGameModeBase& Mode);
	void OpenRoute(int32 Index, bool bNextIsBoss);
	void PlayerDied(int32 PeakCombo);
	void ResumeCheckpoint();
	void BossDefeated();
	void ExitOpened();

private:
	void CheckKnock(ARLGameModeBase& Mode);
	void Receive(FName Row);
	void Say(FName Row, float WaitSeconds = 0.f);
	void TryPending();
	void ClearPending();
	void PlayDeathLine(FName Row, int64 DeathCount);
	void PlayTrial(FName Comment);
	void PlayVictory(FName Row);
	UFUNCTION()
	void TrackBossHealth(float Health, float MaxHealth);
	bool IsDueling() const;

	TSet<FName> Heard;
	FName Pending;
	FTimerHandle PendingTimer;
	FTimerHandle VictoryTimer;
	FName LastBossDeathLine;
	float PreviousPlayerHealth = 0.f;
	bool bExitWaiting = false;
	double Expires = 0.;
	double NextKnockCheck = 0.;
	double QuietSince = -1.;
	double LastLine = -100.;
	double FinalFail = -100.;
	int32 Round = 0;
	int32 ScriptId = 0;
	int32 BossDeaths = 0;
	int32 RoundDeaths = 0;
	double WaveStart = 0.;
	TArray<FName> RecentDeaths;
	TArray<FName> RecentTrials;
	FName NextTrial;
	int32 BlastDeaths = 0;
	float PreviousRemaining = MAX_flt;
	bool bBossFight = false;
	bool bFighting = false;
	bool bHit = false;
	bool bReaction = false;
	bool bFloor = false;
	bool bBlastDeath = false;
	bool bMirrorDeath = false;
	bool bLateDeath = false;
	bool bImproving = false;
};
