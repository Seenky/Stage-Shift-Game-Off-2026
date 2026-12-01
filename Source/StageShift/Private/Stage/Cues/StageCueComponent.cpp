#include "Stage/Cues/StageCueComponent.h"

#include "StagePropChoiceWindow.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Components/Dialogue/DialogueBubbleWidget.h"
#include "Components/Stage/StageMemberComponent.h"
#include "Components/WidgetComponent.h"
#include "Core/MainCameraActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Physics/PhysicsActor.h"
#include "Physics/PhysicsManipulationComponent.h"
#include "Stage/Commands/PickUpCommand.h"
#include "Stage/Core/StageManager.h"
#include "Stage/Core/StageCondition.h"
#include "Stage/Core/Data/StageDataAsset.h"
#include "Stage/Cues/StageCueWorldMarker.h"
#include "Stage/Environment/StageSoundControl.h"
#include "Stage/Environment/StageTurntableControl.h"
#include "UI/StageCueWidget.h"
#include "UI/StagePerformanceHUDWidget.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr double SignalSize = 72.0;
constexpr double SignalGap = 8.0;

TOptional<EStagePerformanceSymbol> GetMechanismSymbol(const AActor* Actor)
{
	if (const auto* Prop = Cast<AStagePhysicsActor>(Actor); Prop && Prop->IsCurtainLever())
		return EStagePerformanceSymbol::CurtainSlider;
	if (Cast<AStageTurntableControl>(Actor)) return EStagePerformanceSymbol::TurntableButton;
	return {};
}

const UPickUpCommand* FindPickupInTree(const UStageMemberCommand* Command)
{
	if (!IsValid(Command)) return nullptr;
	if (const auto* Pickup = Cast<UPickUpCommand>(Command)) return Pickup;
	for (const UStageMemberCommand* Child : Command->GetChildCommands())
		if (const auto* Pickup = FindPickupInTree(Child)) return Pickup;
	return nullptr;
}

const UPickUpCommand* FindCuePickup(const AStageManager& Stage, const FStageCueDefinition& Definition, const AActor& Actor)
{
	const FName StepId = Definition.ActivateAtStepId.IsNone() ? Definition.ShowAtStepId : Definition.ActivateAtStepId;
	if (const FStageStep* Step = Stage.FindPreparedStep(StepId))
		for (const auto& Assignment : Step->Commands)
			if (Stage.GetParticipant(Assignment.GetEffectiveRoleId()) == &Actor)
				if (const auto* Pickup = FindPickupInTree(Assignment.Command)) return Pickup;
	return nullptr;
}

FVector OffsetSignalOnScreen(const APlayerController& Player, const FVector& MarkerLocation, const FVector2D& PixelOffset,
    double Padding, TConstArrayView<FBox2D> DialogueBounds)
{
	FVector2D Original;
	if (!Player.ProjectWorldLocationToScreen(MarkerLocation, Original)) return MarkerLocation;
	FVector2D ScreenPosition = Original + PixelOffset;
	for (const FBox2D& Bounds : DialogueBounds)
	{
		if (Bounds.ExpandBy(Padding).IsInsideOrOn(ScreenPosition))
			ScreenPosition.Y = Bounds.Min.Y - Padding;
	}
	if (ScreenPosition.Equals(Original)) return MarkerLocation;

	FVector RayStart, RayDirection;
	if (!Player.DeprojectScreenPositionToWorld(ScreenPosition.X, ScreenPosition.Y, RayStart, RayDirection)) return MarkerLocation;
	FVector CameraLocation;
	FRotator CameraRotation;
	Player.GetPlayerViewPoint(CameraLocation, CameraRotation);
	const FVector CameraForward = CameraRotation.Vector();
	const double Alignment = FVector::DotProduct(RayDirection, CameraForward);
	if (Alignment <= UE_SMALL_NUMBER) return MarkerLocation;
	const double Depth = FVector::DotProduct(MarkerLocation - RayStart, CameraForward);
	return RayStart + RayDirection * (Depth / Alignment);
}

float ElapsedFractionAt(const FStageCueRuntime& Cue, double Time)
{
	return Cue.View.bHasDeadline && Cue.TimerDuration > 0.0f
	    ? FMath::Clamp(static_cast<float>((Time - (Cue.Deadline - Cue.TimerDuration)) / Cue.TimerDuration), 0.0f, 1.0f)
	    : 0.0f;
}

EStageCueWindowPhase GetPropSignalPhase(const FStageCueRuntime& Cue, const AStageManager* Stage, const AActor& Recipient,
    double Now, TOptional<TRange<double>>& ActiveWindow)
{
	if (Cue.View.State == EStageCueState::Upcoming) return EStageCueWindowPhase::Waiting;
	const auto* Member = Recipient.FindComponentByClass<UStageMemberComponent>();
	const auto* StepPickup = Stage ? FindCuePickup(*Stage, Cue.Definition, Recipient) : nullptr;
	// Each step has its own prepared command tree, including nested pickups.
	const auto* Request = Member ? Member->GetActivePropRequest(StepPickup) : nullptr;
	if (StepPickup)
	{
		if (!Request)
			return StepPickup->GetState() == EStageExecutionState::Finished
			    || (Cue.PropThrowWindow.IsSet() && Now >= Cue.PropThrowWindow->GetUpperBoundValue())
			    ? EStageCueWindowPhase::Closed : EStageCueWindowPhase::Waiting;
	}
	if (Request) ActiveWindow = Request->Window;
	const auto& Window = ActiveWindow.IsSet() ? ActiveWindow : Cue.PropThrowWindow;
	if (Window.IsSet() && (!Request || Now >= Window->GetUpperBoundValue())) return EStageCueWindowPhase::Closed;
	const auto* Manipulation = Recipient.FindComponentByClass<UPhysicsManipulationComponent>();
	if (!Manipulation) return EStageCueWindowPhase::Hidden;
	return Request && Request->IsOpenAt(Now) && Manipulation->CanReceiveStageProp()
	    ? EStageCueWindowPhase::Open : EStageCueWindowPhase::Waiting;
}

struct FOpenPropChoice
{
	AStagePhysicsActor* Props[StagePropChoice::OptionCount];
	double Deadline;
};

TOptional<FOpenPropChoice> ResolveOpenPropChoice(const AStageManager& Stage, const FStageCueDefinition& Definition,
    const UStageMemberComponent& Member, const FStagePropRequest& Request, double Now)
{
	if (Definition.PropChoices.Num() != StagePropChoice::OptionCount)
	{
		return {};
	}
	const TOptional<double> Deadline = StagePropChoice::GetOpenDeadline(Request.Window, Now);
	if (!Deadline.IsSet())
	{
		return {};
	}

	auto* First = Cast<AStagePhysicsActor>(Stage.GetTarget(Definition.PropChoices[0].TargetId));
	auto* Second = Cast<AStagePhysicsActor>(Stage.GetTarget(Definition.PropChoices[1].TargetId));
	if (!IsValid(First) || !IsValid(Second) || First == Second ||
	    !Member.FindOpenPropRequest(Now, First, true, Request.Id) || !Member.FindOpenPropRequest(Now, Second, true, Request.Id))
	{
		return {};
	}
	return FOpenPropChoice{{First, Second}, *Deadline};
}

