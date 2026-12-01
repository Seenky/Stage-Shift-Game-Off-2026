// Fill out your copyright notice in the Description page of Project Settings.

#include "Stage/Core/Data/StageData.h"

#include "Stage/Core/StageBindingSnapshot.h"

UE_DEFINE_GAMEPLAY_TAG(Stage_Member, "Stage.Member");
UE_DEFINE_GAMEPLAY_TAG(Stage_MemberState, "Stage.MemberState");
UE_DEFINE_GAMEPLAY_TAG(Stage_Scene, "Stage.Scene");

AActor* FStageExecutionContext::FindRole(FName Id) const
{
	return Bindings && !Id.IsNone() ? Bindings->FindRole(Id) : nullptr;
}

AActor* FStageExecutionContext::FindTarget(FName Id) const
{
	return Bindings && !Id.IsNone() ? Bindings->FindTarget(Id) : nullptr;
}
