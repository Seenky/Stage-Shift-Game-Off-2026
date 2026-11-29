#include "UI/StageLevelTransitionSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LevelStreaming.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Slate/SGameLayerManager.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SViewport.h"

DEFINE_LOG_CATEGORY_STATIC(LogStageLevelTransition, Log, All);

namespace
{
constexpr int32 CloseFrameCount = 20;
constexpr int32 OpenFrameCount = 18;
constexpr int32 HoldFrame = CloseFrameCount - 1;
constexpr double FrameRate = 30.0;

void AddAtlasFrames(UTexture2D& Atlas, int32 Count, TArray<FSlateBrush>& Frames)
{
	const FVector2D FrameSize(768, 432);
	const FVector2D Gutter(4, 4);
	const FVector2D AtlasSize(Atlas.GetSizeX(), Atlas.GetSizeY());
	for (int32 Frame = 0; Frame < Count; ++Frame)
	{
		const FVector2D Cell(Frame % 5, Frame / 5);
		const FVector2D Origin = Cell * (FrameSize + Gutter * 2.0) + Gutter;
		FSlateBrush& Brush = Frames.AddDefaulted_GetRef();
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.SetResourceObject(&Atlas);
		Brush.SetImageSize(FrameSize);
		Brush.SetUVRegion(FBox2d(Origin / AtlasSize, (Origin + FrameSize) / AtlasSize));
	}
}
}

class SStageCurtainImage final : public SImage
{
public:
	void Show(const FSlateBrush* Frame)
	{
		if (CurrentFrame == Frame) return;
		CurrentFrame = Frame;
		SetImage(Frame);
	}

	bool HasPainted(const FSlateBrush* Frame) const { return LastPaintedFrame == Frame; }

	int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const int32 PaintedLayer = SImage::OnPaint(Args, Geometry, CullingRect, Elements, Layer, Style, bParentEnabled);
		LastPaintedFrame = CurrentFrame;
		return PaintedLayer;
	}

private:
	const FSlateBrush* CurrentFrame = nullptr;
	mutable const FSlateBrush* LastPaintedFrame = nullptr;
};

class FStageTransitionInput final : public IInputProcessor
{
public:
	explicit FStageTransitionInput(UGameViewportClient& InViewport) : Viewport(&InViewport) {}

	void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
	bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override { return IsGameInput(Slate, Event); }
	bool HandleKeyUpEvent(FSlateApplication& Slate, const FKeyEvent& Event) override { return IsGameInput(Slate, Event); }
	bool HandleAnalogInputEvent(FSlateApplication& Slate, const FAnalogInputEvent& Event) override { return IsGameInput(Slate, Event); }

private:
	bool IsGameInput(FSlateApplication& Slate, const FInputEvent& Event) const
	{
		const UGameViewportClient* Client = Viewport.Get();
		const auto User = Slate.GetUser(Event);
		if (!Client || !User) return false;
		const auto Layers = Client->GetGameLayerManager();
		return User->IsWidgetInFocusPath(Client->GetGameViewportWidget())
		    || (Layers && User->IsWidgetInFocusPath(Layers->AsWidget()));
	}

	TWeakObjectPtr<UGameViewportClient> Viewport;
};

void UStageLevelTransitionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!FApp::CanEverRender()) return;

	auto* Close = LoadObject<UTexture2D>(nullptr,
	    TEXT("/Game/DEV/UI/Transitions/Curtain/T_StageTransitionCurtain_Close.T_StageTransitionCurtain_Close"));
	auto* Open = LoadObject<UTexture2D>(nullptr,
	    TEXT("/Game/DEV/UI/Transitions/Curtain/T_StageTransitionCurtain_Open.T_StageTransitionCurtain_Open"));
	if (Close && Open)
	{
		CurtainTextures = {Close, Open};
		CurtainFrames.Reserve(CloseFrameCount + OpenFrameCount);
		AddAtlasFrames(*Close, CloseFrameCount, CurtainFrames);
		AddAtlasFrames(*Open, OpenFrameCount, CurtainFrames);
		CurtainCloseSound = LoadObject<USoundBase>(nullptr,
		    TEXT("/Game/SOUNDS/UI/Transitions/S_CurtainTransition_Close.S_CurtainTransition_Close"));
		CurtainOpenSound = LoadObject<USoundBase>(nullptr,
		    TEXT("/Game/SOUNDS/UI/Transitions/S_CurtainTransition_Open.S_CurtainTransition_Open"));
	}

	GameStartedHandle = FWorldDelegates::OnStartGameInstance.AddUObject(this, &ThisClass::OnGameStarted);
	PostLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::OnMapLoaded);
	if (GEngine) TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::OnTravelFailure);
}

void UStageLevelTransitionSubsystem::Deinitialize()
{
	ClearTransition();
	FWorldDelegates::OnStartGameInstance.Remove(GameStartedHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadHandle);
	if (GEngine) GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	Super::Deinitialize();
}

