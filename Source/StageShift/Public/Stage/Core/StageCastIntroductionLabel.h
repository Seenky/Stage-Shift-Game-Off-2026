#pragma once

#include "Internationalization/Text.h"

class AActor;

struct FStageCastIntroductionLabel
{
	AActor* Actor = nullptr;
	FText Name;
	float Opacity = 1.f;
};
