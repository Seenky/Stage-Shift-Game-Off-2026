#pragma once

#include "Components/Customization/StageShiftCharacterAppearance.h"
#include "StageCurtainCallTypes.generated.h"

class AStageShiftCharacter;

USTRUCT()
struct FStageCurtainCallRole
{
	GENERATED_BODY()

	UPROPERTY()
	FName Role;
	UPROPERTY()
	TSubclassOf<AStageShiftCharacter> Class;
	UPROPERTY()
	FStageShiftCharacterAppearance Appearance;
};
