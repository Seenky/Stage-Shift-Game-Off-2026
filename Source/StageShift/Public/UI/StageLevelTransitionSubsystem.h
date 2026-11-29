#pragma once

#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/UObjectGlobals.h"
#include "StageLevelTransitionSubsystem.generated.h"

class FStageTransitionInput;
class SStageCurtainImage;
class UGameInstance;
class UGameViewportClient;
class USoundBase;
class UTexture2D;

UCLASS()
class STAGESHIFT_API UStageLevelTransitionSubsystem final : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static bool Travel(UWorld* World, const TSoftObjectPtr<UWorld>& Level, FSimpleDelegate OnFailure = {});
	bool IsTransitionInProgress() const { return Phase != EPhase::Idle; }

private:
	enum class EPhase : uint8 { Idle, Closing, Covered, Preloading, Loading, WaitingForView, Opening };

	bool Start(UWorld& World, const TSoftObjectPtr<UWorld>& Level, FSimpleDelegate OnFailure);
	bool ShowCurtain(int32 Frame);
	bool TickTransition(float DeltaTime);
	void BeginCurtainMotion(UWorld* World, USoundBase* Sound);
	int32 GetElapsedFrames() const;
	void PreloadPackage(FName PackageName);
	void OnPackagePreloaded(const FName& PackageName, UPackage* Package, EAsyncLoadingResult::Type Result, uint32 Request);
	void OnGameStarted(UGameInstance* Instance);
	void OnMapLoaded(UWorld* World);
	void OnTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Reason);
	void OnViewportDrawn();
	void FailTransition(const FString& Reason);
	void ClearTransition();

	UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> CurtainTextures;
	UPROPERTY(Transient) TObjectPtr<USoundBase> CurtainCloseSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> CurtainOpenSound;
	UPROPERTY(Transient) TArray<TObjectPtr<UWorld>> PreloadedWorlds;

	TArray<FSlateBrush> CurtainFrames;
	TSharedPtr<SStageCurtainImage> Curtain;
	TSharedPtr<FStageTransitionInput> InputBlocker;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TWeakObjectPtr<UWorld> DepartingWorld;
	TWeakObjectPtr<UWorld> ArrivingWorld;
	TSoftObjectPtr<UWorld> Destination;
	FSimpleDelegate FailureCallback;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle GameStartedHandle;
	FDelegateHandle PostLoadHandle;
	FDelegateHandle TravelFailureHandle;
	FDelegateHandle ViewportDrawHandle;
	EPhase Phase = EPhase::Idle;
	double PhaseStartedAt = 0.0;
	uint32 TravelRequest = 0;
	int32 PendingPackages = 0;
};
