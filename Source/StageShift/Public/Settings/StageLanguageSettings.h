#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "StageLanguageSettings.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnStageLanguageChanged);

UCLASS(Config = GameUserSettings)
class STAGESHIFT_API UStageLanguageSettings : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool IsEnglish() const { return CurrentLanguage == TEXT("en"); }
	void SetEnglish(bool bEnglish);
	FOnStageLanguageChanged OnLanguageChanged;

private:
	void ApplyLanguage(const FString& Language);

	UPROPERTY(Config)
	FString PreferredLanguage;

	FString CurrentLanguage;
#if WITH_EDITOR
	FString PreviousPreviewLanguage;
#endif
};
