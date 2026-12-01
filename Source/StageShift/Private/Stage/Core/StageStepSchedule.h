#pragma once

#include "CoreMinimal.h"

struct FStageStep;

namespace StageStepSchedule
{
	// Ordered playback uses array order. Linked playback gives the primary route priority at joins.
	bool Build(TConstArrayView<FStageStep> Steps, bool bUseStepLinks, FName EntryStepId, TConstArrayView<float> Durations, TArray<float>& OutStarts);
}
