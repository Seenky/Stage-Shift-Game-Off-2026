// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Stage/Core/StageMemberCommand.h"
#include "Stage/Core/StagePropRequest.h"
#include "WaitForItemCommand.generated.h"

class UPhysicsManipulationComponent;

UCLASS()
class STAGESHIFT_API UWaitForItemCommand : public UStageMemberCommand
{
	GENERATED_BODY()

public:

	virtual const FStagePropRequest* GetStagePropRequest() const override { return Request.Id.IsValid() ? &Request : nullptr; }
	virtual void OnStart_Implementation() override;
	virtual void ValidateDefinition(const class UStageDataAsset* Data, const FString& Path, TArray<FString>& Errors) const override;
	virtual bool IsResultAchieved_Implementation(const FStageExecutionContext& InContext) const override;
	virtual UStageAction* CreateMainAction_Implementation(const FStageExecutionContext& InContext) override;
	virtual void OnPreStart_Implementation(const FStageExecutionContext& InContext) override;
private:

	/*
	 * ItemId from target info
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(AllowPrivateAccess, GetOptions = "GetTargetOptions"))
	FName ItemId = NAME_None;

	TWeakObjectPtr<UPhysicsManipulationComponent> PhysicsManipulationComponent = nullptr;
	TWeakObjectPtr<AActor> NeededItem = nullptr;
	FStagePropRequest Request;
};
