#pragma once

#include "CoreMinimal.h"
#include "RLExplosionAudio.generated.h"

class USoundBase;
class USoundConcurrency;

// Shared by all explosion emitters for one play world, independently of actor pooling.
USTRUCT(BlueprintType)
struct FRLExplosionAudio
{
	GENERATED_BODY()

	// Only replace this sound. Custom sounds assigned to other projectiles stay intact.
	UPROPERTY(EditDefaultsOnly, Category="Explosion")
	TObjectPtr<USoundBase> Source;

	UPROPERTY(EditDefaultsOnly, Category="Explosion")
	TArray<TObjectPtr<USoundBase>> Variations;

	static void Play(UWorld* World, USoundBase* Sound, const FVector& Location, float Volume);

private:
	friend class FRLExplosionAudioTest;
	USoundBase* Resolve(double Now, USoundBase* Sound, float& Volume, float& Pitch);
	USoundConcurrency* GetLimit(UObject* Outer);

	UPROPERTY(Transient)
	TObjectPtr<USoundConcurrency> Limit;
	TWeakObjectPtr<USoundBase> Previous;
	double LastStart = -1.;
};
