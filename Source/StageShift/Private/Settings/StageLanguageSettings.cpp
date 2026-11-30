#include "Settings/StageLanguageSettings.h"

#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"

void UStageLanguageSettings::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

#if WITH_EDITOR
	if (GIsEditor && FTextLocalizationManager::Get().IsGameLocalizationPreviewEnabled())
		PreviousPreviewLanguage = FTextLocalizationManager::Get().GetConfiguredGameLocalizationPreviewLanguage();
#endif

	const FString SystemLanguage = FInternationalization::Get().GetDefaultLanguage()->GetTwoLetterISOLanguageName();
	const bool bSavedLanguage = PreferredLanguage == TEXT("en") || PreferredLanguage == TEXT("ru");
	ApplyLanguage(bSavedLanguage ? PreferredLanguage : SystemLanguage == TEXT("ru") ? TEXT("ru") : TEXT("en"));
}

void UStageLanguageSettings::Deinitialize()
{
#if WITH_EDITOR
	if (GIsEditor)
	{
		auto& Localization = FTextLocalizationManager::Get();
		if (PreviousPreviewLanguage.IsEmpty()) Localization.DisableGameLocalizationPreview();
		else Localization.EnableGameLocalizationPreview(PreviousPreviewLanguage);
	}
#endif
	Super::Deinitialize();
}

void UStageLanguageSettings::SetEnglish(bool bEnglish)
{
	const FString Language = bEnglish ? TEXT("en") : TEXT("ru");
	if (PreferredLanguage != Language)
	{
		PreferredLanguage = Language;
		SaveConfig(CPF_Config, *GGameUserSettingsIni);
	}
	ApplyLanguage(Language);
}

void UStageLanguageSettings::ApplyLanguage(const FString& Language)
{
	if (CurrentLanguage == Language) return;
	CurrentLanguage = Language;
#if WITH_EDITOR
	if (GIsEditor) FTextLocalizationManager::Get().EnableGameLocalizationPreview(Language);
	else
#endif
		FInternationalization::Get().SetCurrentLanguageAndLocale(Language);
	OnLanguageChanged.Broadcast();
}
