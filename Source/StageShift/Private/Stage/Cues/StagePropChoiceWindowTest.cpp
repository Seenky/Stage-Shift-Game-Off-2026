#include "StagePropChoiceWindow.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStagePropChoiceWindowTest, "StageShift.Cues.PropChoice.SharedDeadline",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStagePropChoiceWindowTest::RunTest(const FString& Parameters)
{
	const TOptional<TRange<double>> Window(TRange<double>::Inclusive(2.0, 5.0));
	TestFalse(TEXT("No choice without an active pickup window"), StagePropChoice::GetOpenDeadline({}, 3.0).IsSet());
	TestFalse(TEXT("The alternatives do not appear in advance"), StagePropChoice::GetOpenDeadline(Window, 1.99).IsSet());
	TestEqual(TEXT("Choice opens at the beginning of the pickup window"),
	    StagePropChoice::GetOpenDeadline(Window, 2.0).Get(0.0), 5.0);
	TestEqual(TEXT("The deadline stays fixed while the choice is open"),
	    StagePropChoice::GetOpenDeadline(Window, 4.99).Get(0.0), 5.0);
	TestFalse(TEXT("Neither option survives past the shared deadline"), StagePropChoice::GetOpenDeadline(Window, 5.0).IsSet());
	const TOptional<TRange<double>> Unbounded(TRange<double>::All());
	TestFalse(TEXT("An open-ended range has no choice countdown"), StagePropChoice::GetOpenDeadline(Unbounded, 3.0).IsSet());
	return true;
}

#endif
