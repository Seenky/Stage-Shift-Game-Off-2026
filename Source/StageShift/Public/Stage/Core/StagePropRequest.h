#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

// Resolved once per command execution. Times use the world's game clock.
struct FStagePropRequest
{
	FDelegateHandle Id;
	TArray<TWeakObjectPtr<AActor>> Candidates;
	TOptional<TRange<double>> Window;
	float MaxDistance = 0.0f;

	bool Accepts(const AActor& Prop) const
	{
		return Candidates.ContainsByPredicate([&Prop](const auto& Candidate) { return Candidate.Get() == &Prop; });
	}

	bool IsOpenAt(double Time, bool bRequireTimedWindow = false) const
	{
		if (!Id.IsValid() || !FMath::IsFinite(Time)) return false;
		return Window.IsSet() ? Window->Contains(Time) : !bRequireTimedWindow;
	}
};
