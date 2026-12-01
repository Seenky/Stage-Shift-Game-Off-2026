#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Stage/Core/Data/StageData.h"
#include "Stage/Core/Data/StageProductionDataAsset.h"
#include "Stage/Environment/StageCurtainCallTypes.h"
#include "StageManager.generated.h"

class UStageDataAsset;
class UStageCueComponent;
class UStageBriefingWidget;
class AStageTurntable;
class AStageCurtainRail;
class AStageDoor;
class USoundBase;

struct FStageCastIntroductionLabel
{
	AActor* Actor = nullptr;
	FText Name;
	float Opacity = 1.f;
};
DECLARE_LOG_CATEGORY_EXTERN(LogStageShiftStage, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FStageFinishedById, FName, StageKey, bool, bSucceeded, FText, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FStageProductionPhaseChanged, EStageProductionState, State, FName, SceneId, int32, SceneIndex);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FStageCompleted, FGameplayTag, StageId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FStageFailed, FGameplayTag, StageId, FText, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FStageManagerEvent, FStageEvent, Event);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FStageOpeningOverdue);
DECLARE_MULTICAST_DELEGATE_OneParam(FStageScoreChanged, int32);

UCLASS(BlueprintType, Blueprintable)

class STAGESHIFT_API AStageManager : public AActor
{
	GENERATED_BODY()

public:
	AStageManager();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Player Cues") TObjectPtr<UStageCueComponent> PlayerCues;
	UPROPERTY(EditAnywhere, Category = "Briefing")
	TSoftClassPtr<UStageBriefingWidget> BriefingWidgetClass = TSoftClassPtr<UStageBriefingWidget>(
	    FSoftObjectPath(TEXT("/Game/DEV/UI/StageSignals/W_StageBriefing.W_StageBriefing_C")));
	UFUNCTION(BlueprintCallable, Category = "Briefing") bool ContinueSceneBriefing(FText& OutError);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Production") TObjectPtr<UStageProductionDataAsset> ConfiguredProduction;
	UPROPERTY(EditAnywhere, Category = "Production|Result")
	TSoftObjectPtr<UWorld> ResultReturnLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/LVL/Hub/LVL_Hub.LVL_Hub")));
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Production") TSoftObjectPtr<AStageTurntable> Turntable;
	UPROPERTY(EditInstanceOnly, Category = "Production|Curtain") TSoftObjectPtr<AStageCurtainRail> CurtainRail;
	UPROPERTY(EditAnywhere, Category = "Production|Curtain") TObjectPtr<USoundBase> OpeningOverdueSound;
	UPROPERTY(BlueprintAssignable, Category = "Production|Curtain") FStageOpeningOverdue OnOpeningOverdue;
	FSimpleMulticastDelegate OnPlayerNoticedByAudience;
	bool IsCurtainOpeningOverdue() const;
	bool IsCurtainCallActive() const { return CurtainCall.IsValid(); }

	UPROPERTY(EditAnywhere, Category = "Production|Curtain Call")
	bool bEnableCurtainCall = true;
	bool CanMoveCurtain() const;
	bool CanUseTurntable() const;
	void NotifyTurntableRotationStarted();
	void HandleCurtainEnd(bool bOpen);
	UPROPERTY(EditInstanceOnly, Category = "Stage|Cheating Out", meta = (ToolTip = "Place a Target Point on stage and point its forward arrow toward the audience. Only yaw is used."))
	TSoftObjectPtr<AActor> CheatOutReference;
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Production|Bindings") TMap<FName, FStageSceneBindings> ProductionBindings;
	UPROPERTY(BlueprintAssignable, Category = "Production") FStageProductionPhaseChanged OnProductionPhaseChanged;
	UPROPERTY(BlueprintAssignable, Category = "Production") FStageFinishedById OnProductionFinished;
	UFUNCTION(BlueprintCallable, Category = "Production") bool StartConfiguredProduction(FText& OutError);
	UFUNCTION(BlueprintCallable, Category = "Production") bool StartProduction(UStageProductionDataAsset* Production, FText& OutError);
	UFUNCTION(BlueprintCallable, Category = "Production") bool ConfirmProductionPreparation(FText& OutError);
	UFUNCTION(BlueprintCallable, Category = "Production") void AbortProduction(const FText& Reason);

