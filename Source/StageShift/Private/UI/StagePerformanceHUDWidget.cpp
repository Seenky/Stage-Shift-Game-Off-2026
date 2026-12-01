#include "UI/StagePerformanceHUDWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Dialogue/DialogueBubbleWidget.h"
#include "Components/Image.h"
#include "Components/Interaction/InteractionOutlineComponent.h"
#include "Components/TextBlock.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Physics/PhysicsActor.h"
#include "Stage/Cues/StageCueWorldMarker.h"

namespace
{
constexpr float FeedbackFadeTime = 0.25f;
const FName SymbolParameter(TEXT("Symbol"));
const FName ProgressParameter(TEXT("Progress"));
const FName WindowStartParameter(TEXT("WindowStart"));
const FName WindowEndParameter(TEXT("WindowEnd"));
const FName PhaseParameter(TEXT("Phase"));
const FName PreparationParameter(TEXT("Preparation"));
const FName InkParameter(TEXT("Ink"));
const FName FabricColorParameter(TEXT("FabricColor"));
const FName PreparationFabricParameter(TEXT("PreparationFabric"));
const FName LateFabricParameter(TEXT("LateFabric"));
const FName StitchColorParameter(TEXT("StitchColor"));

void SetSymbol(UImage& Image, float Symbol)
{
	if (auto* Material = Image.GetDynamicMaterial()) Material->SetScalarParameterValue(SymbolParameter, Symbol);
}

void UpdateFeedback(UWidget& Widget, double Now, double Until)
{
	Widget.SetVisibility(Now < Until ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (Now < Until) Widget.SetRenderOpacity(FMath::Min(static_cast<float>(Until - Now) / FeedbackFadeTime, 1.0f));
}
}

void UStagePerformanceTagWidget::Present(const FStagePerformanceCue& Cue, const FText* StatusOverride, const FStageCueFabricPalette* Palette)
{
	const bool bCaptionChanged = !LastCaption.EqualTo(Cue.Caption);
	if (bCaptionChanged)
	{
		LastCaption = Cue.Caption;
		if (CueCaption)
		{
			const auto CaptionVisibility = LastCaption.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
			CueCaption->SetText(LastCaption);
			CueCaption->SetVisibility(CaptionVisibility);
			if (CueCaptionFit) CueCaptionFit->SetVisibility(CaptionVisibility);
		}
	}
	const bool bTargetChanged = !LastTargetLabel.EqualTo(Cue.TargetLabel);
	if (bTargetChanged)
	{
		LastTargetLabel = Cue.TargetLabel;
		if (CueTarget)
		{
			CueTarget->SetText(LastTargetLabel);
			CueTarget->SetVisibility(LastTargetLabel.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	}
	if (LastNumber != Cue.Number)
	{
		LastNumber = Cue.Number;
		ActorNumber->SetText(Cue.Number > 0 ? FText::AsNumber(Cue.Number) : FText::GetEmpty());
		ActorNumber->SetVisibility(Cue.Number > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (NumberBadge) NumberBadge->SetVisibility(ActorNumber->GetVisibility());
	}
	const int32 Symbol = Cue.SymbolOverride.IsSet() ? static_cast<int32>(*Cue.SymbolOverride) : static_cast<int32>(Cue.Kind);
	if (CueIcon && LastSymbol != Symbol)
	{
		LastSymbol = Symbol;
		SetSymbol(*CueIcon, static_cast<float>(Symbol));
	}
	if (CueItemIcon && LastItemIcon.Get() != Cue.ItemIcon)
	{
		LastItemIcon = Cue.ItemIcon;
		CueItemIcon->SetBrushFromTexture(Cue.ItemIcon);
		CueItemIcon->SetVisibility(Cue.ItemIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (CueIcon) CueIcon->SetVisibility(Cue.ItemIcon ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	}
	StartsAt = Cue.StartsAt;
	EndsAt = Cue.EndsAt;
	PausedProgress = Cue.PausedProgress;
	if (Timing)
	{
		Timing->SetVisibility(Cue.bChoiceOption || Cue.Phase == EStageCueWindowPhase::Hidden
		    ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		if (auto* Material = Timing->GetDynamicMaterial())
		{
			Material->SetScalarParameterValue(WindowStartParameter, Cue.WindowStart);
			Material->SetScalarParameterValue(WindowEndParameter, Cue.WindowEnd);
			Material->SetScalarParameterValue(PhaseParameter, static_cast<float>(Cue.Phase));
			Material->SetScalarParameterValue(PreparationParameter, Cue.bPreparation ? 1.f : 0.f);
		}
	}
	const bool bKindChanged = LastKind != Cue.Kind;
	const bool bAppearanceChanged = bKindChanged || LastPhase != Cue.Phase || bLastPreparation != Cue.bPreparation;
	const bool bOpen = Cue.Phase == EStageCueWindowPhase::Open;
	const bool bClosed = Cue.Phase == EStageCueWindowPhase::Closed;
	if (bAppearanceChanged)
	{
		LastKind = Cue.Kind;
		LastPhase = Cue.Phase;
		bLastPreparation = Cue.bPreparation;
		const FLinearColor& ActiveInk = Palette ? Palette->ActiveInk : OpenColor;
		const FLinearColor& Ink = Cue.bPreparation ? PreparationColor : bClosed ? ClosedColor : ActiveInk;
		if (auto* Material = CueFaceFabric ? CueFaceFabric->GetDynamicMaterial() : nullptr)
		{
			if (bKindChanged && Palette)
			{
				Material->SetVectorParameterValue(FabricColorParameter, Palette->Active);
				Material->SetVectorParameterValue(PreparationFabricParameter, Palette->Upcoming);
				Material->SetVectorParameterValue(LateFabricParameter, Palette->Late);
				Material->SetVectorParameterValue(StitchColorParameter, Palette->Stitch);
			}
			else if (bKindChanged && Material->Parent)
			{
				for (FName Parameter : {FabricColorParameter, PreparationFabricParameter, LateFabricParameter, StitchColorParameter})
				{
					FLinearColor InheritedColor;
					if (Material->Parent->GetVectorParameterValue(FMaterialParameterInfo(Parameter), InheritedColor))
						Material->SetVectorParameterValue(Parameter, InheritedColor);
				}
			}
			Material->SetScalarParameterValue(PhaseParameter, static_cast<float>(Cue.Phase));
			Material->SetScalarParameterValue(PreparationParameter, Cue.bPreparation ? 1.f : 0.f);
		}
		if (auto* Material = CueIcon ? CueIcon->GetDynamicMaterial() : nullptr)
		{
			Material->SetVectorParameterValue(InkParameter, Ink);
		}
		if (CueCaption) CueCaption->SetColorAndOpacity(Ink);
		if (CueTarget) CueTarget->SetColorAndOpacity(Ink);
		if (ActionPrompt) ActionPrompt->SetColorAndOpacity(Ink);
		OnCueAppearanceChanged(Cue.bPreparation, bClosed);
	}

	const bool bOverrideChanged = LastStatusOverride.IsSet() != (StatusOverride != nullptr)
	    || (StatusOverride && !LastStatusOverride->EqualTo(*StatusOverride));
	if (ActionPrompt && (bAppearanceChanged || bCaptionChanged || bOverrideChanged || bTargetChanged))
	{
		FText Prompt;
		if (StatusOverride)
		{
			LastStatusOverride = *StatusOverride;
			Prompt = *StatusOverride;
		}
		else
		{
			LastStatusOverride.Reset();
			if (Cue.bPreparation)
				Prompt = Cue.Caption.IsEmpty() ? NSLOCTEXT("StagePerformance", "CuePrepare", "Подготовьтесь")
				    : NSLOCTEXT("StagePerformance", "CueSoon", "Скоро");
			else if (bOpen) Prompt = NSLOCTEXT("StagePerformance", "CueNow", "Сейчас");
			else if (bClosed) Prompt = NSLOCTEXT("StagePerformance", "CueLate", "Поздно");
			if (!CueTarget && !Cue.TargetLabel.IsEmpty())
				Prompt = Prompt.IsEmpty() ? Cue.TargetLabel
				    : FText::Format(NSLOCTEXT("StagePerformance", "TargetAndStatus", "{0} · {1}"), Cue.TargetLabel, Prompt);
		}
		ActionPrompt->SetText(Prompt);
		UWidget* Status = ActionStatus ? ActionStatus.Get() : ActionPrompt.Get();
		Status->SetVisibility(Prompt.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UStagePerformanceTagWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	if (!Timing || !Timing->IsVisible()) return;
	if (auto* Material = Timing->GetDynamicMaterial())
	{
		const bool bTimed = EndsAt > StartsAt;
		const double Progress = bTimed ? (GetWorld()->GetTimeSeconds() - StartsAt) / (EndsAt - StartsAt) : 0.0;
		const float DisplayProgress = PausedProgress.Get(FMath::Clamp(static_cast<float>(Progress), 0.0f, 1.0f));
		Material->SetScalarParameterValue(ProgressParameter, bTimed ? DisplayProgress : -1.0f);
	}
}

void UStagePerformanceTagWidget::PresentName(const FText& Name)
{
	if (!LastCaption.EqualTo(Name))
	{
		LastCaption = Name;
		ActorNumber->SetText(Name);
	}
}

void UStagePerformanceHUDWidget::SetCastIntroductionSource(FStageCastIntroductionSource InSource)
{
	CastIntroductionSource = MoveTemp(InSource);
}

void UStagePerformanceHUDWidget::Refresh(const FStagePerformanceSummary& Summary, TConstArrayView<FStagePerformanceCue> Cues,
    TConstArrayView<AActor*> Cast, const FStagePerformanceChoice& Choice)
{
	const bool bVisible = Summary.bVisible;
	SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bVisible)
	{
		ChoiceDeadline = 0.0;
		if (ChoiceBlock) ChoiceBlock->SetVisibility(ESlateVisibility::Collapsed);
		UpdatePickupCueOutline();
		DeltaUntil = AudienceUntil = -1.0;
		LastScoreAt = -10.0;
		return;
	}

	const int32 SceneCount = Summary.SceneCount;
	const int32 Scene = Summary.Scene;
	if (LastScene != Scene || LastSceneCount != SceneCount)
	{
		LastScene = Scene;
		LastSceneCount = SceneCount;
		SceneText->SetText(FText::Format(NSLOCTEXT("StagePerformance", "SceneIndex", "Сцена {0} / {1}"),
		    FText::AsNumber(Scene), FText::AsNumber(SceneCount)));
	}
	const int32 Score = Summary.Score;
	if (LastStars == INDEX_NONE || LastScore != Score)
	{
		LastScore = Score;
		ScoreText->SetText(FText::AsNumber(Score));
	}
	const int32 Stars = Summary.Stars;
	if (LastStars != Stars)
	{
		LastStars = Stars;
		UImage* StarImages[] = {StarOne, StarTwo, StarThree};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(StarImages); ++Index)
			SetSymbol(*StarImages[Index], static_cast<float>(Index < Stars ? EStagePerformanceSymbol::FilledStar : EStagePerformanceSymbol::EmptyStar));
	}

	TaggedActors.Reset();
	CastMembers.Reset();
	const bool bShowChoice = Choice.Deadline > GetWorld()->GetTimeSeconds() && ChoiceBlock && ChoiceFirst && ChoiceSecond && ChoiceTime && ChoiceTagClass;
	ChoiceDeadline = bShowChoice ? Choice.Deadline : 0.0;
	if (ChoiceBlock) ChoiceBlock->SetVisibility(bShowChoice ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bShowChoice) LastChoiceSeconds = INDEX_NONE;
	if (!Cues.IsEmpty() || bShowChoice)
		for (AActor* Actor : Cast)
		{
			CastMembers.AddUnique(Actor);
		}

	int32 CueCount = 0;
	TArray<AStagePhysicsActor*> PickupTargets;
	const auto PresentCue = [&](const FStagePerformanceCue& Cue, UStagePerformanceTagWidget& Tag, const FText* Status)
	{
		Tag.Present(Cue, Status, CuePalettes.Find(Cue.Kind));
		Tag.SetVisibility(ESlateVisibility::HitTestInvisible);
		for (AStagePhysicsActor* Prop : Cue.PickupTargets) PickupTargets.AddUnique(Prop);
		if ((Cue.bPreparation && !Cue.bShowPreparationTarget) || !IsValid(Cue.Actor) || TaggedActors.Contains(Cue.Actor)) return;
		if (auto* ActorTag = GetTag(*ActorLayer, ActorTagClass, TaggedActors.Num()))
		{
			ActorTag->Present(Cue);
			TaggedActors.Add(Cue.Actor);
		}
	};
	if (bShowChoice)
	{
		UPanelWidget* Containers[] = {ChoiceFirst, ChoiceSecond};
		const FText NoStatus;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Containers); ++Index)
			if (auto* Tag = GetTag(*Containers[Index], ChoiceTagClass, 0))
				PresentCue(Choice.Options[Index], *Tag, &NoStatus);
	}
	for (const FStagePerformanceCue& Cue : Cues)
		if (auto* Tag = GetTag(*CueTags, CueTagClass, CueCount))
		{
			++CueCount;
			PresentCue(Cue, *Tag, Cue.StatusLabel.IsEmpty() ? nullptr : &Cue.StatusLabel);
		}
	for (int32 Index = CueCount; Index < CueTags->GetChildrenCount(); ++Index)
		CueTags->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
	for (int32 Index = TaggedActors.Num(); Index < ActorLayer->GetChildrenCount(); ++Index)
		ActorLayer->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
	UpdatePickupCueOutline(PickupTargets);
}

void UStagePerformanceHUDWidget::RefreshRehearsal(const FStagePerformanceCue& Cue, const FStageCueView* View)
{
	SetVisibility(View ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	UpdatePickupCueOutline(Cue.PickupTargets);
	if (!View) return;

	if (!bRehearsalLayout)
	{
		bRehearsalLayout = true;
		if (UWidget* ScorePanel = GetWidgetFromName(TEXT("ScorePanel"))) ScorePanel->SetVisibility(ESlateVisibility::Collapsed);
		if (UPanelWidget* Panel = SceneText->GetParent())
			if (auto* SceneSlot = Cast<UCanvasPanelSlot>(Panel->Slot)) SceneSlot->SetSize(FVector2D(335.0, 62.0));
	}

	SceneText->SetText(View->Title);
	if (RehearsalDetails) RehearsalDetails->SetText(View->Details);
	if (RehearsalHint) RehearsalHint->SetVisibility(View->Details.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (auto* Tag = GetTag(*CueTags, CueTagClass, 0))
	{
		const FText Done = NSLOCTEXT("StagePerformance", "RehearsalDone", "Готово");
		Tag->Present(Cue, View->State == EStageCueState::Completed ? &Done : nullptr, CuePalettes.Find(Cue.Kind));
		Tag->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	TaggedActors.Reset();
	if (IsValid(Cue.Actor))
		if (auto* Tag = GetTag(*ActorLayer, ActorTagClass, 0))
		{
			Tag->Present(Cue);
			TaggedActors.Add(Cue.Actor);
		}
	if (TaggedActors.IsEmpty())
		if (UWidget* Tag = ActorLayer->GetChildAt(0)) Tag->SetVisibility(ESlateVisibility::Collapsed);
}

void UStagePerformanceHUDWidget::UpdatePickupCueOutline(TConstArrayView<AStagePhysicsActor*> Props)
{
	APawn* Pawn = Props.IsEmpty() ? nullptr : GetOwningPlayerPawn();
	auto* Outline = Pawn ? Pawn->FindComponentByClass<UInteractionOutlineComponent>() : nullptr;
	TSet<TWeakObjectPtr<AStagePhysicsActor>> NewTargets;
	if (Outline)
		for (AStagePhysicsActor* Prop : Props)
			if (IsValid(Prop)) NewTargets.Add(Prop);
	for (const auto& WeakProp : HighlightedPickups)
		if (AStagePhysicsActor* Prop = WeakProp.Get(); Prop && !NewTargets.Contains(WeakProp)) Prop->SetPickupCueHighlighted(*this, false);
	for (const auto& WeakProp : NewTargets)
		if (AStagePhysicsActor* Prop = WeakProp.Get(); Prop && !HighlightedPickups.Contains(WeakProp)) Prop->SetPickupCueHighlighted(*this, true);
	HighlightedPickups = MoveTemp(NewTargets);

	if (Outline == PickupCueOutline.Get()) return;
	if (auto* Previous = PickupCueOutline.Get()) Previous->SetPickupCueHighlight(*this, false);
	PickupCueOutline = Outline;
	if (Outline) Outline->SetPickupCueHighlight(*this, true);
}

UStagePerformanceTagWidget* UStagePerformanceHUDWidget::GetTag(UPanelWidget& Panel,
    TSubclassOf<UStagePerformanceTagWidget> TagClass, int32 Index)
{
	if (auto* Tag = Cast<UStagePerformanceTagWidget>(Panel.GetChildAt(Index))) return Tag;
	if (!TagClass) return nullptr;
	if (auto* Tag = CreateWidget<UStagePerformanceTagWidget>(GetOwningPlayer(), TagClass))
	{
		if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Panel.AddChild(Tag)))
		{
			CanvasSlot->SetAutoSize(true);
			CanvasSlot->SetAlignment(FVector2D(0.5, 0.5));
			Tag->SetVisibility(ESlateVisibility::Collapsed);
		}
		return Tag;
	}
	return nullptr;
}

void UStagePerformanceHUDWidget::HandleScoreChanged(int32 Amount)
{
	const double Now = GetWorld()->GetTimeSeconds();
	RecentScoreDelta = Now - LastScoreAt < 0.2 ? RecentScoreDelta + Amount : Amount;
	LastScoreAt = Now;
	DeltaUntil = RecentScoreDelta == 0 ? -1.0 : Now + 1.45;
	const FText Number = FText::AsNumber(FMath::Abs(RecentScoreDelta));
	const FText SignedNumber = RecentScoreDelta < 0
	    ? FText::Format(NSLOCTEXT("StagePerformance", "ScoreLost", "−{0}"), Number)
	    : FText::Format(NSLOCTEXT("StagePerformance", "ScoreGained", "+{0}"), Number);
	ScoreDelta->SetText(SignedNumber);
	ScoreDelta->SetColorAndOpacity(RecentScoreDelta > 0 ? PositiveColor : NegativeColor);
	ShowAudienceReaction(Amount > 0);
}

void UStagePerformanceHUDWidget::HandleAudienceMurmur()
{
	ShowAudienceReaction(false);
}

void UStagePerformanceHUDWidget::ShowAudienceReaction(bool bPositive)
{
	AudienceUntil = GetWorld()->GetTimeSeconds() + 1.55;
	AudienceText->SetText(bPositive ? NSLOCTEXT("StagePerformance", "AudienceApplause", "Аплодисменты")
	    : NSLOCTEXT("StagePerformance", "AudienceMurmur", "Ропот"));
	AudienceText->SetColorAndOpacity(bPositive ? PositiveColor : NegativeColor);
	SetSymbol(*AudienceIcon, static_cast<float>(bPositive ? EStagePerformanceSymbol::Applause : EStagePerformanceSymbol::Murmur));
	AudienceIcon->SetColorAndOpacity(bPositive ? PositiveColor : NegativeColor);
}

void UStagePerformanceHUDWidget::PositionActorTags(const FGeometry& Geometry)
{
	if (TaggedActors.IsEmpty() || !GetOwningPlayer()) return;
	TArray<FBox2D, TInlineAllocator<10>> Occupied;
	for (const TWeakObjectPtr<AActor>& Participant : CastMembers)
	{
		if (!Participant.IsValid()) continue;
		for (const UWidgetComponent* Widget : TInlineComponentArray<UWidgetComponent*>(Participant.Get()))
		{
			const auto* Bubble = Cast<UDialogueBubbleWidget>(Widget->GetUserWidgetObject());
			FBox2D Bounds;
			if (Bubble && Widget->IsVisible() && Widget->GetWidgetSpace() == EWidgetSpace::Screen && Bubble->GetScreenBounds(Bounds, true))
				Occupied.Emplace(Geometry.AbsoluteToLocal(Bounds.Min), Geometry.AbsoluteToLocal(Bounds.Max));
		}
	}
	const FVector2D ViewSize = Geometry.GetLocalSize();
	const FBox2D Viewport(FVector2D::ZeroVector, ViewSize);
	const FBox2D SafeArea(FVector2D(12.0, 80.0), ViewSize - FVector2D(12.0, 72.0));
	for (int32 Index = 0; Index < TaggedActors.Num(); ++Index)
	{
		UWidget* Tag = ActorLayer->GetChildAt(Index);
		auto* CanvasSlot = CastChecked<UCanvasPanelSlot>(Tag->Slot);
		const AActor* Actor = TaggedActors[Index].Get();
		FVector2D ActorPosition;
		bool bPlaced = false;
		if (IsValid(Actor) && !Actor->IsHidden())
		{
			FVector Center, Extent;
			if (const auto* Marker = Cast<AStageCueWorldMarker>(Actor))
			{
				Center = Marker->GetIndicatorLocation();
				Extent = FVector::ZeroVector;
			}
			else if (const auto* Character = Cast<ACharacter>(Actor))
			{
				const auto* Capsule = Character->GetCapsuleComponent();
				Center = Capsule->GetComponentLocation();
				Extent = FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight());
			}
			else Actor->GetActorBounds(true, Center, Extent);
			const FVector Head = Center + FVector(0, 0, Extent.Z);
			if (UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), Head, ActorPosition, true)
			    && Viewport.IsInsideOrOn(ActorPosition))
			{
				const FVector2D HalfSize = (Tag->GetDesiredSize() * 0.5).ComponentMax(FVector2D(13.0));
				const double Side = HalfSize.X + 17.0;
				const FVector2D Offsets[] = {
				    {Side, -HalfSize.Y}, {-Side, -HalfSize.Y},
				    {Side, 8.0}, {-Side, 8.0},
				    {Side, 28.0}, {-Side, 28.0},
				    {Side, 46.0}, {-Side, 46.0},
				    {0.0, -HalfSize.Y - 8.0},
				    {Side, -HalfSize.Y - 24.0}, {-Side, -HalfSize.Y - 24.0},
				    {Side + 22.0, 8.0}, {-Side - 22.0, 8.0}
				};
				const FVector2D Min = SafeArea.Min + HalfSize;
				const FVector2D Max = SafeArea.Max - HalfSize;
				if (Min.X > Max.X || Min.Y > Max.Y)
				{
					Tag->SetVisibility(ESlateVisibility::Collapsed);
					continue;
				}
				for (const FVector2D& Offset : Offsets)
				{
					const FVector2D Position = (ActorPosition + Offset).ComponentMax(Min).ComponentMin(Max);
					const double DistanceSquared = FVector2D::DistSquared(Position, ActorPosition);
					if (DistanceSquared < FMath::Square(HalfSize.GetMax() + 5.0) || DistanceSquared > FMath::Square(75.0)) continue;
					const FBox2D Bounds(Position - HalfSize, Position + HalfSize);
					if (Occupied.ContainsByPredicate([&](const FBox2D& Other) { return Other.ExpandBy(4.0).Intersect(Bounds); })) continue;
					CanvasSlot->SetPosition(Position);
					Occupied.Add(Bounds);
					bPlaced = true;
					break;
				}
			}
		}
		Tag->SetVisibility(bPlaced ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UStagePerformanceHUDWidget::PositionCastIntroductions(const FGeometry& Geometry, float DeltaSeconds)
{
	if (!CastIntroductionLayer || !GetOwningPlayer()) return;
	TArray<FStageCastIntroductionLabel> Labels;
	CastIntroductionSource.ExecuteIfBound(Labels);
	for (auto It = CastIntroductionPositions.CreateIterator(); It; ++It)
		if (!Labels.ContainsByPredicate([Actor = It.Key().Get()](const FStageCastIntroductionLabel& Label) { return Label.Actor == Actor; }))
			It.RemoveCurrent();
	const FVector2D ViewSize = Geometry.GetLocalSize();
	const FBox2D Viewport(FVector2D::ZeroVector, ViewSize);
	TArray<FBox2D, TInlineAllocator<4>> Occupied;
	const double FollowAlpha = 1.0 - FMath::Exp(-22.0 * DeltaSeconds);
	const double MaxHeightStep = 320.0 * FMath::Min(DeltaSeconds, 1.0f / 30.0f);
	int32 Visible = 0;
	for (const auto& Label : Labels)
	{
		const auto* Character = Cast<ACharacter>(Label.Actor);
		if (!IsValid(Label.Actor) || Label.Actor->IsHidden()) continue;
		const FVector Head = Character ? Character->GetActorLocation() + FVector(0., 0., Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
		    : Label.Actor->GetActorLocation();
		FVector2D Position;
		if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), Head, Position, true) || !Viewport.IsInsideOrOn(Position)) continue;
		auto* Tag = GetTag(*CastIntroductionLayer, CastIntroductionTagClass, Visible++);
		if (!Tag) continue;
		Tag->PresentName(Label.Name);
		Tag->SetVisibility(ESlateVisibility::HitTestInvisible);
		Tag->SetRenderOpacity(Label.Opacity);
		Tag->ForceLayoutPrepass();
		const FVector2D Half = Tag->GetDesiredSize() * 0.5;
		const FVector2D Min = FVector2D(14., 80.) + Half;
		const FVector2D Max = ViewSize - FVector2D(14., 48.) - Half;
		const FVector2D Preferred = (Position - FVector2D(0., Half.Y + 10.)).ComponentMax(Min).ComponentMin(Max);
		// Keep the name above its actor. Overlap changes its height without switching sides.
		const auto FindClearHeight = [&](bool bAbove)
		{
			double Y = Preferred.Y;
			for (int32 Pass = 0; Pass < Occupied.Num(); ++Pass)
			{
				for (const FBox2D& Other : Occupied)
				{
					const FVector2D Center(Preferred.X, Y);
					if (!Other.ExpandBy(8.).Intersect(FBox2D(Center - Half, Center + Half))) continue;
					Y = bAbove ? Other.Min.Y - Half.Y - 9. : Other.Max.Y + Half.Y + 9.;
				}
			}
			return Y;
		};
		const double Above = FindClearHeight(true);
		const FVector2D Candidate(Preferred.X, FMath::Clamp(Above >= Min.Y ? Above : FindClearHeight(false), Min.Y, Max.Y));
		FVector2D& Smoothed = CastIntroductionPositions.FindOrAdd(Label.Actor, Candidate);
		const FVector2D Next = FMath::Lerp(Smoothed, Candidate, FollowAlpha);
		Smoothed.X = Next.X;
		Smoothed.Y += FMath::Clamp(Next.Y - Smoothed.Y, -MaxHeightStep, MaxHeightStep);
		Smoothed = Smoothed.ComponentMax(Min).ComponentMin(Max);
		Occupied.Emplace(Smoothed - Half, Smoothed + Half);
		CastChecked<UCanvasPanelSlot>(Tag->Slot)->SetPosition(Smoothed);
	}
	for (int32 Index = Visible; Index < CastIntroductionLayer->GetChildrenCount(); ++Index)
		CastIntroductionLayer->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
}

void UStagePerformanceHUDWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	if (ChoiceDeadline > 0.0 && ChoiceTime)
	{
		const int32 Seconds = FMath::Max(0, FMath::CeilToInt(ChoiceDeadline - Now));
		if (Seconds != LastChoiceSeconds)
		{
			LastChoiceSeconds = Seconds;
			ChoiceTime->SetText(FText::Format(NSLOCTEXT("StagePerformance", "ChoiceSeconds", "{0} с"), FText::AsNumber(Seconds)));
		}
	}
	UpdateFeedback(*ScoreFeedback, Now, DeltaUntil);
	UpdateFeedback(*AudienceFeedback, Now, AudienceUntil);
	PositionActorTags(Geometry);
	PositionCastIntroductions(Geometry, DeltaSeconds);
}

void UStagePerformanceHUDWidget::NativeDestruct()
{
	UpdatePickupCueOutline();
	CastIntroductionSource.Unbind();
	Super::NativeDestruct();
}
