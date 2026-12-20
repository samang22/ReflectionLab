#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
class ARLPlayerCharacter;
class ARLPlayerController;
class ARLProjectile;

// Per controller, never written to defaults, assets or the player's save slot.
struct FRLLabTuning
{
	enum EKey { Walk, Acceleration, Camera, Incoming, Range, Bat, ParryDelay, RollDelay, RollRate,
		EnemyDelay, ShotSpeed, Exposure, Count };
	struct FSpec { const TCHAR* Label; int32 Min; int32 Max; };
	static const FSpec Specs[Count];
	static FRLLabTuning* Find(const UWorld* World);
	static float Scale(const UWorld* World, EKey Key);
	static void Command(const TArray<FString>& Args, UWorld* World);
	static bool Allowed(const ARLPlayerController& Controller);

	FRLLabTuning();
	int32 Get(EKey Key) const { return Values[Key]; }
	void Set(EKey Key, int32 Percent);
	void Reset();
	bool Save(bool bSlotB) const;
	bool Load(bool bSlotB);
	FString Encode() const;
	bool Decode(const FString& Data);
	void Apply(ARLPlayerCharacter& Player);
	bool HasAppliedTo(const ARLPlayerCharacter* Player) const;
	bool Fire(ARLPlayerCharacter& Player);
	void ClearShot();
	void Draw(const ARLPlayerCharacter& Player) const;

private:
	int32 Values[Count];
	TWeakObjectPtr<ARLPlayerCharacter> BoundPlayer;
	float BaseSpeed = 0.f;
	float BaseAcceleration = 0.f;
	float BaseFOV = 0.f;
	TWeakObjectPtr<ARLProjectile> Probe;
	uint64 ProbeSerial = 0;
};
#endif
