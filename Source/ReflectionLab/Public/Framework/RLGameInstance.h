#pragma once

#include "Engine/GameInstance.h"
#include "RLGameInstance.generated.h"

UCLASS()
class REFLECTIONLAB_API URLGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	UFUNCTION(BlueprintPure, Category="Settings|Language")
	FString GetGameLanguage() const { return GameLanguage; }

	UFUNCTION(BlueprintCallable, Category="Settings|Language")
	bool SetGameLanguage(const FString& Language);

private:
	bool ApplyGameLanguage(const FString& Language);
	FString GameLanguage = TEXT("en");
};
