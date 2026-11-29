#pragma once

#include "UI/MenuPanelWidget.h"
#include "StagePauseWidget.generated.h"

class UTextBlock;

UCLASS(Abstract)
class STAGESHIFT_API UStagePauseWidget : public UMenuPanelWidget
{
	GENERATED_BODY()

public:
	void Configure(bool bHub, bool bHasScript);
	void SetSettingsVisible(bool bVisible);
	void ShowTravelError();
	UButton* GetSettingsButton() const { return SettingsButton; }
	UButton* GetScriptButton() const { return ScriptButton; }

	FSimpleDelegate OnSettings;
	FSimpleDelegate OnScript;
	FSimpleDelegate OnRestart;
	FSimpleDelegate OnLeave;

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION() void RequestSettings() { OnSettings.ExecuteIfBound(); }
	UFUNCTION() void RequestScript() { OnScript.ExecuteIfBound(); }
	UFUNCTION() void RequestRestart() { OnRestart.ExecuteIfBound(); }
	UFUNCTION() void RequestLeave() { OnLeave.ExecuteIfBound(); }

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> SettingsButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ScriptButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> RestartButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> LeaveButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> PanelWidth;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> LeaveCaption;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ErrorText;
};
