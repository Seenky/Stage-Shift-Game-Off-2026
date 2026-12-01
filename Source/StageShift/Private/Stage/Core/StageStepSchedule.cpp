#include "StageStepSchedule.h"

#include "Stage/Core/Data/StageData.h"

bool StageStepSchedule::Build(TConstArrayView<FStageStep> Steps, bool bUseStepLinks, FName EntryStepId, TConstArrayView<float> Durations, TArray<float>& OutStarts)
{
	if (Steps.Num() != Durations.Num())
	{
		OutStarts.Reset();
		return false;
	}
	OutStarts.Init(-1.0f, Durations.Num());
	const auto Advance = [&Durations, &OutStarts](int32 Index, float& Time)
	{
		OutStarts[Index] = Time;
		Time += Durations[Index];
		return FMath::IsFinite(Time);
	};

	if (!bUseStepLinks)
	{
		float Time = 0.0f;
		for (int32 Index = 0; Index < Durations.Num(); ++Index)
			if (!Advance(Index, Time)) return false;
		return true;
	}

	TMap<FName, int32> StepById;
	StepById.Reserve(Steps.Num());
	for (int32 Index = 0; Index < Steps.Num(); ++Index)
		StepById.Add(Steps[Index].StepId, Index);
	const auto FindStep = [&StepById](FName Id) -> int32
	{
		if (Id.IsNone()) return INDEX_NONE;
		const int32* Index = StepById.Find(Id);
		return Index ? *Index : INDEX_NONE;
	};

	TArray<int32> Planned;
	Planned.Reserve(Steps.Num());
	const auto PlanRoute = [&](int32 Index, float Time)
	{
		while (Steps.IsValidIndex(Index) && OutStarts[Index] < 0.0f)
		{
			if (!Advance(Index, Time)) return false;
			Planned.Add(Index);
			Index = FindStep(Steps[Index].ThenStepId);
		}
		return true;
	};
	if (!PlanRoute(FindStep(EntryStepId), 0.0f)) return false;
	for (int32 Cursor = 0; Cursor < Planned.Num(); ++Cursor)
	{
		const int32 Index = Planned[Cursor];
		if (!PlanRoute(FindStep(Steps[Index].FailedStepId), OutStarts[Index] + Durations[Index])) return false;
	}
	return true;
}
