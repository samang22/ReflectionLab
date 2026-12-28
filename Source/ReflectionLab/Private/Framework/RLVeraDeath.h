#pragma once

#include "CoreMinimal.h"

namespace RLVeraDeath
{
	struct FAttempt
	{
		int32 Round;
		int32 Deaths;
		int32 BossLosses;
		int32 PeakCombo;
		double Seconds;
		bool bClose;
	};

	inline FName RetryComment(const FAttempt& Attempt, TConstArrayView<FName> Recent, float Roll)
	{
		const bool bGentle = Attempt.Round >= 4 || Attempt.Deaths >= 5;
		if (Attempt.bClose && !Recent.Contains(TEXT("TrialNearly"))) { return TEXT("TrialNearly"); }
		if (Attempt.PeakCombo >= 10 && !Recent.Contains(TEXT("TrialPromising"))) { return TEXT("TrialPromising"); }
		if (!bGentle && Attempt.Seconds <= 10. && !Recent.Contains(TEXT("TrialWelcome"))) { return TEXT("TrialWelcome"); }

		// Keep more choices than the last two comments, even late in the campaign.
		TArray<FName> Pool{TEXT("TrialRelief"), TEXT("TrialPleased")};
		if (bGentle) { Pool.Append({TEXT("TrialTogether"), TEXT("TrialFaith")}); }
		else { Pool.Append({TEXT("TrialMissed"), TEXT("TrialStill"), TEXT("TrialSurprise")}); }
		Pool.RemoveAll([Recent](FName Row) { return Recent.Contains(Row); });
		if (Pool.IsEmpty()) { return TEXT("TrialRelief"); }
		return Pool[FMath::Clamp(FMath::FloorToInt(Roll * Pool.Num()), 0, Pool.Num() - 1)];
	}

	inline FName Select(const FAttempt& Attempt, TConstArrayView<FName> Recent, float Roll)
	{
		if (Attempt.Round < 1 || Attempt.Round > 5) { return NAME_None; }
		const bool bGentle = Attempt.Round >= 4 || Attempt.Deaths >= 5;
		const bool bSupport = Attempt.Round == 5 || Attempt.Deaths >= 10;
		FName Special;
		if (Attempt.BossLosses == 10) { Special = TEXT("DeathTenth"); }
		else if (Attempt.BossLosses == 5) { Special = TEXT("DeathFifth"); }
		else if (Attempt.BossLosses == 3) { Special = bGentle ? TEXT("DeathHere") : TEXT("DeathThird"); }
		else if (Attempt.bClose) { Special = bGentle ? TEXT("DeathTogether") : TEXT("DeathClose"); }
		else if (Attempt.PeakCombo >= 10) { Special = bGentle ? TEXT("DeathHere") : TEXT("DeathCombo"); }
		else if (!bGentle && Attempt.Seconds <= 10.) { Special = TEXT("DeathWarmup"); }
		else if (!bGentle && Attempt.PeakCombo == 0) { Special = TEXT("DeathNoParry"); }
		if (!Special.IsNone() && !Recent.Contains(Special)) { return Special; }

		// Remap the successful part of the roll to a uniform choice of eligible lines.
		if (Roll >= .4f) { return NAME_None; }
		TArray<FName, TInlineAllocator<12>> Pool;
		if (!bGentle)
		{
			Pool.Append({TEXT("DeathReport"), TEXT("DeathStrategy"), TEXT("DeathWell"), TEXT("DeathPretend")});
			if (Attempt.Round == 1) { Pool.Add(TEXT("DeathEquipment")); }
			if (Attempt.Round == 2) { Pool.Append({TEXT("DeathFloor"), TEXT("DeathWorse")}); }
			if (Attempt.Round == 3) { Pool.Add(TEXT("DeathWorried")); }
			if (Attempt.Seconds <= 10.) { Pool.Add(TEXT("DeathBrief")); }
			if (Attempt.PeakCombo == 0) { Pool.Add(TEXT("DeathBat")); }
			if (Attempt.Deaths > 1) { Pool.Add(TEXT("DeathAgain")); }
		}
		else
		{
			Pool.Append({TEXT("DeathBreathe"), TEXT("DeathHere"), TEXT("DeathTogether"),
				TEXT("DeathTime"), TEXT("DeathReady"), TEXT("DeathAgainSoft")});
			if (!bSupport) { Pool.Add(TEXT("DeathWorried")); }
		}
		Pool.RemoveAll([Recent](FName Row) { return Recent.Contains(Row); });
		if (Pool.IsEmpty()) { return NAME_None; }
		return Pool[FMath::Min(FMath::FloorToInt(Roll / .4f * Pool.Num()), Pool.Num() - 1)];
	}
}
