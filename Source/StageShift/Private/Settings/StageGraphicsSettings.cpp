#include "Settings/StageGraphicsSettings.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogStageGraphics, Log, All);

namespace
{
	constexpr TCHAR GraphicsSection[] = TEXT("StageShift.Graphics");
	constexpr TCHAR AutomaticKey[] = TEXT("AutomaticPreset");
	// Unreal's default benchmark reaches High graphics at an index of 42.
	constexpr float WeakGPUIndex = 42.f;
	constexpr double WeakRenderPixelBudget = 360000.0;
	constexpr double WeakSceneOutputPixels = 1280.0 * 720.0;
	bool bFirstRunPending = false;

	bool CanBenchmark()
	{
		return FApp::CanEverRender() && !IsRunningCommandlet()
		    && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	}

	bool IsWeakGPU(float GPUIndex)
	{
		return !FMath::IsFinite(GPUIndex) || GPUIndex < WeakGPUIndex;
	}

	double GetOutputPixels(const UGameUserSettings& Settings)
	{
		const FViewport* Viewport = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
		const FIntPoint ViewportSize = Viewport ? Viewport->GetSizeXY() : FIntPoint::ZeroValue;
		const FIntPoint Size = ViewportSize.X > 0 && ViewportSize.Y > 0 ? ViewportSize : Settings.GetScreenResolution();
		return static_cast<double>(Size.X) * Size.Y;
	}
}

void StageGraphicsSettings::CaptureInitialProfile()
{
	// Startup graphics defaults contain a render scale, while a saved profile also has quality groups.
	int32 SavedQuality = INDEX_NONE;
	bFirstRunPending = !GIsEditor && CanBenchmark() && GConfig
	    && !GConfig->GetInt(TEXT("ScalabilityGroups"), TEXT("sg.ViewDistanceQuality"), SavedQuality, GGameUserSettingsIni);
}

void StageGraphicsSettings::ApplyFirstRun()
{
	if (!GEngine || !CanBenchmark()) return;
	if (auto* Settings = GEngine->GetGameUserSettings())
	{
		if (bFirstRunPending)
		{
			bFirstRunPending = false;
			ApplyAutomatic(*Settings);
		}
		else if (IsAutomatic()) ApplyViewportScaling(*Settings);
	}
}

bool StageGraphicsSettings::ApplyAutomatic(UGameUserSettings& Settings)
{
	if (!CanBenchmark()) return false;

	Settings.RunHardwareBenchmark(5);
	const float CPUIndex = Settings.GetLastCPUBenchmarkResult();
	const float GPUIndex = Settings.GetLastGPUBenchmarkResult();
	auto& Quality = Settings.ScalabilityQuality;
	if (IsWeakGPU(GPUIndex))
	{
		const double OutputPixels = GetOutputPixels(Settings);
		Quality.SetFromSingleQualityLevel(0);
		Quality.SetTextureQuality(1);
		Quality.ResolutionQuality = OutputPixels > 0.0
		    ? FMath::Clamp(static_cast<float>(100.0 * FMath::Sqrt(WeakRenderPixelBudget / OutputPixels)), 1.f, 100.f)
		    : 62.5f;
	}
	SetAutomatic(true);
	Settings.ApplyHardwareBenchmarkResults();
	ApplyViewportScaling(Settings);
	UE_LOG(LogStageGraphics, Display, TEXT("Automatic graphics: CPU %.1f, GPU %.1f, render scale %.1f, shadows %d, textures %d, effects %d"),
	    CPUIndex, GPUIndex, Quality.ResolutionQuality, Quality.ShadowQuality, Quality.TextureQuality, Quality.EffectsQuality);
	return true;
}

void StageGraphicsSettings::ApplyViewportScaling(const UGameUserSettings& Settings)
{
	auto& Console = IConsoleManager::Get();
	auto* SceneOutput = Console.FindConsoleVariable(TEXT("r.SecondaryScreenPercentage.GameViewport"));
	auto* RenderScale = Console.FindConsoleVariable(TEXT("r.ScreenPercentage"));
	if (!SceneOutput || !RenderScale) return;

	const double OutputPixels = GetOutputPixels(Settings);
	if (IsAutomatic() && IsWeakGPU(Settings.GetLastGPUBenchmarkResult()) && OutputPixels > WeakSceneOutputPixels)
	{
		// TSR resolves the scene to 720p-equivalent pixel count. The viewport upscales it before drawing the UI.
		// Keep the total render scale in GameUserSettings so manual settings can use the same percentage.
		const float SceneFraction = static_cast<float>(FMath::Sqrt(WeakSceneOutputPixels / OutputPixels));
		SceneOutput->Set(100.f * SceneFraction, ECVF_SetByGameOverride);
		RenderScale->Set(FMath::Min(100.f, Settings.ScalabilityQuality.ResolutionQuality / SceneFraction), ECVF_SetByGameOverride);
	}
	else
	{
		SceneOutput->Unset(ECVF_SetByGameOverride);
		RenderScale->Unset(ECVF_SetByGameOverride);
	}
}

bool StageGraphicsSettings::IsAutomatic()
{
	bool bAutomatic = false;
	if (GConfig) GConfig->GetBool(GraphicsSection, AutomaticKey, bAutomatic, GGameUserSettingsIni);
	return bAutomatic;
}

void StageGraphicsSettings::SetAutomatic(bool bAutomatic)
{
	if (!GConfig || IsAutomatic() == bAutomatic) return;
	GConfig->SetBool(GraphicsSection, AutomaticKey, bAutomatic, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
