#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "Stage/Cues/StageCueTypes.h"
#include "Stage/Core/StageCastIntroductionLabel.h"
#include "StagePerformanceHUDWidget.generated.h"

class AStagePhysicsActor;
class UCanvasPanel;
class UImage;
class UInteractionOutlineComponent;
class UPanelWidget;
class UTextBlock;
class UTexture2D;

enum class EStagePerformanceSymbol : uint8
{
	FilledStar = 5,
	EmptyStar,
	Applause,
	Murmur,
	CurtainSlider,
	TurntableButton
};

struct FStagePerformanceCue
{
	EStageCueKind Kind = EStageCueKind::General;
	AActor* Actor = nullptr;
	int32 Number = 0;
	EStageCueWindowPhase Phase = EStageCueWindowPhase::Hidden;
	double StartsAt = 0.0;
	double EndsAt = 0.0;
	float WindowStart = 0.0f;
	float WindowEnd = 0.0f;
	TOptional<float> PausedProgress;
	bool bPreparation = false;
	TArray<AStagePhysicsActor*> PickupTargets;
	FText Caption;
	FText TargetLabel;
	UTexture2D* ItemIcon = nullptr;
	TOptional<EStagePerformanceSymbol> SymbolOverride;
	FText StatusLabel;
	bool bShowPreparationTarget = false;
	bool bChoiceOption = false;
};

struct FStagePerformanceChoice
{
	FStagePerformanceCue Options[2];
	double Deadline = 0.0;
};

USTRUCT()
struct FStageCueFabricPalette
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Appearance") FLinearColor Active = FLinearColor::White;
	UPROPERTY(EditAnywhere, Category = "Appearance") FLinearColor Upcoming = FLinearColor::White;
	UPROPERTY(EditAnywhere, Category = "Appearance") FLinearColor Late = FLinearColor::White;
	UPROPERTY(EditAnywhere, Category = "Appearance") FLinearColor ActiveInk = FLinearColor::White;
	UPROPERTY(EditAnywhere, Category = "Appearance") FLinearColor Stitch = FLinearColor::White;
};

UCLASS(Abstract)
class STAGESHIFT_API UStagePerformanceTagWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Present(const FStagePerformanceCue& Cue, const FText* StatusOverride = nullptr, const FStageCueFabricPalette* Palette = nullptr);
	void PresentName(const FText& Name);

protected:
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Appearance")
	void OnCueAppearanceChanged(bool bPreparation, bool bLate);

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ActorNumber;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> NumberBadge;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> CueIcon;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> CueItemIcon;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> CueFaceFabric;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> Timing;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> ActionStatus;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ActionPrompt;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CueCaption;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> CueCaptionFit;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CueTarget;
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") FLinearColor PreparationColor = FLinearColor(0.98f, 0.78f, 0.45f);
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") FLinearColor OpenColor = FLinearColor(0.12f, 0.46f, 0.32f);
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") FLinearColor ClosedColor = FLinearColor(0.62f, 0.09f, 0.07f);

private:
	int32 LastNumber = INDEX_NONE;
	int32 LastSymbol = INDEX_NONE;
	TWeakObjectPtr<UTexture2D> LastItemIcon;
	TOptional<EStageCueKind> LastKind;
	TOptional<EStageCueWindowPhase> LastPhase;
	bool bLastPreparation = false;
	FText LastCaption;
	FText LastTargetLabel;
	TOptional<FText> LastStatusOverride;
	double StartsAt = 0.0;
	double EndsAt = 0.0;
	TOptional<float> PausedProgress;
};

// Values the stage HUD needs; rendering never queries the scenario runner.
struct FStagePerformanceSummary
{
	bool bVisible = false;
	int32 Scene = 1;
	int32 SceneCount = 1;
	int32 Score = 0;
	int32 Stars = 0;
};
DECLARE_DELEGATE_OneParam(FStageCastIntroductionSource, TArray<FStageCastIntroductionLabel>&);

UCLASS(Abstract)
class STAGESHIFT_API UStagePerformanceHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetCastIntroductionSource(FStageCastIntroductionSource InSource);
	void Refresh(const FStagePerformanceSummary& Summary, TConstArrayView<FStagePerformanceCue> Cues, TConstArrayView<AActor*> Cast,
	    const FStagePerformanceChoice& Choice);
	void RefreshRehearsal(const FStagePerformanceCue& Cue, const FStageCueView* View);

protected:
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UCanvasPanel> ActorLayer;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UCanvasPanel> CastIntroductionLayer;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UPanelWidget> CueTags;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> ChoiceBlock;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> ChoiceFirst;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> ChoiceSecond;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ChoiceTime;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> SceneText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ScoreText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> StarOne;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> StarTwo;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> StarThree;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> ScoreFeedback;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ScoreDelta;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> AudienceFeedback;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> AudienceText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> AudienceIcon;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> RehearsalHint;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RehearsalDetails;
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") TSubclassOf<UStagePerformanceTagWidget> CueTagClass;
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") TSubclassOf<UStagePerformanceTagWidget> ChoiceTagClass;
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") TMap<EStageCueKind, FStageCueFabricPalette> CuePalettes;
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") TSubclassOf<UStagePerformanceTagWidget> ActorTagClass;
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") TSubclassOf<UStagePerformanceTagWidget> CastIntroductionTagClass;
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") FLinearColor PositiveColor = FLinearColor(0.63f, 0.9f, 0.61f);
	UPROPERTY(EditDefaultsOnly, Category = "Appearance") FLinearColor NegativeColor = FLinearColor(1.0f, 0.47f, 0.31f);

public:
	void HandleScoreChanged(int32 Amount);
	void HandleAudienceMurmur();

private:
	void ShowAudienceReaction(bool bPositive);
	void PositionActorTags(const FGeometry& Geometry);
	void PositionCastIntroductions(const FGeometry& Geometry, float DeltaSeconds);
	void UpdatePickupCueOutline(TConstArrayView<AStagePhysicsActor*> Props = {});
	UStagePerformanceTagWidget* GetTag(UPanelWidget& Panel, TSubclassOf<UStagePerformanceTagWidget> TagClass, int32 Index);

	FStageCastIntroductionSource CastIntroductionSource;
	TWeakObjectPtr<UInteractionOutlineComponent> PickupCueOutline;
	TSet<TWeakObjectPtr<AStagePhysicsActor>> HighlightedPickups;
	TArray<TWeakObjectPtr<AActor>, TInlineAllocator<5>> TaggedActors;
	TArray<TWeakObjectPtr<AActor>, TInlineAllocator<4>> CastMembers;
	TMap<TWeakObjectPtr<AActor>, FVector2D> CastIntroductionPositions;
	int32 LastScene = INDEX_NONE;
	int32 LastSceneCount = INDEX_NONE;
	int32 LastScore = 0;
	int32 LastStars = INDEX_NONE;
	int64 RecentScoreDelta = 0;
	double LastScoreAt = -10.0;
	double DeltaUntil = -1.0;
	double AudienceUntil = -1.0;
	double ChoiceDeadline = 0.0;
	int32 LastChoiceSeconds = INDEX_NONE;
	bool bRehearsalLayout = false;
};
