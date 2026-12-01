#pragma once

#include "Math/Range.h"
#include "Misc/Optional.h"

namespace StagePropChoice
{
	inline constexpr int32 OptionCount = 2;

	// Both alternatives share one pickup window. The upper bound is exclusive for the HUD.
	inline TOptional<double> GetOpenDeadline(const TOptional<TRange<double>>& Window, double Now)
	{
		if (!Window.IsSet() || !Window->HasUpperBound() || !Window->Contains(Now) ||
		    Now >= Window->GetUpperBoundValue())
		{
			return {};
		}
		return Window->GetUpperBoundValue();
	}
}
