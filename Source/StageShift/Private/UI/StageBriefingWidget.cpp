#include "UI/StageBriefingWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "Stage/Core/Data/StageDataAsset.h"
#include "UI/StageFocusableControls.h"

void UStageBriefingPropWidget::SetProp(const FStageBriefingProp& Prop)
{
	PropName->SetText(Prop.Name);
	PropIcon->SetBrushFromTexture(Prop.Icon);
}

void UStageBriefingWidget::SetSceneBriefing(FStageModalContinue OnContinue, const FText& Text, TConstArrayView<FStageBriefingProp> Props)
{
	ContinueAction = MoveTemp(OnContinue);
	if (auto* RichText = Cast<URichTextBlock>(BriefingText))
	{
		RichText->SetText(Text);
	}
	else if (auto* PlainText = Cast<UTextBlock>(BriefingText))
	{
		FString DisplayText = Text.ToString();
		const TCHAR* CueTags[] = { TEXT("<Light>"), TEXT("<Sound>"), TEXT("<Props>"), TEXT("</>"),
		    TEXT(" (<img id=\"Knock\"/>)"), TEXT(" (<img id=\"Creak\"/>)"), TEXT(" (<img id=\"Impact\"/>)") };
		for (const TCHAR* Tag : CueTags)
			DisplayText.ReplaceInline(Tag, TEXT(""), ESearchCase::CaseSensitive);
		PlainText->SetText(DisplayText == Text.ToString() ? Text : FText::FromString(MoveTemp(DisplayText)));
	}
	ErrorText->SetVisibility(ESlateVisibility::Collapsed);
	SetProps(Props);
}

void UStageBriefingWidget::SetScriptReference(const FText& Text, TConstArrayView<FStageBriefingProp> Props, FSimpleDelegate OnBack)
{
	SetSceneBriefing(FStageModalContinue::CreateLambda([Back = MoveTemp(OnBack)](FText& Error)
	{
		Error = FText::GetEmpty();
		Back.ExecuteIfBound();
		return true;
	}), Text, Props);
	if (auto* Header = Cast<UTextBlock>(GetWidgetFromName(TEXT("Header"))))
		Header->SetText(NSLOCTEXT("StageBriefing", "ScriptHeader", "Сценарий"));
	if (ContinueLabel) ContinueLabel->SetText(NSLOCTEXT("StageBriefing", "ScriptBack", "Назад"));
}

void UStageBriefingWidget::SetProps(TConstArrayView<FStageBriefingProp> Props)
{
	if (!PropInventory || !PropCards) return;
	PropCards->ClearChildren();
	if (PropCardClass)
		for (const FStageBriefingProp& Prop : Props)
		{
			if (!Prop.Icon || Prop.Name.IsEmpty()) continue;
			if (auto* Card = CreateWidget<UStageBriefingPropWidget>(GetOwningPlayer(), PropCardClass))
			{
				Card->SetProp(Prop);
				PropCards->AddChild(Card);
			}
		}
	PropInventory->SetVisibility(PropCards->HasAnyChildren() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UStageBriefingWidget::SetProductionResult(FStageModalContinue OnContinue, const FText& Text, int32 Score, int32 Stars, int32 TotalStars, const FText& Highlights)
{
	SetSceneBriefing(MoveTemp(OnContinue), Text);
	if (ResultHighlights)
	{
		ResultHighlights->SetText(Highlights);
		ResultHighlights->SetVisibility(Highlights.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (ResultHighlightsPanel)
		ResultHighlightsPanel->SetVisibility(Highlights.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (auto* Header = Cast<UTextBlock>(GetWidgetFromName(TEXT("Header"))))
		Header->SetText(NSLOCTEXT("StageBriefing", "ResultHeader", "Итог спектакля"));
	OnProductionResultPresented(Score, Stars, TotalStars);
}

void UStageBriefingWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (auto* Button = Cast<UStageFocusButton>(ContinueButton); Button && ContinueSound) Button->SetClickSound(nullptr);
	ContinueButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleContinue);
}

void UStageBriefingWidget::NativeDestruct()
{
	ContinueButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleContinue);
	Super::NativeDestruct();
}

void UStageBriefingWidget::HandleContinue()
{
	if (!ContinueAction.IsBound())
	{
		return;
	}

	// Continuing can remove or replace this widget while the callback is running.
	const FStageModalContinue Continue = ContinueAction;
	FText Error;
	if (Continue.Execute(Error))
	{
		if (ContinueSound)
		{
			UGameplayStatics::PlaySound2D(this, ContinueSound);
		}
		return;
	}

	ErrorText->SetText(Error);
	ErrorText->SetVisibility(ESlateVisibility::HitTestInvisible);
}
