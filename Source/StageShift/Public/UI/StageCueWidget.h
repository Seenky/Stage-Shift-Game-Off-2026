#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Stage/Cues/StageCueTypes.h"
#include "StageCueWidget.generated.h"

class UTextBlock;
class UTexture2D;

UCLASS(Abstract, Blueprintable)
class STAGESHIFT_API UStageCueSignalWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintImplementableEvent, Category = "Cue")
	void UpdateSignal(UTexture2D* Icon, float TimeFraction, bool bTimed, float SecondsRemaining);
	void SetSignalWindow(float StartFraction, float EndFraction, EStageCueWindowPhase Phase);
	void SetSignalCaption(const FText& Caption);

protected:
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SignalCaption;
};