bool UStageLevelTransitionSubsystem::Travel(UWorld* World, const TSoftObjectPtr<UWorld>& Level, FSimpleDelegate OnFailure)
{
	if (!World || Level.IsNull()) return false;
	const auto* GameInstance = World->GetGameInstance();
	auto* Transition = GameInstance ? GameInstance->GetSubsystem<UStageLevelTransitionSubsystem>() : nullptr;
	if (!Transition || Transition->IsTransitionInProgress()) return false;

	// PIE can remap the soft reference to a play-world package that is already unloaded.
	const FSoftObjectPath DestinationPath(UWorld::RemovePIEPrefix(Level.ToSoftObjectPath().ToString()));
	if (!FPackageName::DoesPackageExist(DestinationPath.GetLongPackageName())) return false;
	return Transition->Start(*World, TSoftObjectPtr<UWorld>(DestinationPath), MoveTemp(OnFailure));
}

bool UStageLevelTransitionSubsystem::Start(UWorld& World, const TSoftObjectPtr<UWorld>& Level, FSimpleDelegate OnFailure)
{
	if (!ShowCurtain(0))
	{
		UGameplayStatics::OpenLevelBySoftObjectPtr(&World, Level);
		return true;
	}

	DepartingWorld = &World;
	Destination = Level;
	FailureCallback = MoveTemp(OnFailure);
	++TravelRequest;
	if (auto* Player = GetGameInstance()->GetFirstLocalPlayerController(&World)) Player->FlushPressedKeys();
	Phase = EPhase::Closing;
	UE_LOG(LogStageLevelTransition, Verbose, TEXT("Closing curtain for %s"), *Level.ToSoftObjectPath().GetLongPackageName());
	return true;
}

bool UStageLevelTransitionSubsystem::ShowCurtain(int32 Frame)
{
	auto* Client = GetGameInstance()->GetGameViewportClient();
	if (CurtainFrames.IsEmpty() || !Client || !Client->GetGameViewportWidget() || !FSlateApplication::IsInitialized()) return false;

	Viewport = Client;
	Curtain = SNew(SStageCurtainImage);
	Curtain->Show(&CurtainFrames[Frame]);
	Curtain->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([](const FGeometry&, const FPointerEvent&)
	{
		return FReply::Handled();
	}));
	Client->AddViewportWidgetContent(Curtain.ToSharedRef(), 10000);
	ViewportDrawHandle = Client->OnEndDraw().AddUObject(this, &ThisClass::OnViewportDrawn);
	InputBlocker = MakeShared<FStageTransitionInput>(*Client);
	FSlateApplication::Get().RegisterInputPreProcessor(InputBlocker, 0);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickTransition));
	return true;
}

void UStageLevelTransitionSubsystem::OnGameStarted(UGameInstance* Instance)
{
	if (Instance != GetGameInstance() || Phase != EPhase::Idle || !Instance->GetWorld() || !ShowCurtain(HoldFrame)) return;
	ArrivingWorld = Instance->GetWorld();
	Phase = EPhase::WaitingForView;
	UE_LOG(LogStageLevelTransition, Verbose, TEXT("Startup curtain on %s"), *ArrivingWorld->GetName());
}

bool UStageLevelTransitionSubsystem::TickTransition(float)
{
	switch (Phase)
	{
	case EPhase::Closing:
	{
		if (PhaseStartedAt == 0.0)
		{
			if (Curtain->HasPainted(&CurtainFrames[0])) BeginCurtainMotion(DepartingWorld.Get(), CurtainCloseSound);
			break;
		}
		const int32 Frame = FMath::Min(GetElapsedFrames(), HoldFrame);
		Curtain->Show(&CurtainFrames[Frame]);
		if (Frame == HoldFrame) Phase = EPhase::Covered;
		break;
	}
	case EPhase::Covered:
		// Package finalization and world initialization both happen behind the drawn cover.
		if (Curtain->HasPainted(&CurtainFrames[HoldFrame]))
		{
			Phase = EPhase::Preloading;
			const FName Target = Destination.ToSoftObjectPath().GetLongPackageFName();
			const UWorld* Source = DepartingWorld.Get();
			// A restart must release the old world before reloading its package.
			if (!Source || FName(UWorld::RemovePIEPrefix(Source->GetPackage()->GetName())) != Target)
				PreloadPackage(Target);
		}
		break;
	case EPhase::Preloading:
		if (PendingPackages == 0)
		{
			Phase = EPhase::Loading;
			UE_LOG(LogStageLevelTransition, Verbose, TEXT("Curtain fully drawn, travelling to %s"), *Destination.ToSoftObjectPath().GetLongPackageName());
			UGameplayStatics::OpenLevelBySoftObjectPtr(DepartingWorld.Get(), Destination);
		}
		break;
	case EPhase::Opening:
	{
		if (PhaseStartedAt == 0.0) BeginCurtainMotion(ArrivingWorld.Get(), CurtainOpenSound);
		const int32 Frame = GetElapsedFrames();
		if (Frame > OpenFrameCount)
		{
			TickHandle.Reset();
			ClearTransition();
			return false;
		}
		Curtain->Show(&CurtainFrames[HoldFrame + Frame]);
		break;
	}
	default:
		break;
	}
	return true;
}

