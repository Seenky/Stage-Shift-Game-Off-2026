#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "StageCueTypes.generated.h"

class UStageCondition;
class UStageMemberComponent;
class UTexture2D;

UENUM(BlueprintType)
enum class EStageCueState : uint8
{
	Upcoming,
	Active,
	Problem,
	Completed
};

UENUM(BlueprintType)
enum class EStageCueKind : uint8
{
	General,
	Props,
	Lighting,
	Mechanism,
	Sound
};

UENUM(BlueprintType)
enum class EStageCueMarkerType : uint8
{
	Object,
	Zone,
	Event,
	Recipient,
	Control
};

enum class EStageCueWindowPhase : uint8
{
	Hidden = 0,
	Waiting = 1,
	Open = 2,
	Closed = 3
};

USTRUCT(BlueprintType)
struct STAGESHIFT_API FStageCueTarget
{
	GENERATED_BODY()

	// A level-local target or role binding; never a scene-specific Gameplay Tag.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker") FName BindingId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker") EStageCueMarkerType Type = EStageCueMarkerType::Object;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker") FVector Offset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker", meta = (ClampMin = "10", Units = "cm", EditCondition = "Type == EStageCueMarkerType::Zone"))
	float Radius = 80.0f;
};

USTRUCT(BlueprintType)
struct STAGESHIFT_API FStageCuePropOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Choice") FName TargetId;
	UPROPERTY(EditAnywhere, Category = "Choice") FText Title;
	UPROPERTY(EditAnywhere, Category = "Choice") TObjectPtr<UTexture2D> Icon;
};

USTRUCT(BlueprintType)
struct STAGESHIFT_API FStageCueDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cue") FName CueId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cue") EStageCueKind Kind = EStageCueKind::General;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cue", meta = (ToolTip = "Uses the default icon for this Kind when left empty."))
	TObjectPtr<UTexture2D> Icon;
	// Used by the card presentation and existing Blueprint callers.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cue") FText Title = NSLOCTEXT("StageCues", "Signal", "Сигнал");
	UPROPERTY(EditAnywhere, Category = "Cue", meta = (ToolTip = "Optional short target name shown separately from the cue title on the performance tag."))
	FText TargetLabel;
	UPROPERTY(EditAnywhere, Category = "Cue", meta = (TitleProperty = "TargetId", ToolTip = "Display options from the active pickup command. They share its real acceptance window."))
	TArray<FStageCuePropOption> PropChoices;
	UPROPERTY(BlueprintReadWrite, Category = "Cue") FText Details;
	UPROPERTY(BlueprintReadWrite, Category = "Cue") FText OverdueDetails;
	// These triggers follow actual scenario execution, including branches and delays.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scenario", meta = (GetOptions = "GetStepOptions")) FName ShowAtStepId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scenario", meta = (GetOptions = "GetStepOptions")) FName ActivateAtStepId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scenario", meta = (GetOptions = "GetStepOptions")) FName HideAtStepId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scenario") FGameplayTag TriggerEvent;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scenario", meta = (GetOptions = "GetRoleOptions")) FName SubjectRoleId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cue") bool bIsProblem = false;
	UPROPERTY(EditAnywhere, Category = "Cue", meta = (ToolTip = "Show this cue on the HUD while the curtain is closed. Its timing starts with the normal scenario trigger."))
	bool bPreviewBeforeCurtain = false;
	// Zero means untimed. An overdue cue stays repairable until resolved or dismissed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0", Units = "s")) float TimeLimit = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Instanced, Category = "Completion") TObjectPtr<UStageCondition> CompletionCondition;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Markers", meta = (TitleProperty = "BindingId")) TArray<FStageCueTarget> Targets;
};

USTRUCT(BlueprintType)
struct STAGESHIFT_API FStageCueView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName CueId;
	UPROPERTY(BlueprintReadOnly) FText Title;
	UPROPERTY(BlueprintReadOnly) FText Details;
	UPROPERTY(BlueprintReadOnly) EStageCueKind Kind = EStageCueKind::General;
	UPROPERTY(BlueprintReadOnly) EStageCueState State = EStageCueState::Active;
	UPROPERTY(BlueprintReadOnly) int32 Number = 0;
	UPROPERTY(BlueprintReadOnly) bool bHasDeadline = false;
	UPROPERTY(BlueprintReadOnly) bool bOverdue = false;
	UPROPERTY(BlueprintReadOnly) float SecondsRemaining = 0.0f;
	UPROPERTY(BlueprintReadOnly) float TimeFraction = 1.0f;
};

USTRUCT()
struct FStageCueRuntime
{
	GENERATED_BODY()

	UPROPERTY() FStageCueDefinition Definition;
	UPROPERTY() FStageCueView View;
	UPROPERTY() TWeakObjectPtr<AActor> ActorOverride;
	UPROPERTY() TWeakObjectPtr<UStageMemberComponent> Performer;
	double Deadline = 0.0;
	double CompletedAt = 0.0;
	FText RatedResult;
	int32 RatedPoints = 0;
	TOptional<TRange<double>> SoundPrecisionWindow;
	double SignalStartedAt = 0.0;
	float TimerDuration = 0.0f;
	TOptional<TRange<double>> PropThrowWindow;
	double SoundEarliestAt = 0.0;
	double SoundLatestAt = 0.0;
	double SoundFeedbackUntil = 0.0;
	FText SoundFeedback;
	bool bSoundWindowClosed = false;
	bool bSoundSucceeded = false;
	bool bKeepSignalVisible = false;
	bool bDisplayPaused = false;
	bool bKeepUntilStepEnds = false;
	bool bActionEnded = false;
};
