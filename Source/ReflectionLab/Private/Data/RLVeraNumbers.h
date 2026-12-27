#pragma once

#include "CoreMinimal.h"

namespace RLVeraNumbers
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

	inline FName SubjectGreeting(int32 SubjectNumber)
	{
		return SubjectNumber == 1 ? TEXT("SubjectWelcome") : TEXT("SubjectReturn");
	}
}
