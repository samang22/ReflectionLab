#pragma once

#include "GameFramework/SaveGame.h"
#include "RLPlayerSaveGame.generated.h"

UCLASS(BlueprintType)
class REFLECTIONLAB_API URLPlayerSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	int64 TotalDeaths = 0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	double PlaySeconds = 0.0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	int64 SuccessfulParries = 0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	int64 PerfectParries = 0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	int32 BestCombo = 0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	TMap<int32, int32> RoundClears;

	// Keyed by campaign round, including encounters with two bosses.
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	TMap<int32, int32> BossDeaths;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Record")
	double BestCampaignSeconds = 0.0;

	UFUNCTION(BlueprintPure, Category="Record")
	int32 GetSubjectNumber() const { return static_cast<int32>(FMath::Clamp<int64>(TotalDeaths, 0, 9998)) + 1; }

	void RecordClear(int32 Round, double FullRunSeconds)
	{
		++RoundClears.FindOrAdd(Round);
		if (FullRunSeconds > 0.0 && (BestCampaignSeconds <= 0.0 || FullRunSeconds < BestCampaignSeconds))
		{
			BestCampaignSeconds = FullRunSeconds;
		}
	}
};
