// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/Events/ClickLoadLevelEvent.h"

#include "UI/StageLevelTransitionSubsystem.h"

void UClickLoadLevelEvent::OnClicked_Implementation()
{
	Super::OnClicked_Implementation();

	UStageLevelTransitionSubsystem::Travel(GetWorld(), LevelToOpen);
}
