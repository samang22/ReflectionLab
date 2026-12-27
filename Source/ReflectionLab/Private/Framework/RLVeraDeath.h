#pragma once

#include "CoreMinimal.h"

namespace RLVeraDeath
{
	inline FName NumberRow(int32 Number)
	{
		return FName(*FString::Printf(TEXT("Number%03d"), Number));
	}

	inline TArray<int32> NumberParts(int64 Count)
	{
		TArray<int32> Parts;
		if (Count <= 0) { return Parts; }
		// For totals beyond the recorded vocabulary, read the exact digits.
		if (Count >= 1000000)
		{
			for (TCHAR Digit : LexToString(Count)) { Parts.Add(Digit - TEXT('0')); }
			return Parts;
		}
		auto AddGroup = [&Parts](int32 Group)
		{
			if (Group >= 100) { Parts.Add(Group / 100 * 100); }
			if (Group % 100) { Parts.Add(Group % 100); }
		};
		if (Count >= 1000)
		{
			AddGroup(static_cast<int32>(Count / 1000));
			Parts.Add(1000);
		}
		AddGroup(static_cast<int32>(Count % 1000));
		return Parts;
	}

	struct FAttempt
	{
		int32 Round;
		int32 Deaths;
		int32 BossLosses;
		int32 PeakCombo;
		double Seconds;
		bool bClose;
	};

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
