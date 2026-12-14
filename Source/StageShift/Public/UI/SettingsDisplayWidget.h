#pragma once

#include "Blueprint/UserWidget.h"
#include "GenericPlatform/GenericWindow.h"
#include "Scalability.h"
#include "SettingsDisplayWidget.generated.h"

class UButton;
class UTextBlock;

UCLASS(Abstract)
class STAGESHIFT_API USettingsDisplayWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void LoadSettings();
	void ApplySettings() const;
	void LinkTabAndFooterNavigation(UWidget& Tab, UWidget& ApplyButton);

protected:
	virtual void NativeOnInitialized() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Settings", meta = (DisplayName = "On Display Values Changed"))
	void OnDisplayValuesChanged(EWindowMode::Type Mode, bool bVSyncEnabled, float Limit);

private:
	void RefreshDisplay();
	void RefreshGraphics();

	UFUNCTION()
	void CycleWindowMode();

	UFUNCTION()
	void ToggleVSync();

	UFUNCTION()
	void CycleFrameLimit();

	UFUNCTION()
	void CycleLanguage();

	UFUNCTION() void CycleGraphicsPreset();
	UFUNCTION() void CycleRenderScale();
	UFUNCTION() void CycleShadows();
	UFUNCTION() void CycleTextures();
	UFUNCTION() void CycleEffects();

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> WindowModeButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> VSyncButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> FrameLimitButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> LanguageButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LanguageValue;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> GraphicsPresetButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GraphicsPresetValue;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> RenderScaleButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RenderScaleValue;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ShadowsButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ShadowsValue;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> TexturesButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TexturesValue;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> EffectsButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EffectsValue;

	Scalability::FQualityLevels Graphics;
	EWindowMode::Type WindowMode = EWindowMode::WindowedFullscreen;
	float FrameLimit = 0.f;
	bool bVSync = false;
	bool bEnglish = false;
	bool bAutomaticGraphics = false;
	bool bRequestHardwareBenchmark = false;
};