	UFUNCTION(BlueprintPure, Category = "Production") EStageProductionState GetProductionState() const { return ProductionState; }

	UFUNCTION(BlueprintPure, Category = "Production") int32 GetProductionSceneIndex() const { return ProductionSceneIndex; }

	UFUNCTION(BlueprintPure, Category = "Production") int32 GetProductionSceneCount() const { return ProductionSceneCount; }
	const UStageProductionDataAsset* GetActiveProduction() const { return ActiveProduction; }
	const UStageDataAsset* GetCurrentScenario() const;
	bool IsWaitingForCurtainToOpen() const;
	bool IsIntroducingCast() const;

	UFUNCTION(BlueprintPure, Category = "Production") FText GetPreparationPrompt() const;
	UFUNCTION(BlueprintPure, Category = "Production") TArray<FString> GetPreparationErrors() const;
	UFUNCTION(CallInEditor, Category = "Production") void SynchronizeProductionBindings();
	UFUNCTION(CallInEditor, Category = "Production") void ValidateConfiguredProduction();
	void AddDiagnostic(const FString& Message);
	FString DescribeCommand(const UStageMemberCommand* Command) const;
	FVector GetCheatOutAudienceDirection() const;

	const TArray<FStageRootExecution>& GetRootExecutions() const { return RootExecutions; }
	TConstArrayView<TWeakObjectPtr<UStageMemberComponent>> GetBoundMembers() const { return BoundMembers; }
	UFUNCTION(BlueprintPure, Category = "Stage|Debug")