void PresentWorldSignal(UStageCueSignalWidget& Widget, FStageCueRuntime& Cue, UTexture2D* Icon,
    const AStageManager* Stage, const AActor* Recipient, double Now, bool bShowPreparation)
{
	const bool bTimed = Cue.View.bHasDeadline && !Cue.bSoundWindowClosed;
	float Start = 0.0f;
	float End = 0.0f;
	FText Caption;
	EStageCueWindowPhase Phase = EStageCueWindowPhase::Hidden;

	if (Cue.View.State == EStageCueState::Completed)
	{
		Caption = NSLOCTEXT("StageCues", "RetainedCueComplete", "ГОТОВО");
	}
	else if (Cue.bDisplayPaused)
	{
		Phase = EStageCueWindowPhase::Waiting;
		Caption = NSLOCTEXT("StageCues", "ActorRecovering", "АКТЁР ВСТАЁТ");
	}
	else if (Cue.bActionEnded && !Cue.bSoundWindowClosed)
	{
		Phase = Cue.View.bOverdue ? EStageCueWindowPhase::Closed : EStageCueWindowPhase::Waiting;
		Caption = Cue.View.bOverdue ? NSLOCTEXT("StageCues", "CueOverdue", "ПОЗДНО") : NSLOCTEXT("StageCues", "CueWait", "ЖДИ");
	}
	else if (Cue.SoundLatestAt > 0.0)
	{
		Start = ElapsedFractionAt(Cue, Cue.SoundEarliestAt);
		End = ElapsedFractionAt(Cue, Cue.SoundLatestAt);
		if (Cue.bSoundWindowClosed || Now > Cue.SoundLatestAt)
		{
			Phase = EStageCueWindowPhase::Closed;
			Caption = NSLOCTEXT("StageCues", "SoundWindowLate", "ПОЗДНО");
		}
		else if (Now < Cue.SoundEarliestAt)
		{
			Phase = EStageCueWindowPhase::Waiting;
			Caption = bShowPreparation ? NSLOCTEXT("StagePerformance", "CuePrepare", "Подготовьтесь") : NSLOCTEXT("StageCues", "SoundWait", "ЖДИ");
		}
		else
		{
			Phase = EStageCueWindowPhase::Open;
			Caption = NSLOCTEXT("StageCues", "SoundNow", "СЕЙЧАС");
		}
		if (Now < Cue.SoundFeedbackUntil || (Cue.bSoundWindowClosed && Cue.bKeepUntilStepEnds)) Caption = Cue.SoundFeedback;
	}
	else if (Cue.View.State == EStageCueState::Upcoming
	    && (Cue.Definition.Kind == EStageCueKind::Lighting || Cue.Definition.Kind == EStageCueKind::Sound))
	{
		Phase = EStageCueWindowPhase::Waiting;
		Caption = Cue.Definition.Kind == EStageCueKind::Sound
		    ? NSLOCTEXT("StagePerformance", "CuePrepare", "Подготовьтесь")
		    : NSLOCTEXT("StageCues", "LightPrepare", "ГОТОВЬСЯ");
	}
	else if (Cue.Definition.Kind == EStageCueKind::Props && IsValid(Recipient))
	{
		TOptional<TRange<double>> ActiveWindow;
		Phase = GetPropSignalPhase(Cue, Stage, *Recipient, Now, ActiveWindow);
		if (ActiveWindow.IsSet()) Cue.PropThrowWindow = ActiveWindow;
		if (bTimed && Cue.PropThrowWindow.IsSet())
		{
			Start = ElapsedFractionAt(Cue, Cue.PropThrowWindow->GetLowerBoundValue());
			End = ElapsedFractionAt(Cue, Cue.PropThrowWindow->GetUpperBoundValue());
		}
		switch (Phase)
		{
		case EStageCueWindowPhase::Closed: Caption = NSLOCTEXT("StageCues", "PropWindowClosed", "ПОЗДНО"); break;
		case EStageCueWindowPhase::Open: Caption = NSLOCTEXT("StageCues", "PropThrow", "БРОСАЙ!"); break;
		case EStageCueWindowPhase::Waiting: Caption = NSLOCTEXT("StageCues", "PropPrepare", "ГОТОВЬСЯ"); break;
		default: break;
		}
	}

	Widget.UpdateSignal(Icon, Cue.View.TimeFraction, bTimed, FMath::Max(0.f, Cue.View.SecondsRemaining));
	Widget.SetSignalWindow(Start, End, Phase);
	Widget.SetSignalCaption(Caption);
}
}

