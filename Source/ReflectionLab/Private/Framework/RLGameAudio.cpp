#include "Framework/RLGameAudio.h"
#include "Framework/RLUserOptions.h"
#include "ActiveSound.h"
#include "AudioThread.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"

namespace
{
	// Leave the user's voice slider and mute intact, including spoken number fragments.
	constexpr float VeraGain = 1.8f; // +5.1 dB

	// Only accessed on the audio thread. Never adjust editor previews or another PIE world.
	struct FChannelLevels { float Effects, Voice, Music; };
	TMap<uint32, FChannelLevels> Levels;
}

void FRLUserOptions::PublishAudio(UWorld* World) const
{
	if (!World || !World->IsGameWorld()) { return; }
	const FChannelLevels Mix{Master * Effects, Master * Voice * VeraGain, Master * Music};
	FAudioThread::RunCommandOnAudioThread([Id = World->GetUniqueID(), Mix] { Levels.Add(Id, Mix); });
}

void FRLUserOptions::ForgetAudio(UWorld* World)
{
	if (!World) { return; }
	FAudioThread::RunCommandOnAudioThread([Id = World->GetUniqueID()] { Levels.Remove(Id); });
}

void URLGameAudio::NotifyActiveSoundCreated(FActiveSound& Sound)
{
	if (!Sound.GetSound() || !Levels.Contains(Sound.GetWorldID())) { return; }
	const FString Name = Sound.GetSound()->GetName();
	if (Name.StartsWith(TEXT("SW_Vera_"))) { Special.Add(&Sound, EBus::Voice); }
	else if (Name.StartsWith(TEXT("BGM_")) || Name.StartsWith(TEXT("MUS_"))) { Special.Add(&Sound, EBus::Music); }
}

void URLGameAudio::NotifyActiveSoundDeleting(const FActiveSound& Sound)
{
	Special.Remove(&Sound);
}

void URLGameAudio::SubsystemsAdjustParseParams(const FActiveSound& Sound, FSoundParseParameters& Params)
{
	if (const auto* Mix = Levels.Find(Sound.GetWorldID()))
	{
		const auto* Bus = Special.Find(&Sound);
		Params.VolumeMultiplier *= !Bus ? Mix->Effects : (*Bus == EBus::Voice ? Mix->Voice : Mix->Music);
	}
}
