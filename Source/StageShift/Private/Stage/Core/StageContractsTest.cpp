#include "Stage/Core/StageActorAvailability.h"
#include "Stage/Core/StagePropRequest.h"
#include "Stage/Core/StageBindingSnapshot.h"
#include "Stage/Core/Data/StageData.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageActorAvailabilityTest, "StageShift.Contracts.ActorAvailability",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageActorAvailabilityTest::RunTest(const FString& Parameters)
{
	using EBlock = EStageAvailabilityBlock;
	FStageActorAvailability Availability;
	TestFalse(TEXT("New actor has no block"), Availability.IsBlocked(EBlock::PhysicalRecovery | EBlock::Movement));
	const auto Fall = Availability.Add(EBlock::PhysicalRecovery | EBlock::Movement);
	const auto Obstacle = Availability.Add(EBlock::Movement);
	const auto OtherActor = FStageActorAvailability().Add(EBlock::Movement);
	TestFalse(TEXT("A foreign handle cannot change the actor"), Availability.Remove(OtherActor));
	TestFalse(TEXT("The obstacle does not restrict speech"), Availability.IsBlocked(EBlock::Speech));
	TestTrue(TEXT("Fall is active"), Availability.IsBlocked(EBlock::PhysicalRecovery));
	TestTrue(TEXT("Recovery removes only the fall"), Availability.Remove(Fall));
	TestFalse(TEXT("Physical recovery has ended"), Availability.IsBlocked(EBlock::PhysicalRecovery));
	TestTrue(TEXT("The obstacle still blocks movement"), Availability.IsBlocked(EBlock::Movement));
	const auto NewFall = Availability.Add(EBlock::PhysicalRecovery | EBlock::Movement);
	TestFalse(TEXT("A stale recovery does not remove a new fall"), Availability.Remove(Fall));
	TestTrue(TEXT("Remove the obstacle independently"), Availability.Remove(Obstacle));
	TestTrue(TEXT("The new fall still blocks movement"), Availability.IsBlocked(EBlock::Movement));
	TestTrue(TEXT("Release the last cause"), Availability.Remove(NewFall));
	TestFalse(TEXT("Movement is restored"), Availability.IsBlocked(EBlock::Movement));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStagePropRequestTest, "StageShift.Contracts.PropRequestWindow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStagePropRequestTest::RunTest(const FString& Parameters)
{
	FStagePropRequest Request;
	TestFalse(TEXT("No admission before a request is published"), Request.IsOpenAt(1.0));
	Request.Id = FDelegateHandle(FDelegateHandle::GenerateNewHandle);
	TestTrue(TEXT("An untimed request can receive a handoff"), Request.IsOpenAt(1.0));
	TestFalse(TEXT("An untimed request cannot catch a throw"), Request.IsOpenAt(1.0, true));
	Request.Window.Emplace(2.0, 5.0);
	TestFalse(TEXT("Before the opening"), Request.IsOpenAt(1.99, true));
	TestTrue(TEXT("At the opening"), Request.IsOpenAt(2.0, true));
	TestTrue(TEXT("Just before the deadline"), Request.IsOpenAt(4.99, true));
	TestFalse(TEXT("At the deadline"), Request.IsOpenAt(5.0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageBindingSnapshotTest, "StageShift.Contracts.BindingSnapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageBindingSnapshotTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	UWorld* OtherWorld = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		OtherWorld->DestroyWorld(false);
	};
	AActor* First = World->SpawnActor<AActor>();
	AActor* Second = World->SpawnActor<AActor>();
	AActor* Foreign = OtherWorld->SpawnActor<AActor>();
	const FName Role(TEXT("Courier"));
	const FName Item(TEXT("Parcel"));
	const FName Invalid(TEXT("OutsideWorld"));
	const TMap<FName, AActor*> Roles{{Role, First}};
	TMap<FName, TObjectPtr<AActor>> Targets{{Item, First}, {Invalid, Foreign}};

	FStageExecutionContext Run;
	Run.Bindings = MakeShared<FStageBindingSnapshot>(World, Roles, Targets);
	Targets[Item] = Second;
	FStageExecutionContext Validation;
	Validation.Bindings = MakeShared<FStageBindingSnapshot>(World, Roles, Targets);

	TestTrue(TEXT("Validation uses its own bindings"), Validation.FindTarget(Item) == Second);
	TestTrue(TEXT("Validation does not modify the live run"), Run.FindTarget(Item) == First);
	TestTrue(TEXT("The copied context has the same scene"), FStageExecutionContext(Run).FindRole(Role) == First);
	TestNull(TEXT("Actor from another world is not a valid binding"), Run.FindTarget(Invalid));
	First->Destroy();
	TestNull(TEXT("Destroyed target is unavailable"), Run.FindTarget(Item));
	TestTrue(TEXT("Another snapshot stays independent"), Validation.FindTarget(Item) == Second);
	return true;
}

#endif
