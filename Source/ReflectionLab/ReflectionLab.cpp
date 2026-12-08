// Copyright Epic Games, Inc. All Rights Reserved.

#include "ReflectionLab.h"
#include "Internationalization/StringTableRegistry.h"
#include "Modules/ModuleManager.h"

class FReflectionLabModule : public FDefaultGameModuleImpl
{
public:
	void StartupModule() override
	{
		LOCTABLE_FROMFILE_GAME("RLContent", "ReflectionLabContent", "LocalizationSource/ReflectionLabContent.csv");
	}

	void ShutdownModule() override
	{
		FStringTableRegistry::Get().UnregisterStringTable(TEXT("RLContent"));
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FReflectionLabModule, ReflectionLab, "ReflectionLab");
