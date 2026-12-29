#pragma once

#include "CoreMinimal.h"

namespace RLVeraVictory
{
	inline FName Select(int32 Round, int32 Losses, bool bHit, bool bClose, FName LastDeathLine, int32 ScriptId = 0)
	{
		if (Round < 1 || Round > 5) { return NAME_None; }
		if (Losses >= 10)
		{
			if (Losses == 10 && LastDeathLine == TEXT("DeathTenth")) { return TEXT("VictoryAfterTenth"); }
			return Losses % 2 ? TEXT("VictoryRetryStay") : TEXT("VictoryRetryLong");
		}
		if (Losses >= 5)
		{
			if (Losses == 5 && LastDeathLine == TEXT("DeathFifth")) { return TEXT("VictoryAfterFifth"); }
			return Round <= 3 && Losses % 2 == 0 ? TEXT("VictoryRetryRelief") : TEXT("VictoryRetryProud");
		}
		if (bClose)
		{
			if (Round >= 4) { return TEXT("VictoryCloseLate"); }
			return Round == 1 ? TEXT("VictoryCloseEarly") : TEXT("VictoryCloseMid");
		}
		if (Losses == 3 && LastDeathLine == TEXT("DeathThird")) { return TEXT("VictoryAfterThird"); }
		if (Losses >= 3) { return TEXT("VictoryRetryGood"); }
		if (Losses == 2) { return TEXT("VictoryRetryEarly"); }
		const TCHAR* Kind = Losses ? TEXT("Standard") : (bHit ? TEXT("First") : TEXT("Perfect"));
		return FName(*FString::Printf(TEXT("Victory%02d%s"), ScriptId > 0 ? ScriptId : Round, Kind));
	}
}
