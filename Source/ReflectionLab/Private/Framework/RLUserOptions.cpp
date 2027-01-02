#include "Framework/RLUserOptions.h"
#include "Framework/RLGameInstance.h"
#include "Engine/World.h"
#include "Engine/Scene.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* Section = TEXT("ReflectionLab.Options");
	struct FFloatOption
	{
		const TCHAR* Key;
		float FRLUserOptions::* Field;
		float Min = 0, Max = 1;
	};
	const FFloatOption Floats[] = {
		{TEXT("CameraDistance"), &FRLUserOptions::CameraDistance, FRLUserOptions::MinCameraDistance, FRLUserOptions::MaxCameraDistance},
		{TEXT("Sensitivity"), &FRLUserOptions::Sensitivity, .1f, 3.f},
		{TEXT("AimSensitivity"), &FRLUserOptions::AimSensitivity, .1f, 1.5f},
		{TEXT("CursorScale"), &FRLUserOptions::CursorScale, .5f, 2.f},
		{TEXT("Master"), &FRLUserOptions::Master}, {TEXT("Effects"), &FRLUserOptions::Effects},
		{TEXT("Voice"), &FRLUserOptions::Voice}, {TEXT("Music"), &FRLUserOptions::Music},
		{TEXT("Bloom"), &FRLUserOptions::Bloom}, {TEXT("MotionBlur"), &FRLUserOptions::MotionBlur},
		{TEXT("Shake"), &FRLUserOptions::Shake}, {TEXT("Flash"), &FRLUserOptions::Flash},
		{TEXT("CaptionOpacity"), &FRLUserOptions::CaptionOpacity}
	};
}

void FRLUserOptions::ScalePostProcess(FPostProcessSettings& Settings) const
{
	// Adjust the blended camera result without touching emissive materials or warning colors.
	Settings.BloomIntensity *= Bloom;
	Settings.MotionBlurAmount *= MotionBlur;
}

const FRLUserOptions& FRLUserOptions::Get(const UObject* Context)
{
	const auto* World = Context ? Context->GetWorld() : nullptr;
	const auto* Game = World ? World->GetGameInstance<URLGameInstance>() : nullptr;
	static const FRLUserOptions Defaults;
	return Game ? Game->Options : Defaults;
}

const TArray<FKey>& FRLUserOptions::DefaultKeys()
{
	static const TArray<FKey> Values{EKeys::W,EKeys::S,EKeys::A,EKeys::D,EKeys::LeftMouseButton,EKeys::SpaceBar};
	return Values;
}

bool FRLUserOptions::CanBind(FKey Key)
{
	if (!Key.IsValid() || Key == EKeys::P) { return false; }
	const FString Name = Key.ToString();
	return (Name.Len() == 1 && FChar::IsAlpha(Name[0])) || Key == EKeys::SpaceBar ||
		Key == EKeys::LeftShift || Key == EKeys::LeftControl || Key == EKeys::Up || Key == EKeys::Down ||
		Key == EKeys::Left || Key == EKeys::Right || (Key.IsMouseButton() && !Key.IsAxis1D());
}

FKey FRLUserOptions::Translate(FKey Key) const
{
	const int32 Index = Keys.IndexOfByKey(Key);
	if (Index != INDEX_NONE) { return DefaultKeys()[Index]; }
	return DefaultKeys().Contains(Key) ? EKeys::Invalid : Key;
}

bool FRLUserOptions::AdjustCameraDistance(FKey Key)
{
	if (bAutoZoom || Keys.Contains(Key)) { return false; }
	float Next = CameraDistance;
	if (Key == EKeys::MouseScrollUp) { Next -= CameraDistanceStep; }
	else if (Key == EKeys::MouseScrollDown) { Next += CameraDistanceStep; }
	else if (Key == EKeys::MiddleMouseButton) { Next = DefaultCameraDistance; }
	Next = FMath::Clamp(Next, MinCameraDistance, MaxCameraDistance);
	if (Next == CameraDistance) { return false; }
	CameraDistance = Next;
	return true;
}

void FRLUserOptions::Load(const FString& Ini)
{
	if (!GConfig) { return; }
	for (const auto& Option : Floats)
	{
		float Value;
		if (GConfig->GetFloat(Section, Option.Key, Value, Ini) && FMath::IsFinite(Value))
		{
			this->*Option.Field = FMath::Clamp(Value, Option.Min, Option.Max);
		}
	}
	GConfig->GetBool(Section, TEXT("AutoZoom"), bAutoZoom, Ini);
	TArray<FString> Names;
	GConfig->GetArray(Section, TEXT("Bindings"), Names, Ini);
	TArray<FKey> Saved;
	for (const auto& Name : Names)
	{
		const FKey Key{FName(*Name)};
		if (CanBind(Key)) { Saved.AddUnique(Key); }
	}
	if (Saved.Num() == DefaultKeys().Num() && Names.Num() == Saved.Num()) { Keys = MoveTemp(Saved); }
}

void FRLUserOptions::Save(const FString& Ini) const
{
	if (!GConfig) { return; }
	for (const auto& Option : Floats) { GConfig->SetFloat(Section, Option.Key, this->*Option.Field, Ini); }
	GConfig->RemoveKey(Section, TEXT("Damage"), Ini); // Retire the legacy HUD toggle.
	GConfig->SetBool(Section, TEXT("AutoZoom"), bAutoZoom, Ini);
	TArray<FString> Names;
	for (const FKey& Key : Keys) { Names.Add(Key.ToString()); }
	GConfig->SetArray(Section, TEXT("Bindings"), Names, Ini);
	GConfig->Flush(false, Ini);
}
