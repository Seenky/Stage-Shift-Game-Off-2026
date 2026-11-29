#include "UI/StagePauseWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"

void UStagePauseWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestSettings);
	RestartButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestRestart);
	LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestLeave);
}

void UStagePauseWidget::Configure(bool bHub)
{
	RestartButton->SetVisibility(bHub ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	LeaveCaption->SetText(bHub ? NSLOCTEXT("StagePause", "MainMenu", "В главное меню")
	    : NSLOCTEXT("StagePause", "ReturnToHub", "Вернуться в хаб"));
	ErrorText->SetVisibility(ESlateVisibility::Collapsed);

	TArray<UWidget*, TInlineAllocator<4>> Buttons{GetInitialFocus(), SettingsButton};
	if (!bHub) Buttons.Add(RestartButton);
	Buttons.Add(LeaveButton);
	for (int32 Index = 0; Index < Buttons.Num(); ++Index)
	{
		Buttons[Index]->SetNavigationRuleExplicit(EUINavigation::Up, Buttons[(Index + Buttons.Num() - 1) % Buttons.Num()]);
		Buttons[Index]->SetNavigationRuleExplicit(EUINavigation::Down, Buttons[(Index + 1) % Buttons.Num()]);
	}
}

void UStagePauseWidget::ShowTravelError()
{
	ErrorText->SetText(NSLOCTEXT("StagePause", "TravelFailed", "Переход недоступен."));
	ErrorText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UStagePauseWidget::SetSettingsVisible(bool bVisible)
{
	PanelWidth->SetVisibility(bVisible ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
}
