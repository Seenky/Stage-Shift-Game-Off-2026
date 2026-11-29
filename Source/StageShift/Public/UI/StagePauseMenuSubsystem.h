#pragma once

#include "Subsystems/LocalPlayerSubsystem.h"
#include "StagePauseMenuSubsystem.generated.h"

class FStagePauseInput;
class AStageManager;
class FSlateApplication;
class SWidget;
class UMenuPanelWidget;
class USettingsWidget;
class UStageBriefingWidget;
class UStagePauseWidget;
class UWidget;

UCLASS()
class STAGESHIFT_API UStagePauseMenuSubsystem final : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	void TrackBriefing(UStageBriefingWidget& Briefing);

private:
	friend class FStagePauseInput;

	bool TogglePause(bool bStartButton);
	bool OpenPause(APlayerController& Player);
	void Resume();
	void OpenSettings();
	void CloseSettings();
	void OpenScript();
	void CloseScript();
	void RestartLevel();
	void LeaveLevel();
	void Travel(const TSoftObjectPtr<UWorld>& Level);
	void HandleTravelFailure();
	void RemovePanels();
	void OnWorldTearDown(UWorld* World);
	void FocusPanel(UWidget& Target);
	void KeepPanelFocus(FSlateApplication& Slate);

	UPROPERTY(Transient) TObjectPtr<UStagePauseWidget> PausePanel;
	UPROPERTY(Transient) TObjectPtr<USettingsWidget> SettingsPanel;
	UPROPERTY(Transient) TObjectPtr<UStageBriefingWidget> ScriptPanel;
	TWeakObjectPtr<const AStageManager> PausedStage;
	TWeakObjectPtr<UStageBriefingWidget> TrackedBriefing;
	TSharedPtr<FStagePauseInput> InputProcessor;
	TWeakPtr<SWidget> PreviousFocus;
	TWeakPtr<SWidget> PanelFocus;
	TWeakObjectPtr<APlayerController> PausedPlayer;
	TWeakObjectPtr<UWorld> PausedWorld;
	TSoftObjectPtr<UWorld> ExitLevel;
	FDelegateHandle WorldTearDownHandle;
	bool bHub = false;
	bool bOwnsPause = false;
	bool bPreviousCursor = false;
	bool bPreviousUIOnly = false;
	bool bTravelling = false;
};
