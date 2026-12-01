#include "StageScenarioGraphAdapter.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "StageGraphClipboard.h"
#include "Editor.h"
#include "Misc/AutomationTest.h"
#include "Scenario/StageScenarioEdGraph.h"
#include "Stage/Commands/StageWaitCommand.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageScenarioEditingTest, "StageShift.Editor.ScenarioTransactions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageScenarioEditingTest::RunTest(const FString& Parameters)
{
	auto* Scenario = NewObject<UStageDataAsset>(GetTransientPackage(), NAME_None, RF_Transactional);
	Scenario->StageKey = TEXT("Test.ScenarioTransactions");
	const FName Courier(TEXT("Courier"));
	const FName Host(TEXT("Host"));
	Scenario->RoleIds = {Courier, Host};
	Scenario->MainDuration = 30.0f;

	FStageScenarioGraphAdapter Adapter(Scenario);
	if (!TestTrue(TEXT("Add the first authored step"), Adapter.AddTypedStep(UStageWaitCommand::StaticClass(), Courier))
	    || !TestTrue(TEXT("Add the success path"), Adapter.AddTypedStep(UStageWaitCommand::StaticClass(), Host))
	    || !TestTrue(TEXT("Add the failure path"), Adapter.AddTypedStep(UStageWaitCommand::StaticClass(), Host))) return false;

	auto* Graph = NewObject<UStageScenarioEdGraph>();
	Adapter.BuildView(Graph);
	auto FindStep = [Graph](int32 Index) -> UStageScenarioEdNode*
	{
		for (UEdGraphNode* Node : Graph->Nodes)
			if (auto* Step = Cast<UStageScenarioEdNode>(Node); Step && Step->StepIndex == Index && !Step->IsDraft()) return Step;
		return nullptr;
	};

	auto* Entry = FindStep(0);
	auto* Success = FindStep(1);
	auto* Failure = FindStep(2);
	if (!TestNotNull(TEXT("The editor projects the entry action"), Entry)
	    || !TestNotNull(TEXT("The editor projects the success path"), Success)
	    || !TestNotNull(TEXT("The editor projects the failure path"), Failure)) return false;
	TestTrue(TEXT("Connect the alternate exit"), Adapter.ConnectStep(Failure, Entry, true));
	TestTrue(TEXT("Success and failure can finish separately"), Adapter.ConnectStep(nullptr, Success, false));
	TestFalse(TEXT("Reject a cycle"), Adapter.ConnectStep(Entry, Failure, false));
	TestEqual(TEXT("Rejected connection does not alter the previous exit"), Scenario->Steps[2].ThenStepId, NAME_None);

	Adapter.BuildView(Graph);
	Success = FindStep(1);
	if (!TestNotNull(TEXT("The success action survives a graph rebuild"), Success)) return false;
	const auto& Original = Scenario->Steps[1];
	const FGuid OriginalGuid = Original.EditorGuid;
	FString Clipboard;
	if (!TestTrue(TEXT("Copy the success action"), FStageGraphClipboard::Copy(Graph, {Success}, Clipboard))
	    || !TestTrue(TEXT("Paste without connecting to runtime"), FStageGraphClipboard::Paste(Graph, Clipboard, FVector2D(640, 200), true)))
		return false;
	TestEqual(TEXT("Detached paste keeps runtime steps unchanged"), Scenario->Steps.Num(), 3);
	if (!TestEqual(TEXT("Detached paste creates one draft"), Scenario->EditorDrafts.Num(), 1)) return false;
	const auto& Paste = Scenario->EditorDrafts[0];
	TestTrue(TEXT("The pasted draft gets its own identity"), Paste.Id.IsValid() && Paste.Id != OriginalGuid);
	const UStageMemberCommand* Copy = Paste.GetCommand();
	TestTrue(TEXT("Pasted commands are owned by the destination scenario"), Copy && Copy->GetOuter() == Scenario);

	if (!TestNotNull(TEXT("Editor can undo and redo the paste"), GEditor)) return false;
	GEditor->UndoTransaction();
	TestEqual(TEXT("Undo removes the draft"), Scenario->EditorDrafts.Num(), 0);
	TestEqual(TEXT("Undo preserves the playable graph"), Scenario->Steps.Num(), 3);
	GEditor->RedoTransaction();
	TestEqual(TEXT("Redo restores the draft"), Scenario->EditorDrafts.Num(), 1);
	TestEqual(TEXT("Redo preserves the playable graph"), Scenario->Steps.Num(), 3);
	return true;
}

#endif
