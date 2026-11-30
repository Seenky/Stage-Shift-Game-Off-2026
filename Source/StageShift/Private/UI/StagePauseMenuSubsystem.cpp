#include "UI/StagePauseMenuSubsystem.h"

#include "Components/Button.h"
#include "Core/PlayerCharacter.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Slate/SGameLayerManager.h"
#include "Stage/Core/Data/StageDataAsset.h"
#include "Stage/Core/StageManager.h"
#include "UI/SettingsWidget.h"
#include "UI/StageBriefingWidget.h"
#include "UI/StageLevelTransitionSubsystem.h"
#include "UI/StagePauseWidget.h"
#include "Widgets/SViewport.h"

namespace
{
const TCHAR* HubPackage = TEXT("/Game/LVL/Hub/LVL_Hub");
const TCHAR* HubLevel = TEXT("/Game/LVL/Hub/LVL_Hub.LVL_Hub");
const TCHAR* MenuLevel = TEXT("/Game/LVL/Menu/LVL_Menu.LVL_Menu");

bool HasGameFocus(const FSlateUser& User, const UGameViewportClient& Viewport)
{
	const auto Layers = Viewport.GetGameLayerManager();
	return User.IsWidgetInFocusPath(Viewport.GetGameViewportWidget()) || (Layers && User.IsWidgetInFocusPath(Layers->AsWidget()));
}
}

class FStagePauseInput final : public IInputProcessor
{
public:
	explicit FStagePauseInput(UStagePauseMenuSubsystem& InOwner) : Owner(InOwner) {}

	void Tick(float, FSlateApplication& Slate, TSharedRef<ICursor>) override { Owner.KeepPanelFocus(Slate); }

	bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
	{
		const FKey Key = Event.GetKey();
		const bool bStart = Key == EKeys::Gamepad_Special_Right;
		const auto* Player = Owner.GetLocalPlayer();
		const auto User = Slate.GetUser(Event);
		if (!Player || !Player->ViewportClient || !User || Player->GetSlateUser() != User) return false;
		Owner.KeepPanelFocus(Slate);
		if (!bStart && Key != EKeys::Escape) return false;
		if (!HasGameFocus(*User, *Player->ViewportClient)) return false;
		return Event.IsRepeat() ? Owner.PausePanel != nullptr : Owner.TogglePause(bStart);
	}

private:
	UStagePauseMenuSubsystem& Owner;
};

void UStagePauseMenuSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	WorldTearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &ThisClass::OnWorldTearDown);
	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FStagePauseInput>(*this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, EInputPreProcessorType::PreGame);
	}
}

void UStagePauseMenuSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(WorldTearDownHandle);
	if (InputProcessor && FSlateApplication::IsInitialized())
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	InputProcessor.Reset();
	RemovePanels();
	Super::Deinitialize();
}

void UStagePauseMenuSubsystem::RestoreGameplayInput(APlayerController& Player, bool bFlushInput)
{
	const auto* LocalPlayer = Player.GetLocalPlayer();
	if (!LocalPlayer || !LocalPlayer->ViewportClient) return;

	Player.SetInputMode(FInputModeGameOnly());
	// GameOnly sets LockOnCapture. Keep the cursor confined while the gameplay window has focus.
	LocalPlayer->ViewportClient->SetMouseLockMode(EMouseLockMode::LockAlways);
	if (bFlushInput) Player.FlushPressedKeys();
}

void UStagePauseMenuSubsystem::TrackModal(UUserWidget& Panel, UWidget& InitialFocus)
{
	TrackedModal = &Panel;
	TrackedModalFocus = &InitialFocus;
	PanelFocus = InitialFocus.GetCachedWidget();
}

bool UStagePauseMenuSubsystem::TogglePause(bool bStartButton)
{
	auto* Player = GetLocalPlayer()->PlayerController.Get();
	if (!Player || !Cast<APlayerCharacter>(Player->GetPawn())) return false;
	const auto* Transition = Player->GetGameInstance()->GetSubsystem<UStageLevelTransitionSubsystem>();
	if (bTravelling || (Transition && Transition->IsTransitionInProgress())) return true;
	if (SettingsPanel)
		CloseSettings();
	else if (ScriptPanel)
		CloseScript();
	else if (PausePanel)
		Resume();
	else
	{
		// Keep Escape as Back in existing interfaces such as the stage selector.
		if (!bStartButton && GetLocalPlayer()->ViewportClient->IgnoreInput()
		    && UWorld::RemovePIEPrefix(Player->GetWorld()->GetPackage()->GetName()) == HubPackage)
			return false;
		return OpenPause(*Player);
	}
	return true;
}

