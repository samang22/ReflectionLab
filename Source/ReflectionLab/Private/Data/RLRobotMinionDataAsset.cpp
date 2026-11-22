#include "Data/RLRobotMinionDataAsset.h"
#include "Data/RLBossLaserDataAsset.h"
#include "Data/RLEnemyMovementDataAsset.h"

bool URLRobotMinionDataAsset::ConsolidateSettings(URLEnemyMovementDataAsset* LegacyMovement)
{
#if WITH_EDITOR
	auto* Movement = MovementSettings ? MovementSettings.Get() : LegacyMovement;
	if (!LaserSettings || !Movement)
	{
		return false;
	}

	if (LaserSettings->GetOuter() != this)
	{
		LaserSettings = DuplicateObject(LaserSettings.Get(), this, TEXT("Laser"));
		LaserSettings->ClearFlags(RF_Public | RF_Standalone);
	}
	if (Movement->GetOuter() != this)
	{
		MovementSettings = DuplicateObject(Movement, this, TEXT("Movement"));
		MovementSettings->ClearFlags(RF_Public | RF_Standalone);
	}
	return true;
#else
	return false;
#endif
}