UStageCueComponent::UStageCueComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SignalWidgetClass = TSoftClassPtr<UStageCueSignalWidget>(FSoftObjectPath(TEXT("/Game/DEV/UI/StageSignals/W_StageCueSignal.W_StageCueSignal_C")));
	static ConstructorHelpers::FObjectFinder<UTexture2D> General(TEXT("/Game/DEV/UI/StageSignals/Icons/T_Cue_General"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Props(TEXT("/Game/DEV/UI/StageSignals/Icons/T_Cue_Props"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Lighting(TEXT("/Game/DEV/UI/StageSignals/Icons/T_Cue_Lighting"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Mechanism(TEXT("/Game/DEV/UI/StageSignals/Icons/T_Cue_Mechanism"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Sound(TEXT("/Game/DEV/UI/StageSignals/Icons/T_Cue_Sound"));
	SignalIcons = {
	    {EStageCueKind::General, General.Object},
	    {EStageCueKind::Props, Props.Object},
	    {EStageCueKind::Lighting, Lighting.Object},
	    {EStageCueKind::Mechanism, Mechanism.Object},
	    {EStageCueKind::Sound, Sound.Object},
	};
}

void UStageCueComponent::BeginPlay()
{
	Super::BeginPlay();
	Manager = Cast<AStageManager>(GetOwner());
	if (AStageManager* Stage = Manager.Get())
	{
		Stage->OnStageEvent.AddUniqueDynamic(this, &ThisClass::HandleStageEvent);
		Stage->OnScoreChanged.AddUObject(this, &ThisClass::HandlePerformanceScoreChanged);
		Stage->OnOpeningOverdue.AddUniqueDynamic(this, &ThisClass::HandlePerformanceAudienceMurmur);
		Stage->OnPlayerNoticedByAudience.AddUObject(this, &ThisClass::HandlePerformanceAudienceMurmur);
	}
	GetWorld()->GetTimerManager().SetTimer(RefreshTimer, this, &ThisClass::Refresh, 0.1f, true);
}

bool UStageCueComponent::ShowCue(const FStageCueDefinition& Definition)
{
	return ShowCueInternal(Definition, nullptr);
}

bool UStageCueComponent::ShowActionCue(const FStageCueDefinition& Definition, UStageMemberComponent& Performer)
{
	return ShowCueInternal(Definition, &Performer);
}

bool UStageCueComponent::ShowCueForActor(const FStageCueDefinition& Definition, AActor* Target)
{
	return ShowCueInternal(Definition, nullptr, Target);
}

void UStageCueComponent::SetActorCueTarget(FName CueId, AActor& Actor, EStageCueMarkerType Type)
{
	if (auto* Cue = Cues.FindByPredicate([CueId](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		Cue->ActorOverride = &Actor;
		Cue->Definition.Targets = {FStageCueTarget{}};
		Cue->Definition.Targets[0].Type = Type;
		UpdatePresentation();
	}
}

void UStageCueComponent::SetCueDetails(FName CueId, const FText& Details)
{
	if (auto* Cue = Cues.FindByPredicate([CueId](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		Cue->Definition.Details = Details;
		Cue->View.Details = Details;
		UpdatePresentation();
	}
}

bool UStageCueComponent::ShowCueInternal(const FStageCueDefinition& Definition, UStageMemberComponent* Performer, AActor* Target)
{
	if (bEndingPlay || !GetWorld() || Definition.CueId.IsNone() || !FMath::IsFinite(Definition.TimeLimit) || Definition.TimeLimit < 0.0f)
		return false;
	FStageCueRuntime* Cue = Cues.FindByPredicate([&](const auto& Entry) { return Entry.View.CueId == Definition.CueId; });
	if (!Cue)
	{
		Cue = &Cues.AddDefaulted_GetRef();
		Cue->View.Number = NextNumber++;
	}
	// Repeated state events must not restart an active countdown or duplicate cards.
	else if (!Performer && Cue->View.State != EStageCueState::Completed) return true;
	Cue->Definition = Definition;
	Cue->View.CueId = Definition.CueId;
	Cue->View.Title = Definition.Title;
	Cue->View.Details = Definition.Details;
	Cue->View.Kind = Definition.Kind;
	Cue->View.State = !Definition.ActivateAtStepId.IsNone() ? EStageCueState::Upcoming : Definition.bIsProblem ? EStageCueState::Problem : EStageCueState::Active;
	Cue->View.bOverdue = false;
	Cue->ActorOverride = Target;
	Cue->Performer = Performer;
	Cue->CompletedAt = 0.0;
	Cue->PropThrowWindow.Reset();
	Cue->SoundEarliestAt = Cue->SoundLatestAt = Cue->SoundFeedbackUntil = 0.0;
	Cue->SoundFeedback = FText::GetEmpty();
	Cue->SoundPrecisionWindow.Reset();
	Cue->RatedResult = FText::GetEmpty();
	Cue->RatedPoints = 0;
	Cue->bSoundWindowClosed = false;
	Cue->bSoundSucceeded = false;
	Cue->bKeepSignalVisible = false;
	Cue->bDisplayPaused = false;
	Cue->bKeepUntilStepEnds = Performer && Cue->bKeepUntilStepEnds;
	Cue->bActionEnded = false;
	SetCueTimeRemaining(Definition.CueId, Definition.TimeLimit);
	Refresh();
	return true;
}

void UStageCueComponent::FinishActionCue(FName CueId, bool bSucceeded)
{
	auto* Cue = Cues.FindByPredicate([CueId](const FStageCueRuntime& Entry) { return Entry.View.CueId == CueId; });
	if (!Cue) return;
	UpdateRecoveryPresentation(*Cue);
	if (Cue->bSoundWindowClosed) return;
	if (bSucceeded && Cue->Definition.Kind != EStageCueKind::Sound) ResolveCue(CueId);
	else if (Cue->bKeepUntilStepEnds)
	{
		Cue->bActionEnded = true;
		UpdatePresentation();
	}
	else DismissCue(CueId);
}

void UStageCueComponent::ActivateCue(FName CueId)
{
	if (auto* Cue = Cues.FindByPredicate([&](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		if (Cue->View.State != EStageCueState::Upcoming) return;
		Cue->View.State = Cue->Definition.bIsProblem ? EStageCueState::Problem : EStageCueState::Active;
		SetCueTimeRemaining(CueId, Cue->TimerDuration);
		Refresh();
	}
}

void UStageCueComponent::SetCueTimeRemaining(FName CueId, float Seconds)
{
	if (!GetWorld() || !FMath::IsFinite(Seconds) || Seconds < 0.0f) return;
	if (auto* Cue = Cues.FindByPredicate([&](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		if (Cue->View.State == EStageCueState::Completed) return;
		Cue->TimerDuration = Seconds;
		Cue->View.bHasDeadline = Seconds > 0.0f && Cue->View.State != EStageCueState::Upcoming;
		Cue->SignalStartedAt = GetWorld()->GetTimeSeconds();
		Cue->Deadline = Cue->View.bHasDeadline ? Cue->SignalStartedAt + Seconds : 0.0;
		Cue->View.SecondsRemaining = Seconds;
		Cue->View.TimeFraction = 1.0f;
		Cue->View.bOverdue = false;
	}
}

void UStageCueComponent::ResolveCue(FName CueId)
{
	if (!GetWorld()) return;
	if (auto* Cue = Cues.FindByPredicate([&](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		if (Cue->View.State == EStageCueState::Completed) return;
		Cue->View.State = EStageCueState::Completed;
		Cue->View.bHasDeadline = false;
		Cue->CompletedAt = GetWorld()->GetTimeSeconds();
		UpdatePresentation();
	}
}

void UStageCueComponent::SetSoundWindow(FName CueId, const FStageSoundWindow& Window)
{
	if (!GetWorld()) return;
	if (auto* Cue = Cues.FindByPredicate([CueId](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		Cue->SoundEarliestAt = Window.EarliestAt;
		Cue->SoundLatestAt = Window.LatestAt;
		Cue->SoundPrecisionWindow = Window.PrecisionWindow;
		SetCueTimeRemaining(CueId, FMath::Max(0.0f, Window.ExpiresAt - Window.OpenedAt));
		if (Cue->View.bHasDeadline) Cue->Deadline = Window.ExpiresAt;
		Refresh();
	}
}

void UStageCueComponent::ReportSoundResult(FName CueId, EStageSoundResult Result, bool bWindowActive, bool bPrecise)
{
	if (!GetWorld()) return;
	auto* Cue = Cues.FindByPredicate([CueId](const auto& Entry) { return Entry.View.CueId == CueId; });
	if (!Cue) return;
	switch (Result)
	{
	case EStageSoundResult::Early: Cue->SoundFeedback = NSLOCTEXT("StageCues", "SoundEarly", "РАНО"); break;
	case EStageSoundResult::OnTime: Cue->SoundFeedback = NSLOCTEXT("StageCues", "SoundPerfect", "ВОВРЕМЯ"); break;
	case EStageSoundResult::Late: Cue->SoundFeedback = NSLOCTEXT("StageCues", "SoundLate", "ПОЗДНО"); break;
	case EStageSoundResult::Missed: Cue->SoundFeedback = NSLOCTEXT("StageCues", "SoundMissed", "ПРОПУЩЕНО"); break;
	case EStageSoundResult::WrongSound: Cue->SoundFeedback = NSLOCTEXT("StageCues", "SoundWrong", "ДРУГОЙ ЗВУК"); break;
	default: return;
	}
	Cue->bSoundWindowClosed = !bWindowActive;
	Cue->bSoundSucceeded = Result == EStageSoundResult::OnTime;
	Cue->SoundFeedbackUntil = GetWorld()->GetTimeSeconds() + (bWindowActive ? 0.6 : 0.9);
	if (Cue->bSoundSucceeded && Cue->SoundPrecisionWindow.IsSet())
	{
		ReportRatedCueResult(CueId, true, bPrecise, 0);
		return;
	}
	UpdatePresentation();
}

void UStageCueComponent::ReportRatedCueResult(FName CueId, bool bSucceeded, bool bPrecise, int32 Points)
{
	if (auto* Cue = Cues.FindByPredicate([CueId](const FStageCueRuntime& Entry) { return Entry.View.CueId == CueId; }))
	{
		if (bSucceeded && !Cue->Definition.PropChoices.IsEmpty())
		{
			DismissCue(CueId);
			return;
		}
		Cue->RatedResult = !bSucceeded ? NSLOCTEXT("StageCues", "DeliveryMissed", "Пропуск")
		    : bPrecise ? NSLOCTEXT("StageCues", "DeliveryPrecise", "Точно") : NSLOCTEXT("StageCues", "DeliveryOnTime", "В срок");
		Cue->RatedPoints = Points;
		Cue->View.State = EStageCueState::Completed;
		Cue->View.bHasDeadline = false;
		Cue->CompletedAt = GetWorld()->GetTimeSeconds();
		UpdatePresentation();
	}
}

void UStageCueComponent::ReportProblem(FName CueId, const FText& Details)
{
	if (auto* Cue = Cues.FindByPredicate([&](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		if (Cue->View.State == EStageCueState::Completed) return;
		if (Cue->View.State != EStageCueState::Problem && GetWorld()) Cue->SignalStartedAt = GetWorld()->GetTimeSeconds();
		Cue->View.State = EStageCueState::Problem;
		if (!Details.IsEmpty()) Cue->View.Details = Details;
		UpdatePresentation();
	}
}

void UStageCueComponent::DismissCue(FName CueId)
{
	Cues.RemoveAll([&](const auto& Entry) { return Entry.View.CueId == CueId; });
	UpdatePresentation();
}

void UStageCueComponent::DismissLightingPreparation(FName RoleId)
{
	if (Cues.RemoveAll([RoleId](const FStageCueRuntime& Cue)
	{
		return Cue.Definition.Kind == EStageCueKind::Lighting && !Cue.Definition.ActivateAtStepId.IsNone()
		    && Cue.Definition.SubjectRoleId == RoleId;
	}) > 0) UpdatePresentation();
}

void UStageCueComponent::ShowActorProblem(FName CueId, const FText& Title, const FText& Details, AActor* Actor, float TimeLimit)
{
	if (!IsValid(Actor) || Actor->GetWorld() != GetWorld()) return;
	FStageCueDefinition Definition;
	Definition.CueId = CueId;
	Definition.Title = Title;
	Definition.Details = Details;
	Definition.bIsProblem = true;
	Definition.TimeLimit = TimeLimit;
	FStageCueTarget Target;
	Target.Type = EStageCueMarkerType::Event;
	Definition.Targets.Add(Target);
	if (ShowCue(Definition))
	{
		if (auto* Cue = Cues.FindByPredicate([&](const auto& Entry) { return Entry.View.CueId == CueId; })) Cue->ActorOverride = Actor;
		UpdatePresentation();
	}
}

void UStageCueComponent::ShowActorSignal(FName CueId, EStageCueKind Kind, AActor* Actor, const FText& Title, const FText& TargetLabel)
{
	if (!IsValid(Actor)) return;
	FStageCueDefinition Definition;
	Definition.CueId = CueId;
	Definition.Kind = Kind;
	Definition.Title = Title;
	Definition.TargetLabel = TargetLabel;
	Definition.Targets.AddDefaulted_GetRef().Type = EStageCueMarkerType::Event;
	if (!ShowCue(Definition)) return;
	if (auto* Cue = Cues.FindByPredicate([CueId](const auto& Entry) { return Entry.View.CueId == CueId; }))
	{
		Cue->ActorOverride = Actor;
		Cue->bKeepSignalVisible = true;
	}
	UpdatePresentation();
}

void UStageCueComponent::StartStage(UStageDataAsset* Data)
{
	ResetCues();
	DefinitionSource = Data;
}

void UStageCueComponent::NotifyStepStarted(FName StepId)
{
	if (!DefinitionSource || !GetWorld()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	Cues.RemoveAll([&](const FStageCueRuntime& Cue)
	{
		if (Cue.View.State == EStageCueState::Upcoming)
		{
			TSet<FName> StepsToActivation;
			return StepId.IsNone() || !DefinitionSource->GetStepRange(StepId, Cue.Definition.ActivateAtStepId, StepsToActivation);
		}
		return Cue.bKeepUntilStepEnds && (StepId.IsNone() || Cue.Performer.IsValid() || Cue.View.State == EStageCueState::Completed
		    || (Cue.View.bHasDeadline && Now >= Cue.Deadline) || Cue.Definition.HideAtStepId.IsNone());
	});
	for (FStageCueRuntime& Cue : Cues)
	{
		Cue.bKeepUntilStepEnds = false;
		Cue.bDisplayPaused = false;
	}
	if (StepId.IsNone())
	{
		UpdatePresentation();
		return;
	}
	const FStageSpotlightPreparation& Preparation = DefinitionSource->SpotlightPreparation;
	const bool bUsingPreparedSpotlight = StepId == Preparation.UseStepId && Manager.IsValid() && Manager->HasPreparedSpotlight();
	for (const FStageCueDefinition& Definition : DefinitionSource->PlayerCues)
	{
		const bool bReplacedByPreparedSpotlight = bUsingPreparedSpotlight && Definition.CueId == Preparation.PreviewCueId;
		if (Definition.HideAtStepId == StepId && (bReplacedByPreparedSpotlight || !Cues.ContainsByPredicate([&Definition](const FStageCueRuntime& Cue)
		    { return Cue.View.CueId == Definition.CueId && !Cue.RatedResult.IsEmpty(); })))
			DismissCue(Definition.CueId);
		if (Definition.ShowAtStepId == StepId) ShowCue(Definition);
		if (Definition.ActivateAtStepId == StepId) ActivateCue(Definition.CueId);
	}
	UpdatePresentation();
}

void UStageCueComponent::HandleStageEvent(FStageEvent Event)
{
	if (!DefinitionSource || !Manager.IsValid()) return;
	for (const FStageCueDefinition& Definition : DefinitionSource->PlayerCues)
	{
		if (Definition.TriggerEvent.IsValid() && Event.EventTag.MatchesTag(Definition.TriggerEvent)
		    && (Definition.SubjectRoleId.IsNone() || Manager->GetParticipant(Definition.SubjectRoleId) == Event.SubjectActor)) ShowCue(Definition);
	}
}

void UStageCueComponent::Refresh()
{
	if (bEndingPlay || !GetWorld()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	for (FStageCueRuntime& Cue : Cues) UpdateRecoveryPresentation(Cue);
	Cues.RemoveAll([&](const auto& Cue) {
		return !Cue.bKeepUntilStepEnds && ((Cue.bSoundWindowClosed && Now >= Cue.SoundFeedbackUntil)
		    || (Cue.View.State == EStageCueState::Completed && Now - Cue.CompletedAt >= CompletedDisplayTime));
	});
	for (auto& Cue : Cues)
	{
		if (Cue.View.State == EStageCueState::Completed) continue;
		if (Manager.IsValid() && Cue.Definition.CompletionCondition && Cue.Definition.CompletionCondition->Evaluate(Manager.Get()))
		{
			Cue.View.State = EStageCueState::Completed;
			Cue.View.bHasDeadline = false;
			Cue.CompletedAt = Now;
			continue;
		}
		// Freeze the displayed sample. The original deadline still controls the cue's timing.
		if (!Cue.View.bHasDeadline || Cue.bDisplayPaused) continue;
		Cue.View.SecondsRemaining = static_cast<float>(Cue.Deadline - Now);
		Cue.View.TimeFraction = FMath::Clamp(Cue.View.SecondsRemaining / Cue.TimerDuration, 0.0f, 1.0f);
		if (Cue.View.SecondsRemaining <= 0.0f && !Cue.View.bOverdue)
		{
			Cue.View.bOverdue = true;
			Cue.View.State = EStageCueState::Problem;
			if (!Cue.Definition.OverdueDetails.IsEmpty()) Cue.View.Details = Cue.Definition.OverdueDetails;
		}
	}
	UpdatePresentation();
}

void UStageCueComponent::UpdateRecoveryPresentation(FStageCueRuntime& Cue) const
{
	Cue.bDisplayPaused = false;
	if (!Manager.IsValid() || Manager->GetState() != EStageState::Running || !Cue.View.bHasDeadline || Cue.bSoundWindowClosed ||
	    (!Cue.bKeepUntilStepEnds && Cue.View.SecondsRemaining <= 0.f)) return;

	const auto IsRecovering = [](const UStageMemberComponent* Member) { return IsValid(Member) && Member->IsPhysicallyBlocked(); };
	bool bRecovering = IsRecovering(Cue.Performer.Get());
	if (!bRecovering && (Cue.Definition.Kind != EStageCueKind::Sound || !Cue.Performer.IsValid()))
	{
		const auto* Marker = Cue.Definition.Targets.FindByPredicate([](const FStageCueTarget& Target) { return Target.Type == EStageCueMarkerType::Recipient; });
		const FName RoleId = Marker ? Marker->BindingId : Cue.Definition.SubjectRoleId;
		const AActor* Actor = Manager->GetParticipant(RoleId);
		bRecovering = IsValid(Actor) && IsRecovering(Actor->FindComponentByClass<UStageMemberComponent>());
	}
	Cue.bDisplayPaused = bRecovering;
	Cue.bKeepUntilStepEnds |= bRecovering;
}

TArray<int32> UStageCueComponent::GetVisibleIndices(bool bSignalsOnly, bool bDeduplicateKinds) const
{
	TArray<int32> Indices;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const bool bShowPreparation = !DefinitionSource || DefinitionSource->bShowPreparationCues;
	for (int32 Index = 0; Index < Cues.Num(); ++Index)
	{
		const auto& Cue = Cues[Index];
		const auto& View = Cue.View;
		const auto* RecipientMarker = Cue.Definition.Kind == EStageCueKind::Props
		    ? Cue.Definition.Targets.FindByPredicate([](const FStageCueTarget& Target) { return Target.Type == EStageCueMarkerType::Recipient; })
		    : nullptr;
		const bool bPreparing = View.State == EStageCueState::Upcoming
		    && (!bDeduplicateKinds || RecipientMarker || Cue.Definition.Kind == EStageCueKind::Lighting || Cue.Definition.Kind == EStageCueKind::Sound);
		if (!bShowPreparation && !Cue.bKeepUntilStepEnds)
		{
			if (bPreparing) continue;
			if (RecipientMarker && Manager.IsValid())
				if (const auto* Recipient = Manager->GetParticipant(RecipientMarker->BindingId); IsValid(Recipient))
				{
					TOptional<TRange<double>> ActiveWindow;
					if (GetPropSignalPhase(Cue, Manager.Get(), *Recipient, Now, ActiveWindow) == EStageCueWindowPhase::Waiting) continue;
				}
		}
		if (bSignalsOnly && !Cue.bKeepUntilStepEnds && !bPreparing)
		{
			const bool bShowRatedResult = !bDeduplicateKinds && !Cue.RatedResult.IsEmpty() && Now - Cue.CompletedAt < CompletedDisplayTime;
			if (!bShowRatedResult)
			{
				if (View.State != EStageCueState::Active && View.State != EStageCueState::Problem) continue;
				const bool bShowExpired = !bDeduplicateKinds && View.bOverdue && Now < Cue.Deadline + 0.65;
				if (!Cue.bKeepSignalVisible && !bShowExpired && Now >= Cue.SoundFeedbackUntil
				    && (View.bHasDeadline ? Now >= Cue.Deadline : Now - Cue.SignalStartedAt >= UntimedSignalDuration)) continue;
			}
		}
		Indices.Add(Index);
	}
	const auto Priority = [](EStageCueState State) { return State == EStageCueState::Problem ? 3 : State == EStageCueState::Active ? 2 : State == EStageCueState::Upcoming ? 1 : 0; };
	Indices.Sort([&](int32 A, int32 B)
	{
		const auto& LeftCue = Cues[A];
		const auto& RightCue = Cues[B];
		const auto IsRetainedResult = [](const FStageCueRuntime& Cue)
		{
			return Cue.bKeepUntilStepEnds && (Cue.bActionEnded || Cue.bSoundWindowClosed || Cue.View.State == EStageCueState::Completed);
		};
		const bool bLeftEnded = IsRetainedResult(LeftCue);
		const bool bRightEnded = IsRetainedResult(RightCue);
		if (LeftCue.bDisplayPaused != RightCue.bDisplayPaused) return LeftCue.bDisplayPaused;
		if (bLeftEnded != bRightEnded) return !bLeftEnded;
		const auto& Left = LeftCue.View;
		const auto& Right = RightCue.View;
		if (Priority(Left.State) != Priority(Right.State)) return Priority(Left.State) > Priority(Right.State);
		if (Left.bHasDeadline != Right.bHasDeadline) return Left.bHasDeadline;
		if (Left.bHasDeadline && Left.SecondsRemaining != Right.SecondsRemaining) return Left.SecondsRemaining < Right.SecondsRemaining;
		return Left.Number < Right.Number;
	});
	if (bSignalsOnly && bDeduplicateKinds)
	{
		TSet<EStageCueKind> Seen;
		Indices.RemoveAll([&](int32 Index)
		{
			bool bAlreadySeen = false;
			Seen.Add(Cues[Index].Definition.Kind, &bAlreadySeen);
			return bAlreadySeen;
		});
	}
	if (bDeduplicateKinds) Indices.SetNum(FMath::Min(Indices.Num(), FMath::Clamp(MaxCards, 1, 5)));
	return Indices;
}

TArray<FStageCueView> UStageCueComponent::GetVisibleCues() const
{
	TArray<FStageCueView> Result;
	for (int32 Index : GetVisibleIndices()) Result.Add(Cues[Index].View);
	return Result;
}

AActor* UStageCueComponent::ResolveTarget(const FStageCueTarget& Target, const FStageCueRuntime& Cue) const
{
	AActor* Actor = Cue.ActorOverride.Get();
	if (!Actor && Manager.IsValid())
	{
		Actor = Manager->GetTarget(Target.BindingId);
		if (!Actor) Actor = Manager->GetParticipant(Target.BindingId);
	}
	return IsValid(Actor) && !Actor->IsActorBeingDestroyed() && Actor->GetWorld() == GetWorld() ? Actor : nullptr;
}

void UStageCueComponent::UpdatePresentation()
{
	if (bEndingPlay || !GetWorld() || GetNetMode() == NM_DedicatedServer) return;
	if (PerformanceHUDClass && Manager.IsValid())
	{
		UpdatePerformanceHUD(*Manager.Get());
		OnCuesChanged.Broadcast();
		return;
	}
	if (bUseWorldSignals)
	{
		UpdateWorldSignals();
		OnCuesChanged.Broadcast();
		return;
	}
	if (!WorldSignals.IsEmpty()) ClearWorldSignals();
	TSet<FString> Desired;
	TSet<AActor*> Highlighted;
	struct FDesiredMarker
	{
		FString Key;
		AActor* Actor;
		const FStageCueTarget* Target;
		const FStageCueView* View;
	};
	TArray<FDesiredMarker> DesiredMarkers;
	for (int32 Index : GetVisibleIndices())
	{
		const auto& Cue = Cues[Index];
		if (Cue.View.State == EStageCueState::Completed) continue;
		for (int32 TargetIndex = 0; TargetIndex < Cue.Definition.Targets.Num() && TargetIndex < 3; ++TargetIndex)
		{
			const auto& Target = Cue.Definition.Targets[TargetIndex];
			AActor* Actor = ResolveTarget(Target, Cue);
			if (!Actor || Highlighted.Contains(Actor) || !MarkerClass) continue;
			Highlighted.Add(Actor);
			const FString Key = Cue.View.CueId.ToString() + TEXT("/") + FString::FromInt(TargetIndex);
			Desired.Add(Key);
			DesiredMarkers.Add({Key, Actor, &Target, &Cue.View});
		}
	}
	for (auto It = Markers.CreateIterator(); It; ++It)
	{
		if (!Desired.Contains(It.Key()) || !IsValid(It.Value()))
		{
			if (IsValid(It.Value())) It.Value()->Destroy();
			It.RemoveCurrent();
		}
	}
	// Release old overlays before another cue takes over the same mesh.
	for (const FDesiredMarker& DesiredMarker : DesiredMarkers)
	{
		auto& Marker = Markers.FindOrAdd(DesiredMarker.Key);
		if (!IsValid(Marker))
		{
			FActorSpawnParameters Params;
			Params.Owner = GetOwner();
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Marker = GetWorld()->SpawnActor<AStageCueWorldMarker>(MarkerClass, FTransform::Identity, Params);
		}
		if (Marker) Marker->Configure(DesiredMarker.Actor, *DesiredMarker.Target, *DesiredMarker.View);
	}
	if (PerformanceHUDClass) UpdateRehearsalHUD();
	OnCuesChanged.Broadcast();
}

void UStageCueComponent::UpdatePerformanceHUD(AStageManager& Stage)
{
	const UStageDataAsset* ActiveStage = Stage.GetActiveStage();
	TArray<FName> CastOrder;
	if (const UStageProductionDataAsset* Production = Stage.GetActiveProduction())
	{
		for (const FStageProductionScene& Scene : Production->Scenes)
			if (Scene.Scenario)
				for (FName Role : Scene.Scenario->GetRoleOptions()) CastOrder.AddUnique(Role);
	}
	else if (ActiveStage) CastOrder = ActiveStage->GetRoleOptions();

	struct FPreparationCue
	{
		FStagePerformanceCue Tag;
		int32 StepsUntilActivation;
	};
	TArray<FStagePerformanceCue, TInlineAllocator<6>> Tags;
	TArray<FPreparationCue, TInlineAllocator<3>> Preparations;
	FStagePerformanceChoice Choice;
	const int32 CurrentStep = Stage.GetCurrentStepIndex();
	const bool bShowPreparation = ActiveStage && ActiveStage->bShowPreparationCues;
	const bool bCanPreview = Stage.GetState() == EStageState::Running && bShowPreparation;
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 Limit = FMath::Clamp(MaxCards, 1, 5);
	const auto HasActiveCard = [&Tags](const FStagePerformanceCue& Cue)
	{
		return Tags.ContainsByPredicate([&Cue](const FStagePerformanceCue& Tag) { return Tag.Kind == Cue.Kind && Tag.Number == Cue.Number; });
	};
	for (int32 Index : GetVisibleIndices(true, false))
	{
		auto& Cue = Cues[Index];
		const EStageCueKind Kind = Cue.Definition.Kind;
		const bool bSoundCompleted = Cue.RatedResult.IsEmpty() && Cue.bSoundWindowClosed && Cue.bSoundSucceeded;
		if (bSoundCompleted && !Cue.bKeepUntilStepEnds) continue;

		const auto* Recipient = Cue.Definition.Targets.FindByPredicate([](const FStageCueTarget& Target)
		    { return Target.Type == EStageCueMarkerType::Recipient; });
		AActor* Actor = Recipient ? Stage.GetParticipant(Recipient->BindingId) : nullptr;
		if (!Actor && !Cue.Definition.SubjectRoleId.IsNone()) Actor = Stage.GetParticipant(Cue.Definition.SubjectRoleId);
		AStageSoundControl* SoundConsole = nullptr;
		if (!Actor && Kind == EStageCueKind::Sound)
		{
			for (const FStageCueTarget& Target : Cue.Definition.Targets)
			{
				if (Target.Type != EStageCueMarkerType::Object) continue;
				SoundConsole = Cast<AStageSoundControl>(ResolveTarget(Target, Cue));
				if (SoundConsole) break;
			}
			Actor = SoundConsole;
		}
		if (!Actor)
			if (const UStageMemberComponent* Performer = Cue.Performer.Get()) Actor = Performer->GetOwner();
		if (!Actor) Actor = Cue.ActorOverride.Get();

		int32 Number = 0;
		if (IsValid(Actor))
		{
			const int32 CastIndex = CastOrder.IndexOfByPredicate([&](FName Role) { return Stage.GetParticipant(Role) == Actor; });
			if (CastIndex != INDEX_NONE) Number = CastIndex + 1;
		}
		EStageCueWindowPhase Phase = Cue.View.State == EStageCueState::Upcoming ? EStageCueWindowPhase::Waiting : EStageCueWindowPhase::Open;
		if (Cue.View.State == EStageCueState::Problem)
			Phase = Kind == EStageCueKind::General && !Cue.View.bHasDeadline ? EStageCueWindowPhase::Hidden : EStageCueWindowPhase::Closed;
		float WindowStart = 0.0f;
		float WindowEnd = 0.0f;
		TOptional<TRange<double>> ActivePropWindow;
		if (Cue.bSoundWindowClosed || (Cue.SoundLatestAt > 0.0 && Now > Cue.SoundLatestAt))
			Phase = EStageCueWindowPhase::Closed;
		if (Cue.SoundLatestAt > 0.0)
		{
			WindowStart = ElapsedFractionAt(Cue, Cue.SoundEarliestAt);
			WindowEnd = ElapsedFractionAt(Cue, Cue.SoundLatestAt);
			if (Cue.SoundPrecisionWindow.IsSet())
			{
				WindowStart = ElapsedFractionAt(Cue, Cue.SoundPrecisionWindow->GetLowerBoundValue());
				WindowEnd = ElapsedFractionAt(Cue, Cue.SoundPrecisionWindow->GetUpperBoundValue());
			}
			if (Phase != EStageCueWindowPhase::Closed && Now < Cue.SoundEarliestAt) Phase = EStageCueWindowPhase::Waiting;
		}
		else if (Kind == EStageCueKind::Props && IsValid(Actor))
		{
			const EStageCueWindowPhase PropPhase = GetPropSignalPhase(Cue, &Stage, *Actor, Now, ActivePropWindow);
			if (ActivePropWindow.IsSet()) Cue.PropThrowWindow = ActivePropWindow;
			if (Phase != EStageCueWindowPhase::Closed) Phase = PropPhase;
			if (Cue.PropThrowWindow.IsSet())
			{
				WindowStart = ElapsedFractionAt(Cue, Cue.PropThrowWindow->GetLowerBoundValue());
				WindowEnd = ElapsedFractionAt(Cue, Cue.PropThrowWindow->GetUpperBoundValue());
			}
		}
		else if (Kind == EStageCueKind::Props && Recipient && Phase != EStageCueWindowPhase::Closed)
			Phase = EStageCueWindowPhase::Hidden;
		if (Cue.View.State == EStageCueState::Completed || bSoundCompleted || Cue.bDisplayPaused)
			Phase = EStageCueWindowPhase::Waiting;
		else if (Cue.bActionEnded && !Cue.bSoundWindowClosed)
			Phase = Cue.View.bOverdue || (Cue.View.bHasDeadline && Now >= Cue.Deadline) ? EStageCueWindowPhase::Closed : EStageCueWindowPhase::Waiting;
		const double EndsAt = Cue.View.bHasDeadline ? Cue.Deadline : 0.0;
		const double StartsAt = Cue.View.bHasDeadline ? Cue.Deadline - Cue.TimerDuration : 0.0;
		const TOptional<float> PausedProgress = Cue.bDisplayPaused ? TOptional<float>(1.0f - Cue.View.TimeFraction) : TOptional<float>();
		const bool bUpcoming = Cue.View.State == EStageCueState::Upcoming;
		const bool bWaitingForSound = bShowPreparation && Kind == EStageCueKind::Sound && Phase == EStageCueWindowPhase::Waiting
		    && Now < Cue.SoundEarliestAt && !Cue.bDisplayPaused && !Cue.bActionEnded;
		FStagePerformanceCue Tag{Kind, Number > 0 ? Actor : nullptr, Number, Phase, StartsAt, EndsAt, WindowStart, WindowEnd, PausedProgress, bUpcoming || bWaitingForSound};
		Tag.Caption = Cue.View.Title;
		Tag.TargetLabel = Cue.Definition.TargetLabel;
		if (SoundConsole && Tag.TargetLabel.IsEmpty())
			Tag.TargetLabel = NSLOCTEXT("StageCues", "SoundConsoleTarget", "Пульт звука");
		if (Kind == EStageCueKind::Sound && Cue.SoundPrecisionWindow.IsSet() && Phase == EStageCueWindowPhase::Open)
			Tag.StatusLabel = Cue.SoundPrecisionWindow->Contains(Now) ? NSLOCTEXT("StageCues", "DeliveryPrecise", "Точно")
			    : NSLOCTEXT("StageCues", "DeliveryOnTime", "В срок");
		if (Kind == EStageCueKind::Props) Tag.ItemIcon = Cue.Definition.Icon.Get();
		if (Kind == EStageCueKind::Mechanism) Tag.SymbolOverride = GetMechanismSymbol(Actor);
		if (!Cue.RatedResult.IsEmpty())
		{
			Tag.Actor = nullptr;
			Tag.Number = 0;
			Tag.Phase = EStageCueWindowPhase::Hidden;
			Tag.StatusLabel = Cue.RatedResult;
			Tag.TargetLabel = Cue.RatedPoints > 0
			    ? FText::Format(NSLOCTEXT("StageCues", "DeliveryPoints", "+{0} очков"), FText::AsNumber(Cue.RatedPoints)) : FText::GetEmpty();
		}
		else if (Kind == EStageCueKind::Props && IsValid(Actor))
		{
			const auto* Member = Actor->FindComponentByClass<UStageMemberComponent>();
			const auto* Pickup = FindCuePickup(Stage, Cue.Definition, *Actor);
			const auto* Request = !bUpcoming && Member && Pickup ? Member->GetActivePropRequest(Pickup) : nullptr;
			if (Choice.Deadline == 0.0 && Limit >= StagePropChoice::OptionCount && Request && Phase == EStageCueWindowPhase::Open)
			{
				if (const auto OpenChoice = ResolveOpenPropChoice(Stage, Cue.Definition, *Member, *Request, Now))
				{
					Choice.Deadline = OpenChoice->Deadline;
					for (int32 OptionIndex = 0; OptionIndex < StagePropChoice::OptionCount; ++OptionIndex)
					{
						const auto& Option = Cue.Definition.PropChoices[OptionIndex];
						auto& Card = Choice.Options[OptionIndex];
						Card = Tag;
						Card.Phase = EStageCueWindowPhase::Open;
						Card.bChoiceOption = true;
						Card.Caption = Option.Title.IsEmpty() ? Tag.Caption : Option.Title;
						Card.ItemIcon = Option.Title.IsEmpty() ? Tag.ItemIcon : Option.Icon.Get();
						Card.PickupTargets.Add(OpenChoice->Props[OptionIndex]);
					}
					continue;
				}
			}
			if (bUpcoming || Phase == EStageCueWindowPhase::Open || PausedProgress.IsSet()
			    || (Phase == EStageCueWindowPhase::Waiting && Request))
			{
				if (Request)
				{
					for (const auto& Candidate : Request->Candidates)
						if (auto* Prop = Cast<AStagePhysicsActor>(Candidate.Get())) Tag.PickupTargets.AddUnique(Prop);
				}
				else if (Pickup)
				{
					for (FName Id : Pickup->GetPickupTargets())
						if (auto* Prop = Cast<AStagePhysicsActor>(Stage.GetTarget(Id)); IsValid(Prop)) Tag.PickupTargets.AddUnique(Prop);
				}
				if (Phase == EStageCueWindowPhase::Open && Request && Pickup->GetRatedCueId() == Cue.Definition.CueId)
					if (const TOptional<double> PrecisionEndsAt = Pickup->GetPrecisionEndsAt(); PrecisionEndsAt.IsSet())
					{
						const auto& Window = Request->Window;
						const bool bPrecisionWindow = Now < *PrecisionEndsAt;
						Tag.StartsAt = bPrecisionWindow ? Window->GetLowerBoundValue() : *PrecisionEndsAt;
						Tag.EndsAt = bPrecisionWindow ? *PrecisionEndsAt : Window->GetUpperBoundValue();
						Tag.WindowStart = 0.f;
						Tag.WindowEnd = 1.f;
						const FText Seconds = FText::AsNumber(FMath::CeilToInt(Tag.EndsAt - Now));
						Tag.StatusLabel = FText::Format(bPrecisionWindow ? NSLOCTEXT("StageCues", "DeliveryPrecisionTimer", "Точно {0} с")
						    : NSLOCTEXT("StageCues", "DeliveryRegularTimer", "В срок {0} с"), Seconds);
						const int64 Points = static_cast<int64>(Pickup->ScoreValue) + (bPrecisionWindow ? Pickup->GetPrecisionBonus() : 0);
						Tag.TargetLabel = FText::Format(NSLOCTEXT("StageCues", "DeliveryTargetPoints", "{0} · +{1}"), Tag.TargetLabel, FText::AsNumber(Points));
					}
			}
		}
		if (!bUpcoming && bWaitingForSound)
		{
			Preparations.Add({Tag, 0});
			continue;
		}
		const auto* Preparation = ActiveStage ? &ActiveStage->SpotlightPreparation : nullptr;
		if (Preparation && Preparation->bReplacesProp && bUpcoming && Cue.Definition.CueId == Preparation->PreviewCueId &&
		    Stage.IsSpotlightPreparationOpen())
		{
			const bool bLightReady = Stage.HasPreparedSpotlight();
			FStagePerformanceCue Light;
			Light.Kind = EStageCueKind::Lighting;
			Light.Caption = NSLOCTEXT("StageCues", "PreparedLightTitle", "Свет");
			Light.TargetLabel = bLightReady ? Preparation->FocusLabel : Preparation->AlternativeLabel;
			Light.Phase = bLightReady ? EStageCueWindowPhase::Waiting : EStageCueWindowPhase::Open;
			if (bLightReady) Light.StatusLabel = NSLOCTEXT("StageCues", "PreparedLightReady", "Готов");
			else if (AActor* Target = Stage.GetParticipant(Preparation->FocusRoleId); IsValid(Target))
			{
				Light.Actor = Target;
				const int32 CastIndex = CastOrder.IndexOfByKey(Preparation->FocusRoleId);
				Light.Number = CastIndex == INDEX_NONE ? 0 : CastIndex + 1;
			}
			if (Tags.Num() < Limit && !HasActiveCard(Light)) Tags.Add(MoveTemp(Light));
			if (bLightReady) continue;
		}
		if (bUpcoming && Preparation && Preparation->bReplacesProp && Cue.Definition.CueId == Preparation->PreviewCueId &&
		    ActiveStage->Steps.IsValidIndex(CurrentStep) && ActiveStage->Steps[CurrentStep].StepId == Preparation->UseStepId &&
		    !Stage.IsSpotlightPreparationOpen())
			continue;
		if (!Cue.Definition.PropChoices.IsEmpty() && (bUpcoming || Phase == EStageCueWindowPhase::Waiting) && Cue.RatedResult.IsEmpty())
			continue;
		if (!bUpcoming)
		{
			if (Tags.Num() < Limit && !HasActiveCard(Tag)) Tags.Add(MoveTemp(Tag));
			continue;
		}
		if (!bCanPreview || !ActiveStage->Steps.IsValidIndex(CurrentStep)) continue;
		TSet<FName> StepsToActivation;
		if (ActiveStage->GetStepRange(ActiveStage->Steps[CurrentStep].StepId, Cue.Definition.ActivateAtStepId, StepsToActivation))
			Preparations.Add({MoveTemp(Tag), StepsToActivation.Num()});
	}
	const FPreparationCue* Next = nullptr;
	for (const FPreparationCue& Preparation : Preparations)
		if (!Next || Preparation.StepsUntilActivation < Next->StepsUntilActivation) Next = &Preparation;
	if (Next && Tags.Num() < Limit && Choice.Deadline == 0.0) Tags.Add(Next->Tag);
	if (Stage.IsWaitingForCurtainToOpen() || Stage.IsIntroducingCast())
		if (const UStageDataAsset* Scenario = Stage.GetCurrentScenario(); Scenario && Scenario->bShowPreparationCues)
			if (const auto* Cue = Scenario->PlayerCues.FindByPredicate([](const FStageCueDefinition& Definition)
			    { return Definition.bPreviewBeforeCurtain && Definition.PropChoices.IsEmpty(); }))
			{
				FStagePerformanceCue& Preview = Tags.AddDefaulted_GetRef();
				Preview.Kind = Cue->Kind;
				Preview.Phase = EStageCueWindowPhase::Waiting;
				Preview.bPreparation = true;
				Preview.Caption = Cue->Title;
				Preview.TargetLabel = Cue->TargetLabel;
				if (Cue->Kind == EStageCueKind::Props) Preview.ItemIcon = Cue->Icon.Get();
			}

	if (Choice.Deadline > 0.0 && Tags.Num() > Limit - StagePropChoice::OptionCount)
	{
		Tags.SetNum(Limit - StagePropChoice::OptionCount);
	}
	EnsurePerformanceWidgets(&Stage);
	const EStageProductionState ProductionState = Stage.GetProductionState();
	FStagePerformanceSummary Summary;
	Summary.bVisible = !Stage.IsCurtainCallActive() &&
	    (ProductionState == EStageProductionState::Preparing || ProductionState == EStageProductionState::Playing ||
	        Stage.GetState() != EStageState::Idle);
	Summary.SceneCount = FMath::Max(1, Stage.GetProductionSceneCount());
	Summary.Scene = FMath::Clamp(Stage.GetProductionSceneIndex() + 1, 1, Summary.SceneCount);
	Summary.Score = Stage.GetScore();
	Summary.Stars = Stage.GetStarCount();
	TArray<AActor*, TInlineAllocator<4>> Cast;
	for (FName Role : CastOrder)
	{
		if (AActor* Actor = Stage.GetParticipant(Role))
		{
			Cast.AddUnique(Actor);
		}
	}
	for (UStagePerformanceHUDWidget* Widget : PerformanceWidgets)
	{
		Widget->Refresh(Summary, Tags, Cast, Choice);
	}
}

void UStageCueComponent::UpdateRehearsalHUD()
{
	EnsurePerformanceWidgets(nullptr);
	const TArray<int32> Visible = GetVisibleIndices();
	const FStageCueView* View = nullptr;
	FStagePerformanceCue Tag;
	if (!Visible.IsEmpty())
	{
		const FStageCueRuntime& Cue = Cues[Visible[0]];
		View = &Cue.View;
		Tag.Kind = View->Kind;
		if (Tag.Kind == EStageCueKind::Props) Tag.ItemIcon = Cue.Definition.Icon.Get();
		if (Tag.Kind == EStageCueKind::Mechanism) Tag.SymbolOverride = GetMechanismSymbol(Cue.ActorOverride.Get());
		Tag.Number = View->Number;
		Tag.bPreparation = View->State == EStageCueState::Upcoming;
		Tag.Phase = Tag.bPreparation ? EStageCueWindowPhase::Waiting : EStageCueWindowPhase::Open;
		if (View->State == EStageCueState::Completed) Tag.Phase = EStageCueWindowPhase::Hidden;
		else if (View->State == EStageCueState::Problem || View->bOverdue) Tag.Phase = EStageCueWindowPhase::Closed;
		if (View->bHasDeadline)
		{
			Tag.StartsAt = Cue.Deadline - Cue.TimerDuration;
			Tag.EndsAt = Cue.Deadline;
			Tag.WindowStart = ElapsedFractionAt(Cue, Cue.SoundEarliestAt);
			Tag.WindowEnd = ElapsedFractionAt(Cue, Cue.SoundLatestAt);
		}
		for (const auto& [Key, Marker] : Markers)
			if (IsValid(Marker) && Marker->CueView.CueId == View->CueId)
			{
				Tag.Actor = Marker;
				if (Marker->MarkerType == EStageCueMarkerType::Object)
					if (auto* Prop = Cast<AStagePhysicsActor>(Cue.ActorOverride.Get())) Tag.PickupTargets.Add(Prop);
				break;
			}
	}
	for (UStagePerformanceHUDWidget* Widget : PerformanceWidgets) Widget->RefreshRehearsal(Tag, View);
}

void UStageCueComponent::EnsurePerformanceWidgets(AStageManager* Stage)
{
	PerformanceWidgets.RemoveAll([](const TObjectPtr<UStagePerformanceHUDWidget>& Widget)
	{
		if (IsValid(Widget) && IsValid(Widget->GetOwningPlayer())) return false;
		if (IsValid(Widget)) Widget->RemoveFromParent();
		return true;
	});
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Player = It->Get();
		if (!Player || !Player->GetLocalPlayer() || !Player->IsLocalController()) continue;
		if (PerformanceWidgets.ContainsByPredicate([&](const auto& Widget) { return Widget->GetOwningPlayer() == Player; })) continue;
		if (auto* Widget = CreateWidget<UStagePerformanceHUDWidget>(Player, PerformanceHUDClass); Widget && Widget->AddToPlayerScreen(5))
		{
			if (Stage)
			{
				Widget->SetCastIntroductionSource(FStageCastIntroductionSource::CreateWeakLambda(Stage,
				    [Stage](TArray<FStageCastIntroductionLabel>& Labels) { Stage->GetCastIntroductionLabels(Labels); }));
			}
			PerformanceWidgets.Add(Widget);
		}
	}
}

void UStageCueComponent::HandlePerformanceScoreChanged(int32 Amount)
{
	for (UStagePerformanceHUDWidget* Widget : PerformanceWidgets)
	{
		if (IsValid(Widget))
		{
			Widget->HandleScoreChanged(Amount);
		}
	}
}

void UStageCueComponent::HandlePerformanceAudienceMurmur()
{
	for (UStagePerformanceHUDWidget* Widget : PerformanceWidgets)
	{
		if (IsValid(Widget))
		{
			Widget->HandleAudienceMurmur();
		}
	}
}

void UStageCueComponent::UpdateWorldSignals()
{
	const TArray<int32> Indices = GetVisibleIndices(true);
	const bool bShowPreparation = !DefinitionSource || DefinitionSource->bShowPreparationCues;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (Indices.IsEmpty() || !Player || !Player->IsLocalController())
	{
		ClearWorldSignals();
		return;
	}
	const auto* Camera = Cast<AMainCameraActor>(Player->GetViewTarget());
	const double Dpi = UWidgetLayoutLibrary::GetViewportScale(Player);
	TArray<FBox2D, TInlineAllocator<4>> DialogueBounds;
	if (Manager.IsValid())
	{
		if (const UStageDataAsset* Stage = Manager->GetActiveStage())
			for (FName Role : Stage->GetRoleOptions())
				if (AActor* Actor = Manager->GetParticipant(Role))
					for (const auto* Widget : TInlineComponentArray<UWidgetComponent*>(Actor))
					{
						const auto* Bubble = Cast<UDialogueBubbleWidget>(Widget->GetUserWidgetObject());
						FBox2D Bounds;
						if (Bubble && Widget->IsVisible() && Widget->GetWidgetSpace() == EWidgetSpace::Screen && Bubble->GetScreenBounds(Bounds))
							DialogueBounds.Add(Bounds);
					}
		DialogueBounds.Sort([](const FBox2D& A, const FBox2D& B) { return A.Max.Y > B.Max.Y; });
	}
	const AActor* Anchor = SignalAnchor.Get();
	const bool bHasAnchor = IsValid(Anchor) && !Anchor->IsActorBeingDestroyed() && Anchor->GetWorld() == GetWorld();
	FVector Origin;
	if (bHasAnchor) Origin = Anchor->GetActorLocation();
	else if (Camera)
		Origin = Camera->GetActorLocation() - Camera->GetActorForwardVector().GetSafeNormal2D() * 220.0 + FVector(0, 0, 430);
	else Origin = GetOwner()->GetActorLocation() + FVector(0, 0, 215);
	TMap<AActor*, int32> ActorSlots;
	TSet<EStageCueKind> Visible;
	for (int32 Slot = 0; Slot < Indices.Num(); ++Slot)
	{
		FStageCueRuntime& Cue = Cues[Indices[Slot]];
		const EStageCueKind Kind = Cue.Definition.Kind;
		UTexture2D* Icon = Cue.Definition.Icon.Get();
		if (!Icon) Icon = SignalIcons.FindRef(Kind);
		if (!Icon) Icon = SignalIcons.FindRef(EStageCueKind::General);
		if (!Icon) continue;

		AActor* TrackedActor = Cue.ActorOverride.Get();
		const AActor* Recipient = nullptr;
		FVector TargetOffset = FVector::ZeroVector;
		if (!TrackedActor && Manager.IsValid())
		{
			for (const FStageCueTarget& Target : Cue.Definition.Targets)
			{
				if (Target.Type != EStageCueMarkerType::Recipient) continue;
				if (AActor* Actor = Manager->GetParticipant(Target.BindingId))
				{
					TrackedActor = Actor;
					Recipient = Actor;
					TargetOffset = Target.Offset;
					break;
				}
			}
			if (!TrackedActor && !Cue.Definition.SubjectRoleId.IsNone()) TrackedActor = Manager->GetParticipant(Cue.Definition.SubjectRoleId);
			if (!TrackedActor)
				for (const FStageCueTarget& Target : Cue.Definition.Targets)
					if (AActor* Actor = ResolveTarget(Target, Cue))
					{
						TrackedActor = Actor;
						TargetOffset = Target.Offset;
						break;
					}
		}

		USceneComponent* Parent = nullptr;
		FVector Location = Origin;
		FVector2D ScreenOffset((Slot - (Indices.Num() - 1) * 0.5) * (SignalSize + SignalGap), 0.0);
		if (IsValid(TrackedActor) && !TrackedActor->IsActorBeingDestroyed() && TrackedActor->GetWorld() == GetWorld())
		{
			Parent = TrackedActor->GetRootComponent();
			FVector Center, Extent;
			if (const auto* Character = Cast<ACharacter>(TrackedActor))
			{
				const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
				Center = Capsule->GetComponentLocation();
				Extent = FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight());
			}
			else TrackedActor->GetActorBounds(true, Center, Extent);
			Location = Center + FVector(0, 0, Extent.Z + 18.0) + TargetOffset;
			const int32 ActorSlot = ActorSlots.FindOrAdd(TrackedActor)++;
			ScreenOffset = FVector2D(0.0, -SignalSize * 0.5 - ActorSlot * (SignalSize + SignalGap));
		}
		Location = OffsetSignalOnScreen(*Player, Location + SignalOffset, ScreenOffset * Dpi, (SignalSize * 0.5 + SignalGap) * Dpi, DialogueBounds);
		auto& Signal = WorldSignals.FindOrAdd(Kind);
		if (!IsValid(Signal))
		{
			auto* Widget = CreateWidget<UStageCueSignalWidget>(Player, SignalWidgetClass.LoadSynchronous());
			if (!Widget) continue;
			Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
			Signal = NewObject<UWidgetComponent>(GetOwner(), NAME_None, RF_Transient);
			GetOwner()->AddInstanceComponent(Signal);
			Signal->SetWidgetSpace(EWidgetSpace::Screen);
			Signal->SetDrawSize(FVector2D(SignalSize));
			Signal->SetOwnerPlayer(Player->GetLocalPlayer());
			Signal->SetInitialSharedLayerName(TEXT("StageCueSignals"));
			Signal->SetInitialLayerZOrder(1);
			Signal->SetWindowFocusable(false);
			Signal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Signal->SetCanEverAffectNavigation(false);
			Signal->SetWidget(Widget);
			Signal->SetWorldLocation(Location);
			Signal->RegisterComponentWithWorld(GetWorld());
		}
		if (Signal->GetAttachParent() != Parent)
		{
			if (Parent) Signal->AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform);
			else Signal->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
		Signal->SetWorldLocation(Location);
		if (auto* Widget = Cast<UStageCueSignalWidget>(Signal->GetUserWidgetObject()))
			PresentWorldSignal(*Widget, Cue, Icon, Manager.Get(), Recipient, GetWorld()->GetTimeSeconds(), bShowPreparation);
		FVector2D ScreenCenter;
		if (Player->ProjectWorldLocationToScreen(Location, ScreenCenter))
		{
			const FVector2D HalfSize(SignalSize * Dpi * 0.5);
			DialogueBounds.Emplace(ScreenCenter - HalfSize, ScreenCenter + HalfSize);
			DialogueBounds.Sort([](const FBox2D& A, const FBox2D& B) { return A.Max.Y > B.Max.Y; });
		}
		Visible.Add(Kind);
	}
	for (auto It = WorldSignals.CreateIterator(); It; ++It)
	{
		if (Visible.Contains(It.Key())) continue;
		if (IsValid(It.Value())) It.Value()->DestroyComponent();
		It.RemoveCurrent();
	}
}

void UStageCueComponent::ClearWorldSignals()
{
	for (const auto& Pair : WorldSignals) if (IsValid(Pair.Value)) Pair.Value->DestroyComponent();
	WorldSignals.Reset();
}

TArray<AStageCueWorldMarker*> UStageCueComponent::GetVisibleMarkers() const
{
	TArray<AStageCueWorldMarker*> Result;
	for (const auto& Pair : Markers) if (IsValid(Pair.Value)) Result.Add(Pair.Value);
	return Result;
}

void UStageCueComponent::ResetCues()
{
	ClearWorldSignals();
	Cues.Reset();
	DefinitionSource = nullptr;
	NextNumber = 1;
	for (const auto& Pair : Markers) if (IsValid(Pair.Value)) Pair.Value->Destroy();
	Markers.Reset();
	if (!Manager.IsValid())
		for (UStagePerformanceHUDWidget* Widget : PerformanceWidgets)
			if (IsValid(Widget)) Widget->RefreshRehearsal({}, nullptr);
	OnCuesChanged.Broadcast();
}

void UStageCueComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bEndingPlay = true;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
	if (AStageManager* Stage = Manager.Get())
	{
		Stage->OnStageEvent.RemoveDynamic(this, &ThisClass::HandleStageEvent);
		Stage->OnScoreChanged.RemoveAll(this);
		Stage->OnOpeningOverdue.RemoveDynamic(this, &ThisClass::HandlePerformanceAudienceMurmur);
		Stage->OnPlayerNoticedByAudience.RemoveAll(this);
	}
	ResetCues();
	for (UStagePerformanceHUDWidget* Widget : PerformanceWidgets) if (IsValid(Widget)) Widget->RemoveFromParent();
	PerformanceWidgets.Reset();
	Super::EndPlay(Reason);
}
