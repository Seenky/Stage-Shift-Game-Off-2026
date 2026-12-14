#pragma once

class UGameUserSettings;

namespace StageGraphicsSettings
{
	void CaptureInitialProfile();
	void ApplyFirstRun();
	bool ApplyAutomatic(UGameUserSettings& Settings);
	bool IsAutomatic();
	void SetAutomatic(bool bAutomatic);
	void ApplyViewportScaling(const UGameUserSettings& Settings);
}