	TArray<FStageRootExecution> GetExecutionSnapshot() const { return RootExecutions; }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category = "Stage|Debug")
	TArray<FString> RecentEvents;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario")
	TObjectPtr<UStageDataAsset> ConfiguredStage;
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Bindings")
	TMap<FName, TObjectPtr<AActor>> RoleBindings;
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Bindings")
	TMap<FName, TObjectPtr<AActor>> TargetBindings;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenario")
	bool bAutoStart = false;
	UPROPERTY(BlueprintAssignable, Category = "Scenario")
	FStageFinishedById OnStageFinishedById;
	UFUNCTION(CallInEditor, Category = "Bindings")
	void SynchronizeBindings();
	UFUNCTION(CallInEditor, Category = "Bindings")
	void ValidateConfiguredStage();
	UFUNCTION(BlueprintCallable, Category = "Scenario")
	bool StartConfiguredStage(FText& OutError);
	UFUNCTION(BlueprintCallable, Category = "Scenario", meta = (AutoCreateRefTerm = "MemberOverrides"))
	bool StartStageByIds(UStageDataAsset* StageData, const TMap<FName, AActor*>& MemberOverrides, FText& OutError);
	UFUNCTION(BlueprintPure, Category = "Bindings")
	AActor* GetParticipant(FName RoleId) const;
	UFUNCTION(BlueprintPure, Category = "Bindings")
	AActor* GetTarget(FName TargetId) const;
	bool CollectValidationErrors(UStageDataAsset* Data, const TMap<FName, AActor*>& Actors, TArray<FString>& Errors, bool bStrictRecovery = true) const;
	TMap<FName, AActor*> ResolveBindings(UStageDataAsset* Data, const TMap<FName, AActor*>& Overrides) const;
	UFUNCTION(BlueprintCallable, Category = "Scenario")
	void AbortStage(const FText& Reason);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TArray<int32> StarThresholds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TMap<EStageLatenessLevel, float> ScoreMultipliers;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stage")
	int32 EstimatedTotalScore = 0;
	UPROPERTY(BlueprintAssignable, Category = "Stage")
	FStageCompleted OnStageCompleted;
	UPROPERTY(BlueprintAssignable, Category = "Stage")
	FStageFailed OnStageFailed;
	UPROPERTY(BlueprintAssignable, Category = "Stage")
	FStageManagerEvent OnStageEvent;

	UFUNCTION(BlueprintCallable, Category = "Stage", meta = (AutoCreateRefTerm = "MemberOverrides"))
	bool StartStage(UStageDataAsset* StageData, const TMap<FGameplayTag, AActor*>& MemberOverrides, FText& OutError);
	UFUNCTION(BlueprintPure, Category = "Stage")
	AActor* GetMember(FGameplayTag MemberTag) const;
	UFUNCTION(BlueprintPure, Category = "Stage")

	EStageState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "Stage")
	float GetStageElapsedTime() const;
	UFUNCTION(BlueprintPure, Category = "Stage")

	UStageDataAsset* GetActiveStage() const { return ActiveStage; }
	const FStageStep* FindPreparedStep(FName StepId) const;
	bool HasPreparedSpotlight() const;
	bool IsSpotlightPreparationOpen() const;
	void GetCastIntroductionLabels(TArray<FStageCastIntroductionLabel>& OutLabels) const;
	int32 GetCurrentStepIndex() const { return CurrentStepIndex; }
	UFUNCTION(BlueprintPure, Category = "Stage")

	EStageLatenessLevel GetCurrentLatenessLevel() const { return CurrentLatenessLevel; }
	UFUNCTION(BlueprintCallable, Category = "Stage|Score")
	void AddScore(int32 Amount);
	UFUNCTION(BlueprintPure, Category = "Stage|Score")

	int32 GetScore() const { return Score; }
	UFUNCTION(BlueprintPure, Category = "Stage|Score")
	int32 GetStarCount() const;
	FStageScoreChanged OnScoreChanged;
	UFUNCTION(BlueprintCallable, Category = "Stage")
	void ReceiveStageEvent(const FStageEvent& Event);
	UFUNCTION(CallInEditor, Category = "Stage|Score")
	void RecalculateEstimatedScore();
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class ECurtainPhase : uint8 { Idle, Briefing, Opening, Playing, Closing, Exiting, Rotating, Entering, SettlingCast, CurtainCall };
	enum class ECastTravel : uint8 { Waiting, Approach, OpenDoor, CrossDoor, StageMark, Arrived };
	struct FCastMove
	{
		FName RoleId;
		TWeakObjectPtr<AActor> Actor;
		TOptional<FTransform> Destination;
		TWeakObjectPtr<AActor> DressingRoom;
		TWeakObjectPtr<AStageDoor> DressingDoor;
		TArray<TWeakObjectPtr<AActor>> AddedMoveIgnores;
		bool bRestoreDollPhysics = false;
		bool bParkedInDressingRoom = false;
		bool bRestoreActorCollision = true;
		ECastTravel Travel = ECastTravel::Waiting;
		double IntroductionAt = -1.;
		FText IntroductionName;
		double StartAt = 0.;
		double MoveRetryAt = 0.;
	};
	AActor* ResolveLevelActor(const FSoftObjectPath& Reference) const;
	void BeginCurtainOpening(bool bFirstScene);
	void SetCurtainSignal(bool bVisible);
	void SetTurntableSignal(bool bVisible);
	void TickCurtainProduction();
	void CollectTargetBindingErrors(const UStageDataAsset& Data, TArray<FString>& Errors) const;
	bool PrepareCurtainCast(const FStageProductionScene& Scene, FText& Error);
	void MoveCurtainCast(const FStageProductionScene& Scene, bool bEntering);
	void ParkCastInDressingRoom(FName RoleId, AActor& Actor);
	void ReleaseDressingRoomCast(FCastMove& Move, AActor& Actor);
	void TickCurtainCastMoves(bool bEntering, double Now);
	void ClearCurtainCastMoves();
	void FinishCurtainCastMoves(bool bEntering);
	bool TryStartCurtainCall();
	void RememberCurtainCallMember(FName RoleId, AActor* Participant);
	UPROPERTY(Transient)
	TArray<FStageCurtainCallRole> CurtainCallCast;
	void CompleteCurtainCall();
	void CancelCurtainCall();
	void ShowProductionResult();
	TWeakObjectPtr<class AStageCurtainCall> CurtainCall;
	void RecordSceneResult();
	TWeakObjectPtr<AStageCurtainRail> RuntimeCurtain;
	TMap<FName, TWeakObjectPtr<AActor>> RuntimeCast;
	TArray<FCastMove> CastMoves;
	TMap<FName, FTransform> PreplacedCastStarts;
	TMap<FName, TWeakObjectPtr<AActor>> CastDressingRooms;
	struct FParkedCast
	{
		bool bActorCollision = true;
		bool bDollPhysics = false;
	};
	TMap<FName, FParkedCast> ParkedDressingCast;
	ECurtainPhase CurtainPhase = ECurtainPhase::Idle;
	double OpeningDeadline = -1.;
	double NextOpeningPenaltyAt = -1.;
	double CastMoveDeadline = 0.;
	double CastIntroductionEnd = 0.;
	bool bOpeningSignalPending = false;
	int32 ExpectedSector = INDEX_NONE;
	bool QueueSceneBriefing(const FText& Text, FText& Error, const UStageDataAsset* Scenario = nullptr);
	void RefreshSceneBriefing();
	void CloseSceneBriefing();
	FText PendingSceneBriefing;
	TWeakObjectPtr<const UStageDataAsset> PendingBriefingScenario;
	UPROPERTY(Transient) TObjectPtr<UStageBriefingWidget> BriefingWidget;
	bool bConfirmingSceneBriefing = false;
	bool bShowingProductionResult = false;
	bool bSavedBriefingCursor = false;

	bool IsProductionActive() const { return ProductionState == EStageProductionState::Preparing || ProductionState == EStageProductionState::Playing; }
	bool IsStageNavigationReady() const;
	AStageTurntable* ResolveTurntable() const;

	bool StartStageWithBindings(UStageDataAsset* Data, const TMap<FName, AActor*>& Roles, const TMap<FName, TObjectPtr<AActor>>& Targets, FText& Error, bool bStrictRecovery);
	struct FResolvedSceneBindings
	{
		TMap<FName, TObjectPtr<AActor>> Roles;
		TMap<FName, TObjectPtr<AActor>> Targets;
	};
	FResolvedSceneBindings ResolveProductionBindings(const FStageProductionScene& Scene) const;
	bool ValidateProduction(UStageProductionDataAsset* Production, TArray<FString>& Errors) const;
	bool StartProductionScene(FText& Error);
	void AdvanceProduction();
	void HandleProductionSceneFinished(FName StageKey, bool bSucceeded, const FText& Reason);
	void FinishProduction(bool bSucceeded, const FText& Reason);
	void TickProduction();
	UPROPERTY(Transient) TObjectPtr<UStageProductionDataAsset> ActiveProduction;
	EStageProductionState ProductionState = EStageProductionState::Idle;
	int32 ProductionSceneIndex = INDEX_NONE;
	int32 ProductionSceneCount = 0;
	double PreparationStartedAt = 0;
	bool bStartingProductionScene = false;
	bool bAbortingProduction = false;
	bool bManagerEndingPlay = false;
	bool bProductionAdvancePending = false;
	FGuid ProductionRunId;
	TArray<FText> ProductionHighlights;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<AActor>> ActiveTargetBindings;
	mutable bool bUseValidationTargets = false;
	mutable TMap<FName, TObjectPtr<AActor>> ValidationTargets;
	friend class UStageMemberComponent;
	friend class UStageMemberCommand;
	bool ValidateStage(UStageDataAsset* Data, const TMap<FName, AActor*>& Actors, FText& Error) const;
	UStageMemberCommand* CreatePreparedCommand(const FStageMemberAssignment& Assignment, FText& Error);
	TArray<TObjectPtr<UStageMemberCommand>> PrepareCommands(
	    const TArray<FStageMemberAssignment>& Assignments, EStageCommandType Type, int32 SourceIndex, FGuid ReactionActivation = FGuid());
	void IssueCommands(const TArray<TObjectPtr<UStageMemberCommand>>& Commands);
	void AdvanceStage();
	void BeginFinale();
	void FailStage(const FText& Reason);
	void FinishStageIfReady();
	void CleanupStage();
	void UpdateSpotlightPreparation(FName StepId);
	void UpdateTiming();
	void UpdateDebugDisplay();
	void RemoveDebugDisplay();
	TSharedPtr<class SStageDebugWidget> DebugWidget;
	TSharedPtr<class SWindow> DebugWindow;
	float GetCommandLateness(const UStageMemberCommand* Command) const;
	EStageLatenessLevel ResolveLatenessLevel(float Seconds) const;
	FStageRootExecution* FindRoot(const UStageMemberCommand* Command);
	const FStageRootExecution* FindRoot(const UStageMemberCommand* Command) const;
	EStageCommandResult CheckCommandStart(UStageMemberCommand* Command);
	bool ShouldSkipCommand(const UStageMemberCommand* Command) const;
	bool IsReactionAllowedInCurrentStep(const FStageMemberReaction& Reaction) const;
	bool CheckReaction(const FStageRootExecution& Entry) const;
	void HandleCommandStarted(UStageMemberCommand* Command);
	void AccountCommandResult(UStageMemberCommand* Command, EStageCommandResult Result);
	void BeginNotification();
	void EndNotification();
	UFUNCTION()
	void HandleRootFinished(UStageMemberCommand* Command, EStageCommandResult Result);
	UFUNCTION()
	void HandleMemberFinished(UStageMemberComponent* Member);

	EStageState State = EStageState::Idle;
	UPROPERTY(Transient)
	TObjectPtr<UStageDataAsset> ActiveStage;
	TWeakObjectPtr<class AStageSpotlightControl> PreparingSpotlight;
	int32 Score = 0;
	float StageElapsedTime = 0.0f;
	int32 CurrentStepIndex = INDEX_NONE;
	float CurrentLatenessSeconds = 0.0f;
	float MaxLatenessSeconds = 0.0f;
	EStageLatenessLevel CurrentLatenessLevel = EStageLatenessLevel::OnTime;
	TMap<FName, TWeakObjectPtr<AActor>> Members;
	TArray<TWeakObjectPtr<UStageMemberComponent>> BoundMembers;
	UPROPERTY(Transient)
	TArray<FStageRootExecution> RootExecutions;
	UPROPERTY(Transient)
	TArray<FStageStep> PreparedSteps;
	TArray<float> PlannedStepStarts;
	TMap<FName, EStageCommandResult> PreviousStepResults;
	TMap<FName, EStageCommandResult> CurrentStepResults;
	TArray<int32> ReactionActivationCounts;
	TArray<double> LastReactionStartedTimes;
	TSet<FGuid> StartedReactionActivations;
	double FinalizingStartedAt = 0.0;
	bool bFinaleTimedOut = false;
	double StoppingDeadline = 0.0;
	FGuid RunId;
	TSet<TWeakObjectPtr<UStageMemberCommand>> AccountedCommands;
	FText FailureReason;
	double StageStartedAt = 0.0;
	int32 EventDispatchDepth = 0;
	bool bIssuingCommands = false;
	bool bAdvancing = false;
	bool bAdvanceRequested = false;
	bool bStoryComplete = false;
};
