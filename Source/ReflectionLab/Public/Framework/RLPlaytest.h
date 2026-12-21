#pragma once

#include "CoreMinimal.h"

// One recorder per run stats component. Nothing is written to player saves.
struct FRLPlaytest
{
#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
	static void Event(const UObject* Context, const TCHAR* Name, float Value = 1.f);
	void Begin(const UObject* Context, int32 Round, int32 Wave, bool bBoss, float Health);
	void End(const UObject* Context, const TCHAR* Result, float Health);
	void Record(double Seconds, const TCHAR* Name, float Value);
	FString Summary() const;

private:
	FString Folder;
	FString Prefix;
	FString Events;
	TMap<FString, float> Totals;
	TMap<FIntPoint, int32> Attempts;
	FString LastHit;
	double Start = 0;
	int32 Sequence = 0;
#else
	static void Event(const UObject*, const TCHAR*, float = 1.f) {}
	void Begin(const UObject*, int32, int32, bool, float) {}
	void End(const UObject*, const TCHAR*, float) {}
#endif
};
