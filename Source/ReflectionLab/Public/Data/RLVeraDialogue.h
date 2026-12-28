#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RLVeraDialogue.generated.h"

class USoundWave;

USTRUCT(BlueprintType)
struct REFLECTIONLAB_API FRLVeraLine : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VERA")
	FString English;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VERA", meta=(MultiLine=true))
	FString Korean;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VERA")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VERA", meta=(ClampMin="0"))
	float RepeatCooldown = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VERA", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Expression = 0.5f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VERA")
	TSoftObjectPtr<USoundWave> Voice;
};

UCLASS()
class REFLECTIONLAB_API URLVeraDialogue : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="VERA", meta=(WorldContext="WorldContextObject"))
	static bool PlayVeraLine(const UObject* WorldContextObject, UDataTable* Table, FName RowName);

	static bool PlaySubjectGreeting(const UObject* Context, UDataTable* Counts, int32 SubjectNumber);
	static bool PlayRetryTrial(const UObject* Context, UDataTable* Counts, int32 SubjectNumber,
		const FRLVeraLine* Comment);
	static bool PlayDeathCount(const UObject* Context, UDataTable* Counts, int64 DeathCount,
		const FRLVeraLine* Reaction);

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category="VERA", meta=(DevelopmentOnly))
	static bool BindGeneratedVoice(UDataTable* Table, FName RowName, const FString& English, float Expression, USoundWave* Voice);
#endif
};
