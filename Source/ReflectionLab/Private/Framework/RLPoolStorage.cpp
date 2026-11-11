#include "Framework/RLPoolStorage.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> MaxInactive(TEXT("rl.Pool.MaxInactivePerBucket"), 256,
		TEXT("Maximum retained inactive objects per class/system bucket; 0 is unlimited. Active objects are never evicted."));
}

int32 RLPoolStorage::GetMaxInactive() { return FMath::Max(0, MaxInactive.GetValueOnGameThread()); }
bool RLPoolStorage::CanRetain(int32 InactiveCount)
{
	const int32 Limit = GetMaxInactive();
	return Limit == 0 || InactiveCount < Limit;
}
