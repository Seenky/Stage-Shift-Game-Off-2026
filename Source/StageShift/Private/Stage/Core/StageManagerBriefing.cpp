#include "Stage/Core/StageManager.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Stage/Core/Data/StageDataAsset.h"
#include "UI/StageBriefingWidget.h"
#include "UI/StageLevelTransitionSubsystem.h"
#include "UI/StagePauseMenuSubsystem.h"

bool AStageManager::QueueSceneBriefing(const FText& Text, FText& Error, const UStageDataAsset* Scenario)
{
	if (!BriefingWidgetClass.LoadSynchronous())
	{
		Error = NSLOCTEXT("StageBriefing", "MissingWidget", "Назначь виджет вступления в Briefing Widget Class.");
		return false;
	}
	PendingSceneBriefing = Text;
	PendingBriefingScenario = Scenario;
	RefreshSceneBriefing();
	return true;
}

void AStageManager::RefreshSceneBriefing()
{
	if (PendingSceneBriefing.IsEmpty() || BriefingWidget || !GetWorld()) return;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->HasActorBegunPlay() || !Player->IsLocalController() || !Player->GetLocalPlayer()) return;
	TSubclassOf<UStageBriefingWidget> WidgetClass = BriefingWidgetClass.LoadSynchronous();
	if (!WidgetClass) return;
	if (bShowingProductionResult)
	{
		if (const auto ResultClass = WidgetClass.GetDefaultObject()->GetProductionResultClass()) WidgetClass = ResultClass;
	}
	auto* Widget = CreateWidget<UStageBriefingWidget>(Player, WidgetClass);
	if (!Widget) return;
	if (bShowingProductionResult)
		Widget->SetProductionResult(FStageModalContinue::CreateUObject(this, &ThisClass::ContinueSceneBriefing), PendingSceneBriefing, GetScore(), GetStarCount(), StarThresholds.Num(),
		    FText::Join(FText::FromString(TEXT("\n")), ProductionHighlights));
	else
	{
		const auto* Scenario = PendingBriefingScenario.Get();
		const TConstArrayView<FStageBriefingProp> Props = Scenario ? MakeArrayView(Scenario->BriefingProps) : TConstArrayView<FStageBriefingProp>();
		Widget->SetSceneBriefing(FStageModalContinue::CreateUObject(this, &ThisClass::ContinueSceneBriefing), PendingSceneBriefing, Props);
	}
	if (!Widget->AddToPlayerScreen(30)) return;

	BriefingWidget = Widget;
	bSavedBriefingCursor = Player->bShowMouseCursor;
	Player->bShowMouseCursor = true;
	UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(Player, Widget->GetContinueButton(), EMouseLockMode::DoNotLock, true);
	if (auto* Menus = Player->GetLocalPlayer()->GetSubsystem<UStagePauseMenuSubsystem>()) Menus->TrackModal(*Widget, *Widget->GetContinueButton());
}

void AStageManager::CloseSceneBriefing()
{
	PendingSceneBriefing = FText::GetEmpty();
	PendingBriefingScenario.Reset();
	bShowingProductionResult = false;
	if (auto* Widget = BriefingWidget.Get())
	{
		BriefingWidget = nullptr;
		if (APlayerController* Player = Widget->GetOwningPlayer(); IsValid(Player) && !Player->IsActorBeingDestroyed())
		{
			Player->bShowMouseCursor = bSavedBriefingCursor;
			UStagePauseMenuSubsystem::RestoreGameplayInput(*Player);
		}
		Widget->RemoveFromParent();
	}
}

bool AStageManager::ContinueSceneBriefing(FText& OutError)
{
	if (bShowingProductionResult)
	{
		if (ResultReturnLevel.IsNull())
		{
			OutError = NSLOCTEXT("StageBriefing", "MissingResultReturnLevel", "Укажи карту хаба в Result Return Level.");
			return false;
		}
		if (!UStageLevelTransitionSubsystem::Travel(GetWorld(), ResultReturnLevel))
		{
			OutError = NSLOCTEXT("StageBriefing", "ResultReturnUnavailable", "Переход в хаб недоступен.");
			return false;
		}
		OutError = FText::GetEmpty();
		return true;
	}
	if (PendingSceneBriefing.IsEmpty() || bConfirmingSceneBriefing || bManagerEndingPlay)
	{
		OutError = NSLOCTEXT("StageBriefing", "NotWaiting", "Сцена уже запущена.");
		return false;
	}
	if (RuntimeCurtain.IsValid() && IsProductionActive())
	{
		CloseSceneBriefing();
		BeginCurtainOpening(ProductionSceneIndex == 0);
		OutError = FText::GetEmpty();
		return true;
	}
	TGuardValue<bool> Confirming(bConfirmingSceneBriefing, true);
	return IsProductionActive() ? ConfirmProductionPreparation(OutError) : StartStageByIds(ConfiguredStage, {}, OutError);
}

void AStageManager::ShowProductionResult()
{
	const int32 TotalStars = StarThresholds.Num();
	const int32 Stars = GetStarCount();
	const FString Rating = FString::ChrN(Stars, TEXT('★')) + FString::ChrN(TotalStars - Stars, TEXT('☆'));
	bShowingProductionResult = true;
	FText Error;
	if (!QueueSceneBriefing(FText::Format(NSLOCTEXT("StageBriefing", "ResultText", "{0}\nЗвёзды: {1} из {2}\nОчки: {3}"),
	    FText::FromString(Rating), FText::AsNumber(Stars), FText::AsNumber(TotalStars), FText::AsNumber(GetScore())), Error))
	{
		bShowingProductionResult = false;
		AddDiagnostic(Error.ToString());
	}
}

void AStageManager::RecordSceneResult()
{
	if (!ActiveStage || ActiveStage->ResultSceneName.IsEmpty()) return;
	TSet<int32> Played;
	TSet<int32> Incomplete;
	for (const auto& Entry : RootExecutions)
	{
		if (Entry.CommandType != EStageCommandType::Scenario) continue;
		if (Entry.Result == EStageCommandResult::Succeeded) Played.Add(Entry.SourceIndex);
		else Incomplete.Add(Entry.SourceIndex);
	}
	FText Highlight = ActiveStage->DefaultResult;
	for (const auto& Outcome : ActiveStage->ResultOutcomes)
	{
		const int32 Index = ActiveStage->FindStepIndex(Outcome.StepId);
		if (!Played.Contains(Index) || Incomplete.Contains(Index)) continue;
		Highlight = Outcome.Text;
		break;
	}
	ProductionHighlights.Add(FText::Format(NSLOCTEXT("StageBriefing", "SceneHighlight", "{0} — {1}"), ActiveStage->ResultSceneName, Highlight));
}
