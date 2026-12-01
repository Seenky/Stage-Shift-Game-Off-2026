// Copyright Epic Games, Inc. All Rights Reserved.

#include "StageShift.h"
#include "HAL/PlatformMisc.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"

class FStageShiftModule final : public FDefaultGameModuleImpl
{
public:
	void StartupModule() override
	{
		FDefaultGameModuleImpl::StartupModule();
#if PLATFORM_WINDOWS
		// Proton exposes Steam Input gamepad emulation through XInput.
		if (FPlatformMisc::IsWine())
			GConfig->SetString(TEXT("/Script/Engine.InputSettings"), TEXT("DefaultPreferredInputAPIList"), TEXT("XInput"), GInputIni);
#endif
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FStageShiftModule, StageShift, "StageShift");
