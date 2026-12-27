#pragma once

#include "Engine/GameInstance.h"
#include "Framework/RLUserOptions.h"
#include "RLGameInstance.generated.h"

class URLPlayerSaveGame;

UCLASS()
class REFLECTIONLAB_API URLGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	FRLUserOptions Options;
	virtual void OnWorldChanged(UWorld* OldWorld, UWorld* NewWorld) override;
	virtual void Init() override;
	virtual void Shutdown() override;

	UFUNCTION(BlueprintPure, Category="Record")
	URLPlayerSaveGame* GetPlayerRecord();

	void SavePlayerRecord();

	UFUNCTION(BlueprintPure, Category="Settings|Language")
	FString GetGameLanguage() const { return GameLanguage; }

	UFUNCTION(BlueprintCallable, Category="Settings|Language")
	bool SetGameLanguage(const FString& Language);

	bool AreSubtitlesEnabled() const { return bSubtitles; }
	int32 GetSubtitleSize() const { return SubtitleSize; }
	void SetSubtitleOptions(bool bEnabled, int32 Size);
	void RefreshVeraCaption();
	TWeakObjectPtr<class URLVeraCaption> VeraCaption;
	TMap<FString, double> VeraCooldowns;
private:
	TSharedPtr<class ISceneViewExtension, ESPMode::ThreadSafe> GraphicsView;
	bool bSubtitles = true;
	int32 SubtitleSize = 1;
	UPROPERTY(Transient)
	TObjectPtr<URLPlayerSaveGame> PlayerRecord;

	FString RecordSlot;
	bool bRetrySave = false;

	bool ApplyGameLanguage(const FString& Language);
	FString GameLanguage = TEXT("en");
};
