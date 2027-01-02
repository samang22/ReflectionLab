#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

struct FRLUserOptions
{
	float Sensitivity = 1, AimSensitivity = 1, CursorScale = 1;
	float Master = 1, Effects = 1, Voice = 1, Music = 1;
	static constexpr float MinRenderPercent = 70.f;
	float Bloom = 1, MotionBlur = 1;
	float Shake = 1, Flash = 1, CaptionOpacity = .81f;
	bool bAutoZoom = true;
	static constexpr float MinCameraDistance = 1500.f;
	static constexpr float MaxCameraDistance = 3000.f;
	static constexpr float DefaultCameraDistance = 1950.f;
	static constexpr float CameraDistanceStep = 150.f;
	float CameraDistance = DefaultCameraDistance;
	TArray<FKey> Keys = DefaultKeys();

	static const TArray<FKey>& DefaultKeys();
	static bool CanBind(FKey Key);
	FKey Translate(FKey Key) const;
	bool AdjustCameraDistance(FKey Key);
	void Load(const FString& Ini = GGameUserSettingsIni);
	void Save(const FString& Ini = GGameUserSettingsIni) const;
	void ScalePostProcess(struct FPostProcessSettings& Settings) const;
	void PublishAudio(UWorld* World) const;
	static void ForgetAudio(UWorld* World);
	static const FRLUserOptions& Get(const UObject* Context);
};
