#pragma once

#include "CoreMinimal.h"

// Non-owning bookkeeping shared by typed pools. World actors and UPROPERTY inventories
// retain ownership; a lease is removed BEFORE deactivation to prevent reentrant returns.
class FRLPoolLeases
{
public:
	void Acquire(UObject* Object)
	{
		if (++AcquisitionsSinceCleanup >= 256)
		{
			for (auto It = Active.CreateIterator(); It; ++It) { if (!It->IsValid()) { It.RemoveCurrent(); } }
			AcquisitionsSinceCleanup = 0;
		}
		Active.Add(Object);
	}
	bool Contains(const UObject* Object) const { return Active.Contains(Object); }
	bool Release(UObject* Object) { return IsValid(Object) && Active.Remove(Object) > 0; }
	void Reset() { Active.Reset(); AcquisitionsSinceCleanup = 0; }
private:
	TSet<TWeakObjectPtr<UObject>> Active;
	int32 AcquisitionsSinceCleanup = 0;
};

namespace RLPoolStorage
{
	// Configurable retention, not an active-object limit. Exhaustion still grows on demand.
	int32 GetMaxInactive();
	bool CanRetain(int32 InactiveCount);
	template<typename T>
	T* PopValid(TArray<TObjectPtr<T>>& Inactive)
	{
		while (!Inactive.IsEmpty())
		{
			T* Object = Inactive.Pop(EAllowShrinking::No);
			if (IsValid(Object)) { return Object; }
		}
		return nullptr;
	}
}