bool UStagePauseMenuSubsystem::OpenPause(APlayerController& Player)
{
	UWorld* World = Player.GetWorld();
	bHub = UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) == HubPackage;
	ExitLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(bHub ? MenuLevel : HubLevel));
	const AStageManager* Stage = nullptr;
	if (!bHub)
	{
		for (TActorIterator<AStageManager> It(World); It; ++It)
		{
			if (!It->ConfiguredProduction && !It->ConfiguredStage) continue;
			Stage = *It;
			break;
		}
		if (!Stage) return false;
		if (Stage->IsCurtainCallActive()) return true;
		if (!Stage->ResultReturnLevel.IsNull()) ExitLevel = Stage->ResultReturnLevel;
	}

	static const TSoftClassPtr<UStagePauseWidget> PanelClass(FSoftObjectPath(TEXT("/Game/DEV/UI/Pause/W_StagePause.W_StagePause_C")));
	auto* Panel = CreateWidget<UStagePauseWidget>(&Player, PanelClass.LoadSynchronous());
	if (!Panel) return false;
	const bool bWasPaused = UGameplayStatics::IsGamePaused(World);
	if (!bWasPaused && !Player.SetPause(true)) return false;
	if (!Panel->AddToPlayerScreen(100))
	{
		if (!bWasPaused) Player.SetPause(false);
		return false;
	}

	PausedPlayer = &Player;
	PausedWorld = World;
	PausedStage = Stage;
	bOwnsPause = !bWasPaused;
	bPreviousCursor = Player.bShowMouseCursor;
	bPreviousUIOnly = GetLocalPlayer()->ViewportClient->IgnoreInput();
	if (const auto User = GetLocalPlayer()->GetSlateUser()) PreviousFocus = User->GetFocusedWidget();
	PausePanel = Panel;
	const auto* Scenario = Stage ? Stage->GetCurrentScenario() : nullptr;
	const auto* Briefing = Cast<UStageBriefingWidget>(TrackedModal.Get());
	PausePanel->Configure(bHub, Scenario && !Scenario->SceneBriefing.IsEmpty() && (!Briefing || !Briefing->IsInViewport()));
	PausePanel->OnCloseRequested.AddUObject(this, &ThisClass::Resume);
	PausePanel->OnSettings.BindUObject(this, &ThisClass::OpenSettings);
	PausePanel->OnScript.BindUObject(this, &ThisClass::OpenScript);
	PausePanel->OnRestart.BindUObject(this, &ThisClass::RestartLevel);
	PausePanel->OnLeave.BindUObject(this, &ThisClass::LeaveLevel);
	FocusPanel(*PausePanel->GetInitialFocus());
	return true;
}

void UStagePauseMenuSubsystem::Resume()
{
	auto* Player = PausedPlayer.Get();
	if (!Player || bTravelling) return;
	const auto Focus = PreviousFocus.Pin();
	RemovePanels();
	if (bOwnsPause) Player->SetPause(false);
	Player->bShowMouseCursor = bPreviousCursor;
	if (bPreviousUIOnly)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Focus);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Player->SetInputMode(Mode);
		Player->FlushPressedKeys();
	}
	else
	{
		RestoreGameplayInput(*Player);
	}
}

void UStagePauseMenuSubsystem::OpenSettings()
{
	if (!PausePanel || SettingsPanel || bTravelling) return;
	static const TSoftClassPtr<USettingsWidget> SettingsClass(
	    FSoftObjectPath(TEXT("/Game/LVL/Menu/UI/Widgets/W_MenuSettings.W_MenuSettings_C")));
	SettingsPanel = CreateWidget<USettingsWidget>(PausedPlayer.Get(), SettingsClass.LoadSynchronous());
	if (!SettingsPanel || !SettingsPanel->AddToPlayerScreen(101))
	{
		SettingsPanel = nullptr;
		return;
	}
	SettingsPanel->OnCloseRequested.AddUObject(this, &ThisClass::CloseSettings);
	PausePanel->SetSettingsVisible(true);
	FocusPanel(*SettingsPanel->GetInitialFocus());
}

void UStagePauseMenuSubsystem::CloseSettings()
{
	if (!SettingsPanel || !PausePanel) return;
	SettingsPanel->OnCloseRequested.RemoveAll(this);
	SettingsPanel->RemoveFromParent();
	SettingsPanel = nullptr;
	PausePanel->SetSettingsVisible(false);
	FocusPanel(*PausePanel->GetSettingsButton());
}

void UStagePauseMenuSubsystem::OpenScript()
{
	const auto* Stage = PausedStage.Get();
	const auto* Scenario = Stage ? Stage->GetCurrentScenario() : nullptr;
	auto* Player = PausedPlayer.Get();
	if (!PausePanel || ScriptPanel || SettingsPanel || bTravelling || !Player || !Scenario || Scenario->SceneBriefing.IsEmpty()) return;

	auto* Panel = CreateWidget<UStageBriefingWidget>(Player, Stage->BriefingWidgetClass.LoadSynchronous());
	if (!Panel) return;
	Panel->SetScriptReference(Scenario->SceneBriefing, Scenario->BriefingProps, FSimpleDelegate::CreateUObject(this, &ThisClass::CloseScript));
	if (!Panel->AddToPlayerScreen(101)) return;
	ScriptPanel = Panel;
	PausePanel->SetVisibility(ESlateVisibility::Collapsed);
	FocusPanel(*ScriptPanel->GetContinueButton());
}

