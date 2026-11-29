#include "UI/StageCueWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Materials/MaterialInstanceDynamic.h"

void UStageCueSignalWidget::SetSignalWindow(float StartFraction, float EndFraction, EStageCueWindowPhase Phase)
{
	static const FName TimerRingName(TEXT("TimerRing"));
	auto* TimerRing = Cast<UImage>(GetWidgetFromName(TimerRingName));
	auto* Material = TimerRing ? TimerRing->GetDynamicMaterial() : nullptr;
	if (!Material) return;

	static const FName WindowStart(TEXT("WindowStart"));
	static const FName WindowEnd(TEXT("WindowEnd"));
	static const FName WindowPhase(TEXT("WindowPhase"));
	Material->SetScalarParameterValue(WindowStart, StartFraction);
	Material->SetScalarParameterValue(WindowEnd, EndFraction);
	Material->SetScalarParameterValue(WindowPhase, static_cast<float>(Phase));
}

void UStageCueSignalWidget::SetSignalCaption(const FText& Caption)
{
	if (!SignalCaption) return;
	SignalCaption->SetText(Caption);
	SignalCaption->SetVisibility(Caption.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}
