#include "StageStepSchedule.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Stage/Core/Data/StageDataAsset.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageStepScheduleTest, "StageShift.Contracts.StepSchedule", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageStepScheduleTest::RunTest(const FString& Parameters)
{
	auto* Scenario = NewObject<UStageDataAsset>();
	Scenario->Steps.SetNum(4);
	const FName Entry(TEXT("Entry")), Primary(TEXT("Primary")), Fallback(TEXT("Fallback")), Join(TEXT("Join"));
	Scenario->Steps[0].StepId = Entry;
	Scenario->Steps[1].StepId = Primary;
	Scenario->Steps[2].StepId = Fallback;
	Scenario->Steps[3].StepId = Join;
	Scenario->Steps[0].ThenStepId = Primary;
	Scenario->Steps[0].FailedStepId = Fallback;
	Scenario->Steps[1].ThenStepId = Join;
	Scenario->Steps[2].ThenStepId = Join;
	Scenario->EntryStepId = Entry;
	const float Durations[] = {2.0f, 3.0f, 9.0f, 1.0f};
	TArray<float> Starts;
	Scenario->bUseStepLinks = false;
	if (!TestTrue(TEXT("Legacy linear plan"), StageStepSchedule::Build(Scenario->Steps, Scenario->bUseStepLinks, Scenario->EntryStepId, Durations, Starts))) return false;
	TestEqual(TEXT("Legacy steps run in chronological order"), Starts[3], 14.0f);
	Scenario->bUseStepLinks = true;
	if (!TestTrue(TEXT("Linked plan"), StageStepSchedule::Build(Scenario->Steps, Scenario->bUseStepLinks, Scenario->EntryStepId, Durations, Starts))) return false;
	TestEqual(TEXT("Fallback begins after its predecessor"), Starts[2], 2.0f);
	TestEqual(TEXT("A longer detour must not move the primary join"), Starts[3], 5.0f);
	TestFalse(TEXT("Reject plan inputs with mismatched cardinality"), StageStepSchedule::Build(Scenario->Steps, true, Entry, {}, Starts));
	return true;
}

#endif
