#include "UI/SettingsDisplayWidget.h"

#include "Algo/IndexOf.h"
#include "Blueprint/WidgetTree.h"
#include "ComponentRecreateRenderStateContext.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Settings/StageGraphicsSettings.h"
#include "Settings/StageLanguageSettings.h"

#define LOCTEXT_NAMESPACE "StageGraphics"

namespace
{
	constexpr float FrameLimits[] = {0.f, 30.f, 60.f, 120.f};
	constexpr float RenderScales[] = {50.f, 67.f, 75.f, 85.f, 100.f};
	constexpr int32 QualityLevels = 4;

	int32 NextQuality(int32 Level)
	{
		return Level >= QualityLevels - 1 ? 0 : Level + 1;
	}

	FText QualityLabel(int32 Level)
	{
		switch (Level)
		{
		case 0: return LOCTEXT("Low", "Низкое");
		case 1: return LOCTEXT("Medium", "Среднее");
		case 2: return LOCTEXT("High", "Высокое");
		case 3: return LOCTEXT("Ultra", "Ультра");
		default: return Level > 3 ? LOCTEXT("Cinematic", "Кино") : LOCTEXT("Custom", "Вручную");
		}
	}

	float GetRenderScale(float SavedScale)
	{
		if (SavedScale > 0.f) return SavedScale;
		static const auto DefaultScale = IConsoleManager::Get().FindTConsoleVariableDataFloat(TEXT("r.ScreenPercentage.Default"));
		return DefaultScale->GetValueOnGameThread();
	}
}

void USettingsDisplayWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	WindowModeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleWindowMode);
	VSyncButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleVSync);
	FrameLimitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleFrameLimit);
	if (LanguageButton) LanguageButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleLanguage);
	if (GraphicsPresetButton) GraphicsPresetButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleGraphicsPreset);
	if (RenderScaleButton) RenderScaleButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleRenderScale);
	if (ShadowsButton) ShadowsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleShadows);
	if (TexturesButton) TexturesButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleTextures);
	if (EffectsButton) EffectsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CycleEffects);
}

void USettingsDisplayWidget::LinkTabAndFooterNavigation(UWidget& Tab, UWidget& ApplyButton)
{
	UButton* LastOption = WindowModeButton;
	WidgetTree->ForEachWidget([&LastOption](UWidget* Widget)
	{
		if (auto* Option = Cast<UButton>(Widget); Option && Option->GetIsFocusable() && Option->GetIsEnabled() && Option->IsVisible())
			LastOption = Option;
	});

	Tab.SetNavigationRuleExplicit(EUINavigation::Down, WindowModeButton);
	WindowModeButton->SetNavigationRuleExplicit(EUINavigation::Up, &Tab);
	LastOption->SetNavigationRuleExplicit(EUINavigation::Down, &ApplyButton);
	ApplyButton.SetNavigationRuleExplicit(EUINavigation::Up, LastOption);
}

void USettingsDisplayWidget::LoadSettings()
{
	if (const auto* Settings = UGameUserSettings::GetGameUserSettings())
	{
		WindowMode = Settings->GetFullscreenMode();
		bVSync = Settings->IsVSyncEnabled();
		FrameLimit = Settings->GetFrameRateLimit();
		Graphics = Settings->ScalabilityQuality;
		bAutomaticGraphics = StageGraphicsSettings::IsAutomatic();
		bRequestHardwareBenchmark = false;
	}
	if (const auto* Language = GetGameInstance()->GetSubsystem<UStageLanguageSettings>())
		bEnglish = Language->IsEnglish();
	RefreshDisplay();
	RefreshGraphics();
}

void USettingsDisplayWidget::ApplySettings() const
{
	if (auto* Settings = UGameUserSettings::GetGameUserSettings())
	{
		const bool bWindowModeChanged = Settings->GetFullscreenMode() != WindowMode;
		const bool bGraphicsChanged = !bRequestHardwareBenchmark && Settings->ScalabilityQuality != Graphics;
		if (bWindowModeChanged || Settings->IsVSyncEnabled() != bVSync
		    || !FMath::IsNearlyEqual(Settings->GetFrameRateLimit(), FrameLimit) || bGraphicsChanged)
		{
			Settings->SetVSyncEnabled(bVSync);
			Settings->SetFrameRateLimit(FrameLimit);
			if (bGraphicsChanged) Settings->ScalabilityQuality = Graphics;
			if (bWindowModeChanged)
			{
				Settings->SetFullscreenMode(WindowMode);
				Settings->ConfirmVideoMode();
				Settings->ApplySettings(false);
			}
			else
			{
				const FGlobalComponentRecreateRenderStateContext RenderStateContext;
				Settings->ApplyNonResolutionSettings();
				Settings->SaveSettings();
			}
		}
		if (bRequestHardwareBenchmark) StageGraphicsSettings::ApplyAutomatic(*Settings);
		else
		{
			StageGraphicsSettings::SetAutomatic(bAutomaticGraphics);
			StageGraphicsSettings::ApplyViewportScaling(*Settings);
		}
	}
	if (auto* Language = GetGameInstance()->GetSubsystem<UStageLanguageSettings>(); Language && Language->IsEnglish() != bEnglish)
		Language->SetEnglish(bEnglish);
}