void UStagePauseMenuSubsystem::CloseScript()
{
	if (!ScriptPanel || !PausePanel) return;
	ScriptPanel->RemoveFromParent();
	ScriptPanel = nullptr;
	PausePanel->SetVisibility(ESlateVisibility::Visible);
	FocusPanel(*PausePanel->GetScriptButton());
}

void UStagePauseMenuSubsystem::FocusPanel(UWidget& Target)
{
	auto* Player = PausedPlayer.Get();
	if (!Player) return;
	const auto FocusWidget = Target.TakeWidget();
	PanelFocus = FocusWidget;
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(FocusWidget);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Player->SetInputMode(Mode);
	Player->bShowMouseCursor = true;
	Player->FlushPressedKeys();
}

void UStagePauseMenuSubsystem::KeepPanelFocus(FSlateApplication& Slate)
{
	const ULocalPlayer* Player = GetLocalPlayer();
	if (bTravelling || !Player || !Player->ViewportClient || !Slate.IsActive()) return;
	UMenuPanelWidget* MenuPanel = SettingsPanel ? static_cast<UMenuPanelWidget*>(SettingsPanel.Get()) : PausePanel.Get();
	const UUserWidget* Panel = ScriptPanel ? static_cast<UUserWidget*>(ScriptPanel.Get())
	    : MenuPanel ? static_cast<UUserWidget*>(MenuPanel) : TrackedModal.Get();
	if (!Panel || !Panel->IsInViewport() || Panel->GetOwningPlayer() != Player->PlayerController.Get()) return;
	const auto View = Player->ViewportClient->GetGameViewportWidget();
	const auto User = Player->GetSlateUser();
	if (!View || !User) return;
	const auto GameWindow = Slate.FindWidgetWindow(View.ToSharedRef());
	if (!GameWindow || GameWindow != Slate.GetActiveTopLevelWindow()) return;

	const auto Current = User->GetFocusedWidget();
	if (User->IsWidgetInFocusPath(Panel->GetCachedWidget()))
	{
		if (Current) PanelFocus = Current;
		return;
	}
	// A returning game viewport can steal focus from the active panel. Leave
	// tool windows and popup widgets alone while they have their own focus.
	if (Current && Current != GameWindow && !HasGameFocus(*User, *Player->ViewportClient)) return;
	const auto Previous = PanelFocus.Pin();
	if (Previous && Previous->IsEnabled() && Slate.SetUserFocus(User->GetUserIndex(), Previous, EFocusCause::SetDirectly)) return;
	UWidget* InitialFocus = ScriptPanel ? static_cast<UWidget*>(ScriptPanel->GetContinueButton())
	    : MenuPanel ? MenuPanel->GetInitialFocus() : TrackedModalFocus.Get();
	if (InitialFocus) InitialFocus->SetUserFocus(Player->PlayerController.Get());
}

void UStagePauseMenuSubsystem::RestartLevel()
{
	const UWorld* World = PausedWorld.Get();
	if (!World || bHub) return;
	const FString Package = UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
	Travel(TSoftObjectPtr<UWorld>(FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package))));
}

void UStagePauseMenuSubsystem::LeaveLevel()
{
	Travel(ExitLevel);
}

void UStagePauseMenuSubsystem::Travel(const TSoftObjectPtr<UWorld>& Level)
{
	if (!PausePanel || bTravelling) return;
	bTravelling = UStageLevelTransitionSubsystem::Travel(PausedWorld.Get(), Level,
	    FSimpleDelegate::CreateUObject(this, &ThisClass::HandleTravelFailure));
	if (!bTravelling) HandleTravelFailure();
}

void UStagePauseMenuSubsystem::HandleTravelFailure()
{
	bTravelling = false;
	if (PausePanel) PausePanel->ShowTravelError();
}

void UStagePauseMenuSubsystem::OnWorldTearDown(UWorld* World)
{
	if (World != PausedWorld.Get()) return;
	// The viewport survives map travel and must not keep the outgoing panel's UI-only mode.
	if (auto* Player = PausedPlayer.Get()) Player->SetInputMode(FInputModeGameOnly());
	RemovePanels();
}

void UStagePauseMenuSubsystem::RemovePanels()
{
	if (ScriptPanel)
	{
		ScriptPanel->RemoveFromParent();
		ScriptPanel = nullptr;
	}
	if (SettingsPanel)
	{
		SettingsPanel->OnCloseRequested.RemoveAll(this);
		SettingsPanel->RemoveFromParent();
		SettingsPanel = nullptr;
	}
	if (PausePanel)
	{
		PausePanel->OnCloseRequested.RemoveAll(this);
		PausePanel->OnSettings.Unbind();
		PausePanel->OnScript.Unbind();
		PausePanel->OnRestart.Unbind();
		PausePanel->OnLeave.Unbind();
		PausePanel->RemoveFromParent();
		PausePanel = nullptr;
	}
	PreviousFocus.Reset();
	PanelFocus.Reset();
	PausedPlayer.Reset();
	PausedWorld.Reset();
	PausedStage.Reset();
	bTravelling = false;
}
