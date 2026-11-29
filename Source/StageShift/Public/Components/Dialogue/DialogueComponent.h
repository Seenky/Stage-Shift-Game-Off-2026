// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "StageDialogueTypes.h"
#include "Components/ActorComponent.h"
#include "DialogueComponent.generated.h"

class UAudioComponent;
class UDialogueBubbleWidget;
class USoundBase;
class UStageDialogueVoiceLibrary;

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class STAGESHIFT_API UDialogueComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UDialogueComponent();
	bool PlayLineWithId(const FDialogueLine& Line, FGuid PlaybackId, bool bForceStop = false);
	bool PlayOptionalLine(const FDialogueLine& Line);
	bool CaptureResumeData(FGuid PlaybackId, FDialogueResumeData& OutData) const;
	bool ResumeSnapshotWithId(const FDialogueResumeData& Data, FGuid PlaybackId);

	void SetWidgetComponentProperty(FName ComponentProperty);
	void SetVoiceRole(FName Role) { VoiceRole = Role; }
	bool HasDialogueVoice() const;

	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	bool PlayLine(const FDialogueLine& Line, bool bForceStop = false);

	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	bool ResumeLine();

	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	bool RevealAllWords();

	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	bool StopPlayback();

	UFUNCTION(BlueprintPure, Category = "Dialogue")

	const FDialoguePlaybackState& GetPlaybackState() const { return PlaybackState; }

	UFUNCTION(BlueprintPure, Category = "Dialogue")

	bool IsPlaying() const { return PlaybackState.Phase != EDialoguePlaybackPhase::Idle; }

	UPROPERTY(BlueprintAssignable)
	FOnDialoguePlaybackStateChanged OnDialoguePlaybackStateChanged;

	UPROPERTY(BlueprintAssignable)
	FOnDialogueLineEnded OnDialogueLineEnded;

	UPROPERTY(BlueprintAssignable, Category = "Dialogue")
	FOnDialogueWordRevealed OnWordRevealed;

	UPROPERTY(BlueprintAssignable, Category = "Dialogue")
	FOnDialogueRevealCompleted OnRevealCompleted;

	UPROPERTY(BlueprintAssignable, Category = "Dialogue")
	FOnDialogueCueTriggered OnDialogueCueTriggered;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (UseComponentPicker, AllowedClasses = "/Script/UMG.WidgetComponent"))
	FComponentReference DialogueWidgetReference;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Instanced, Category = "Settings")
	TObjectPtr<UDialogueBubbleWidget> DialogueWidgetTemplate;

	UPROPERTY(EditAnywhere, Category = "Dialogue|Audio")
	TObjectPtr<UStageDialogueVoiceLibrary> VoiceLibrary;

private:
	struct FRevealedLineData
	{
		int32 RevealedLetterCount = 0;
		TArray<int32> LetterEndOffsets = {};
		TArray<int32> WordStartOffsets = {};
		int32 RevealedWordCount = 0;

		void Reset()
		{
			RevealedLetterCount = 0;
			LetterEndOffsets.Reset();
			WordStartOffsets.Reset();
			RevealedWordCount = 0;
		}

		bool IsValid() const { return LetterEndOffsets.Num() > 0 && WordStartOffsets.Num() > 0; }
	};

	void RevealNextLetter();

	bool NotifyWordsUpTo(int32 EndOffset, bool bPlayVoice);
	void PlayVoiceBeat(int32 WordIndex);
	void StopVoice();
	void SetMusicDucking(bool bDucking);

	void BeginHold();

	void FinishPlayback(EDialogueEndReason EndReason);
	bool IsPlayingOptionalLine() const { return IsPlaying() && PlaybackState.PlaybackId == OptionalPlaybackId; }
	FGuid OptionalPlaybackId;

	UPROPERTY(Transient)
	FDialoguePlaybackState PlaybackState = {};

	UPROPERTY(Transient)
	FDialoguePlaybackState LastPlaybackState = {};

	UPROPERTY(Transient)
	class UDialogueViewModel* DialogueViewModel = nullptr;

	FString ResolvedText = {};

	FRevealedLineData RevealedLineData;
	FRevealedLineData LastRevealedLineData;
	float LastRevealDelay = 0.0f;

	bool bDispatchingWord = false;
	FGuid DispatchingPlaybackId;
	bool bRevealAllRequested = false;
	bool bEndingPlay = false;
	TArray<int32> TriggeredCueIndices;

	FTimerHandle RevealTimerHandle;
	FTimerHandle HoldTimerHandle;

	FName VoiceRole;
	TWeakObjectPtr<UAudioComponent> ActiveVoice;
	TWeakObjectPtr<USoundBase> LastSyllable;
	double LastVoiceTime = -1.0;
	int32 NextVoiceWord = 0;
	bool bDuckingMusic = false;
};
