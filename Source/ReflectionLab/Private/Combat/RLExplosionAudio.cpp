#include "Combat/RLExplosionAudio.h"
#include "Engine/World.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

USoundBase* FRLExplosionAudio::Resolve(double Now, USoundBase* Sound, float& Volume, float& Pitch)
{
	if (!IsValid(Sound) || Volume <= 0.f) { return nullptr; }
	// Use audio time so slow motion does not alter the spacing between audible bursts.
	// Avoid classifying an exact 80/200/400 ms boundary as the preceding band.
	const double Gap = LastStart < 0. || Now < LastStart ? 1. : Now - LastStart + UE_DOUBLE_SMALL_NUMBER;
	if (Gap < .08) { return nullptr; }

	if (Source == Sound && !Variations.IsEmpty())
	{
		TArray<USoundBase*, TInlineAllocator<4>> Choices;
		for (USoundBase* Clip : Variations)
		{
			if (IsValid(Clip)) { Choices.AddUnique(Clip); }
		}
		if (Choices.Num() > 1) { Choices.RemoveSingleSwap(Previous.Get()); }
		if (Choices.Num()) { Sound = Choices[FMath::RandHelper(Choices.Num())]; }
	}
	const float Gain = Gap < .20 ? .4f : Gap < .40 ? .65f : 1.f;
	Volume *= Gain * FMath::FRandRange(.95f, 1.05f);
	Pitch = FMath::FRandRange(.94f, 1.06f);
	Previous = Sound;
	LastStart = Now;
	return Sound;
}

USoundConcurrency* FRLExplosionAudio::GetLimit(UObject* Outer)
{
	if (!Limit)
	{
		Limit = NewObject<USoundConcurrency>(Outer);
		Limit->Concurrency.SetMaxCount(2);
		Limit->Concurrency.bLimitToOwner = false;
		Limit->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
		Limit->Concurrency.VoiceStealReleaseTime = .02f;
	}
	return Limit;
}

void FRLExplosionAudio::Play(UWorld* World, USoundBase* Sound, const FVector& Location, float Volume)
{
	if (!World || !Sound || Volume <= 0.f || World->GetNetMode() == NM_DedicatedServer) { return; }
	auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
	if (!Mode)
	{
		UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, Volume);
		return;
	}
	auto& Audio = Mode->ExplosionAudio;
	float Pitch = 1.f;
	if (USoundBase* Clip = Audio.Resolve(World->GetAudioTimeSeconds(), Sound, Volume, Pitch))
	{
		UGameplayStatics::PlaySoundAtLocation(World, Clip, Location, FRotator::ZeroRotator,
			Volume, Pitch, 0.f, nullptr, Audio.GetLimit(Mode));
	}
}
