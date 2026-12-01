#include "StatusesComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TestReadyParent, "StatusComponent.Test.Ready");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TestReadyChild, "StatusComponent.Test.Ready.Child");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TestBusy, "StatusComponent.Test.Busy");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatusesComponentQueriesTest, "StageShift.Statuses.QueriesAndTemporaryStatuses",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStatusesComponentQueriesTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Owner = World->SpawnActor<AActor>();
	auto* Statuses = NewObject<UStatusesComponent>(Owner);
	Statuses->RegisterComponent();
	const FGameplayTag Parent = TAG_TestReadyParent;
	const FGameplayTag Child = TAG_TestReadyChild;
	const FGameplayTag Busy = TAG_TestBusy;

	TestFalse(TEXT("Normal status components do not tick for debug"), Statuses->IsComponentTickEnabled());
	Statuses->AddConstantStatuses(Child.GetSingleTagContainer());
	TestTrue(TEXT("Explicit child status is present"), Statuses->GetIsContainStatus(Child));
	TestFalse(TEXT("The parent was not added as an explicit status"), Statuses->GetIsContainStatus(Parent));
	TestTrue(TEXT("The parent matches hierarchically"), Statuses->GetIsContainStatus(Parent, false));

	FGameplayTagContainer Both = Parent.GetSingleTagContainer();
	Both.AddTag(Busy);
	TestTrue(TEXT("Any hierarchical match"), Statuses->GetIsContainStatuses(Both, false, false));
	TestFalse(TEXT("Not all hierarchical matches"), Statuses->GetIsContainStatuses(Both, true, false));
	TestTrue(TEXT("Inversion negates the complete condition"), Statuses->GetIsContainStatuses(Both, true, false, true));

	const FStatusesInfo Entry(Busy.GetSingleTagContainer(), Temporary, 2.0f);
	Statuses->AddStatusesWithInfo(FStatusesInfoArray({Entry}));
	TEnumAsByte<EStatusState> State = Constant;
	TestTrue(TEXT("Temporary status is added"), Statuses->GetStatusState(Busy, State));
	TestTrue(TEXT("Temporary status has a timer"), State == Temporary);
	TestTrue(TEXT("All hierarchical matches after adding the second status"), Statuses->GetIsContainStatuses(Both, true, false));
	Statuses->RemoveStatuses(Busy.GetSingleTagContainer());
	TestFalse(TEXT("Removing a temporary status clears its record"), Statuses->GetStatusState(Busy, State));
	TestTrue(TEXT("Removal preserves other status sources"), Statuses->GetIsContainStatus(Child));
	return true;
}

#endif
