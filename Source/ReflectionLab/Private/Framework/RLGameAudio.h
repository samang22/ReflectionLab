#pragma once

#include "Subsystems/AudioEngineSubsystem.h"
#include "ActiveSoundUpdateInterface.h"
#include "RLGameAudio.generated.h"

UCLASS()
class URLGameAudio : public UAudioEngineSubsystem, public IActiveSoundUpdateInterface
{
	GENERATED_BODY()
public:
	virtual void NotifyActiveSoundCreated(FActiveSound& Sound) override;
	virtual void NotifyActiveSoundDeleting(const FActiveSound& Sound) override;
	virtual void SubsystemsAdjustParseParams(const FActiveSound& Sound, FSoundParseParameters& Params) override;
private:
	enum class EBus : uint8 { Voice, Music };
	TMap<const FActiveSound*, EBus> Special;
};