void USettingsDisplayWidget::RefreshDisplay()
{
	OnDisplayValuesChanged(WindowMode, bVSync, FrameLimit);
	if (LanguageValue) LanguageValue->SetText(bEnglish ? INVTEXT("English") : INVTEXT("Русский"));
}

void USettingsDisplayWidget::CycleWindowMode()
{
	switch (WindowMode)
	{
	case EWindowMode::Fullscreen:
		WindowMode = EWindowMode::WindowedFullscreen;
		break;
	case EWindowMode::WindowedFullscreen:
		WindowMode = EWindowMode::Windowed;
		break;
	default:
		WindowMode = EWindowMode::Fullscreen;
		break;
	}
	RefreshDisplay();
}

void USettingsDisplayWidget::ToggleVSync()
{
	bVSync = !bVSync;
	RefreshDisplay();
}

void USettingsDisplayWidget::CycleFrameLimit()
{
	const int32 Index = Algo::IndexOf(FrameLimits, FrameLimit);
	FrameLimit = FrameLimits[(Index + 1) % UE_ARRAY_COUNT(FrameLimits)];
	RefreshDisplay();
}

void USettingsDisplayWidget::CycleLanguage()
{
	bEnglish = !bEnglish;
	RefreshDisplay();
}

void USettingsDisplayWidget::RefreshGraphics()
{
	if (GraphicsPresetValue)
		GraphicsPresetValue->SetText(bAutomaticGraphics ? LOCTEXT("Automatic", "Авто") : QualityLabel(Graphics.GetSingleQualityLevel()));
	if (RenderScaleValue)
	{
		FNumberFormattingOptions Format;
		Format.MaximumFractionalDigits = 0;
		RenderScaleValue->SetText(FText::AsPercent(GetRenderScale(Graphics.ResolutionQuality) / 100.f, &Format));
	}
	if (ShadowsValue) ShadowsValue->SetText(QualityLabel(Graphics.ShadowQuality));
	if (TexturesValue) TexturesValue->SetText(QualityLabel(Graphics.TextureQuality));
	if (EffectsValue) EffectsValue->SetText(QualityLabel(Graphics.EffectsQuality));
}

void USettingsDisplayWidget::CycleGraphicsPreset()
{
	const int32 Current = Graphics.GetSingleQualityLevel();
	const bool bSelectAutomatic = !bAutomaticGraphics && Current >= QualityLevels - 1;
	if (!bSelectAutomatic) Graphics.SetFromSingleQualityLevel(bAutomaticGraphics ? 0 : NextQuality(Current));
	bAutomaticGraphics = bSelectAutomatic;
	bRequestHardwareBenchmark = bSelectAutomatic;
	RefreshGraphics();
}

void USettingsDisplayWidget::CycleRenderScale()
{
	bAutomaticGraphics = bRequestHardwareBenchmark = false;
	const float CurrentScale = GetRenderScale(Graphics.ResolutionQuality);
	Graphics.ResolutionQuality = RenderScales[0];
	for (const float Scale : RenderScales)
	{
		if (Scale <= CurrentScale + KINDA_SMALL_NUMBER) continue;
		Graphics.ResolutionQuality = Scale;
		break;
	}
	RefreshGraphics();
}

void USettingsDisplayWidget::CycleShadows()
{
	bAutomaticGraphics = bRequestHardwareBenchmark = false;
	Graphics.SetShadowQuality(NextQuality(Graphics.ShadowQuality));
	RefreshGraphics();
}

void USettingsDisplayWidget::CycleTextures()
{
	bAutomaticGraphics = bRequestHardwareBenchmark = false;
	Graphics.SetTextureQuality(NextQuality(Graphics.TextureQuality));
	RefreshGraphics();
}

void USettingsDisplayWidget::CycleEffects()
{
	bAutomaticGraphics = bRequestHardwareBenchmark = false;
	Graphics.SetEffectsQuality(NextQuality(Graphics.EffectsQuality));
	RefreshGraphics();
}

#undef LOCTEXT_NAMESPACE