void UStageLevelTransitionSubsystem::BeginCurtainMotion(UWorld* World, USoundBase* Sound)
{
	PhaseStartedAt = FPlatformTime::Seconds();
	if (World && Sound)
	{
		UGameplayStatics::PlaySound2D(World, Sound);
		UE_LOG(LogStageLevelTransition, Verbose, TEXT("Playing curtain sound %s on %s"), *Sound->GetName(), *World->GetName());
	}
}

int32 UStageLevelTransitionSubsystem::GetElapsedFrames() const
{
	return FMath::FloorToInt((FPlatformTime::Seconds() - PhaseStartedAt) * FrameRate);
}

void UStageLevelTransitionSubsystem::PreloadPackage(FName PackageName)
{
	++PendingPackages;
	UE_LOG(LogStageLevelTransition, Verbose, TEXT("Asynchronously preloading %s behind curtain"), *PackageName.ToString());
	LoadPackageAsync(PackageName.ToString(), FLoadPackageAsyncDelegate::CreateUObject(this, &ThisClass::OnPackagePreloaded, TravelRequest));
}

void UStageLevelTransitionSubsystem::OnPackagePreloaded(const FName& PackageName, UPackage* Package, EAsyncLoadingResult::Type Result, uint32 Request)
{
	if (Phase != EPhase::Preloading || Request != TravelRequest) return;
	auto* World = Result == EAsyncLoadingResult::Succeeded && Package ? UWorld::FindWorldInPackage(Package) : nullptr;
	if (!World)
	{
		FailTransition(FString::Printf(TEXT("Could not preload %s"), *PackageName.ToString()));
		return;
	}
	PreloadedWorlds.Add(World);
	if (PackageName == Destination.ToSoftObjectPath().GetLongPackageFName())
	{
		TSet<FName> AlwaysLoadedPackages;
		for (const ULevelStreaming* Level : World->GetStreamingLevels())
		{
			if (Level && Level->ShouldBeAlwaysLoaded()) AlwaysLoadedPackages.Add(Level->GetWorldAssetPackageFName());
		}
		AlwaysLoadedPackages.Remove(PackageName);
		for (FName Name : AlwaysLoadedPackages) PreloadPackage(Name);
	}
	--PendingPackages;
}

void UStageLevelTransitionSubsystem::OnMapLoaded(UWorld* World)
{
	if (Phase != EPhase::Loading || !World || World->GetGameInstance() != GetGameInstance()) return;
	ArrivingWorld = World;
	PreloadedWorlds.Reset();
	Phase = EPhase::WaitingForView;
	UE_LOG(LogStageLevelTransition, Verbose, TEXT("Map loaded behind curtain: %s"), *World->GetName());
}

void UStageLevelTransitionSubsystem::OnViewportDrawn()
{
	const UWorld* World = ArrivingWorld.Get();
	if (Phase != EPhase::WaitingForView || !World || !World->HasBegunPlay()) return;
	const auto* Player = GetGameInstance()->GetFirstLocalPlayerController(World);
	if (!Player || !Player->HasActorBegunPlay() || !IsValid(Player->GetViewTarget())) return;
	Phase = EPhase::Opening;
	PhaseStartedAt = 0.0;
	UE_LOG(LogStageLevelTransition, Verbose, TEXT("Opening curtain on %s"), *World->GetName());
}

void UStageLevelTransitionSubsystem::OnTravelFailure(UWorld* World, ETravelFailure::Type, const FString& Reason)
{
	if (Phase != EPhase::Loading || (World != DepartingWorld.Get() && World != GetWorld())) return;
	FailTransition(Reason);
}

void UStageLevelTransitionSubsystem::FailTransition(const FString& Reason)
{
	UE_LOG(LogStageLevelTransition, Warning, TEXT("Curtain travel failed: %s"), *Reason);
	FSimpleDelegate OnFailure = MoveTemp(FailureCallback);
	ClearTransition();
	OnFailure.ExecuteIfBound();
}

void UStageLevelTransitionSubsystem::ClearTransition()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	if (InputBlocker && FSlateApplication::IsInitialized())
		FSlateApplication::Get().UnregisterInputPreProcessor(InputBlocker);
	InputBlocker.Reset();

	if (auto* Client = Viewport.Get())
	{
		Client->OnEndDraw().Remove(ViewportDrawHandle);
		if (Curtain) Client->RemoveViewportWidgetContent(Curtain.ToSharedRef());
	}
	ViewportDrawHandle.Reset();
	Curtain.Reset();
	Viewport.Reset();
	DepartingWorld.Reset();
	ArrivingWorld.Reset();
	Destination.Reset();
	PreloadedWorlds.Reset();
	PendingPackages = 0;
	PhaseStartedAt = 0.0;
	FailureCallback.Unbind();
	Phase = EPhase::Idle;
}
