#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Stage/Core/Data/StageData.h"
#include "Stage/Core/StageActorAvailability.h"
#include "StageMemberComponent.generated.h"

class UStageAction;
struct FStagePropRequest;
class UStageMemberCommand;
class UStageRecoveryRulesDataAsset;
class UStatusesComponent;
class UStageMemberComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FStageMemberCommandFinished, UStageMemberCommand*, Command, EStageCommandResult, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FStageMemberEvent, FStageEvent, Event);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FStageMemberFinished, UStageMemberComponent*, Member);

// Executes one actor's command roots and their leaf Actions.
UCLASS(BlueprintType, Blueprintable, ClassGroup = (Stage), meta = (BlueprintSpawnableComponent))

class STAGESHIFT_API UStageMemberComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStageMemberComponent();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	bool IsPhysicallyBlocked() const { return IsBlocked(EStageAvailabilityBlock::PhysicalRecovery); }
	bool IsBlocked(EStageAvailabilityBlock Capabilities) const { return Availability.IsBlocked(Capabilities); }
	FDelegateHandle AddAvailabilityBlock(EStageAvailabilityBlock Block);
	void RemoveAvailabilityBlock(FDelegateHandle Handle);

	// Actor-owned systems may finish preparing before a new run is bound.
	FSimpleMulticastDelegate OnPreparingForStage;
	// Returned views are for immediate use; keep the Id, not the pointer, across callbacks.
	const FStagePropRequest* FindOpenPropRequest(double AcceptedAt, const AActor* Prop = nullptr, bool bRequireTimedWindow = false,
	    FDelegateHandle RequiredId = {}) const;
	const FStagePropRequest* GetActivePropRequest(const UStageMemberCommand* Command = nullptr) const;
	void ReportWrongProp(double AcceptedAt, FDelegateHandle RequestId);
	void ShowPartnerInteractionPose();
	bool IsPartnerInteractionPoseActive() const;
	bool IsListeningToCheatOutDialogue() const;
	FVector GetCheatOutAudienceDirection() const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TObjectPtr<UStageRecoveryRulesDataAsset> RecoveryRulesAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage|Stage Mark", meta = (ClampMin = "0.0", Units = "cm"))
	float StageLocationTolerance = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage|Stage Mark", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float StageYawTolerance = 5.0f;

	UPROPERTY(BlueprintAssignable, Category = "Stage")
	FStageMemberCommandFinished OnCommandFinished;

	UPROPERTY(BlueprintAssignable, Category = "Stage")
	FStageMemberEvent OnStageEvent;

	UPROPERTY(BlueprintAssignable, Category = "Stage")
	FStageMemberFinished OnMemberFinished;

	UFUNCTION(BlueprintCallable, Category = "Stage")
	bool BindToStage(AStageManager* InManager);

	UFUNCTION(BlueprintPure, Category = "Stage|Stage Mark")

	FVector GetStageLocation() const { return StageLocation; }

	UFUNCTION(BlueprintPure, Category = "Stage|Stage Mark")

	float GetStageYaw() const { return StageYaw; }

	UFUNCTION(BlueprintPure, Category = "Stage|Stage Mark")
	bool IsAtStageMark(bool CheckLocation = true, bool CheckYaw = true) const;

	UFUNCTION(BlueprintCallable, Category = "Stage|Stage Mark")
	void RememberStagePose(UStageMemberCommand* SourceCommand);

	UFUNCTION(BlueprintCallable, Category = "Stage|Stage Mark")
	void RememberStageYaw(UStageMemberCommand* SourceCommand);

	// Common entry for a prepared root or container child.
	bool RunCommand(UStageMemberCommand* Command, EStageCommandType Type);
	bool HasReaction() const;
	void RequestStopCommands();
	void StartPreparedCommand(UStageMemberCommand* Command);
	void CompleteBeforeStart(UStageMemberCommand* Command, EStageCommandResult Result);

	void BeginExecution(UStageMemberCommand* Command);
	void StopExecution(UStageMemberCommand* Command, EStageActionStopReason Reason);

	UFUNCTION(BlueprintPure, Category = "Stage")
	UStageAction* GetMainAction(UStageMemberCommand* Command) const;

	UFUNCTION(BlueprintPure, Category = "Stage")

	UStageAction* GetRecoveryAction() const { return ActiveRecoveryAction; }

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void ReportStageEvent(const FStageEvent& Event);

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void EndStageMember();
	void ForceAbortMember(const FText& Reason);

	UFUNCTION(BlueprintPure, Category = "Stage")

	bool IsMemberFinished() const { return bMemberFinished; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	FStageActorAvailability Availability;
	bool CanRunCommand(const UStageMemberCommand& Command) const;
	friend class UStageAction;
	friend class UStageMemberCommand;

	void BeginDispatch();
	void EndDispatch();
	void HandleCommandFinished(UStageMemberCommand* Command, EStageCommandResult Result);
	bool IsScenarioPaused(const UStageMemberCommand* Command) const;
	bool CanRememberStageMark(const UStageMemberCommand* SourceCommand) const;
	void UpdateStageMarkStatus();
	void UpdateStagePropReadiness() const;
	bool HasActivePropRequest(const UStageMemberCommand& Command) const;
	UStageMemberCommand* FindPropRequestOwner(double AcceptedAt, const AActor* Prop, bool bRequireTimedWindow, FDelegateHandle RequiredId) const;
	void PumpCommands();
	void UpdateExecutions();
	void AdvanceExecution(UStageMemberCommand* Command);
	bool ScheduleMainRetry(UStageMemberCommand* Command);
	void FinishExecution(UStageMemberCommand* Command, EStageCommandResult Result);
	void RemoveRecoveryWaiter(UStageMemberCommand* Command);
	void TryFinishMember();
	FStageCommandExecution* FindExecution(UStageMemberCommand* Command);
	UStageAction* SelectRecoveryTemplate() const;

	UFUNCTION()
	void HandleActionFinished(UStageAction* Action, EStageActionResult Result);

	UFUNCTION()
	void HandleStatusesChanged(FGameplayTagContainer ChangedStatuses);

	UPROPERTY(Transient)
	TWeakObjectPtr<AStageManager> Manager;

	UPROPERTY(Transient)
	TWeakObjectPtr<UStatusesComponent> StatusComponent;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStageMemberCommand>> RootCommands;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStageMemberCommand>> PendingCommands;

	UPROPERTY(Transient)
	TObjectPtr<UStageMemberCommand> PendingReaction;

	UPROPERTY(Transient)
	TArray<FStageCommandExecution> Executions;

	UPROPERTY(Transient)
	TObjectPtr<UStageAction> ActiveRecoveryAction;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStageMemberCommand>> RecoveryWaiters;

	// Retain a finished Action until all nested completion broadcasts return.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStageAction>> FinishingActions;

	FVector StageLocation = FVector::ZeroVector;
	float StageYaw = 0.0f;
	double PartnerInteractionPoseUntil = 0.0;
	FGameplayTagContainer CachedStatuses;
	int32 DispatchDepth = 0;
	bool bUpdatingExecutions = false;
	bool bUpdateRequested = false;
	bool bPumpingCommands = false;
	bool bClosingMember = false;
	bool bMemberFinished = true;
};
