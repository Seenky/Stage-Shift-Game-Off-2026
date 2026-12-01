#pragma once

#include "Containers/Map.h"
#include "Delegates/Delegate.h"

// Capabilities unavailable on this actor. A producer releases only its own handle.
enum class EStageAvailabilityBlock : uint8
{
	None = 0,
	Movement = 1 << 0,
	Rotation = 1 << 1,
	Speech = 1 << 2,
	ReceiveProp = 1 << 3,
	PhysicalRecovery = 1 << 4
};
ENUM_CLASS_FLAGS(EStageAvailabilityBlock);

class FStageActorAvailability
{
public:
	FDelegateHandle Add(EStageAvailabilityBlock Block)
	{
		if (Block == EStageAvailabilityBlock::None) return {};
		const FDelegateHandle Handle(FDelegateHandle::GenerateNewHandle);
		Blocks.Add(Handle, Block);
		Combined |= Block;
		return Handle;
	}

	bool Remove(FDelegateHandle Handle)
	{
		if (Blocks.Remove(Handle) == 0) return false;
		Combined = EStageAvailabilityBlock::None;
		for (const auto& Entry : Blocks) Combined |= Entry.Value;
		return true;
	}

	bool IsBlocked(EStageAvailabilityBlock Capabilities) const
	{
		return EnumHasAnyFlags(Combined, Capabilities);
	}

private:
	TMap<FDelegateHandle, EStageAvailabilityBlock> Blocks;
	EStageAvailabilityBlock Combined = EStageAvailabilityBlock::None;
};
