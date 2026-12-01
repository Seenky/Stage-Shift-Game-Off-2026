#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

// Non-owning scene bindings. The level owns actors; the run owns this lookup.
class STAGESHIFT_API FStageBindingSnapshot
{
public:
	FStageBindingSnapshot(const UWorld* InWorld, const TMap<FName, AActor*>& InRoles,
	    const TMap<FName, TObjectPtr<AActor>>& InTargets);

	AActor* FindRole(FName Id) const;
	AActor* FindTarget(FName Id) const;
	const TMap<FName, TWeakObjectPtr<AActor>>& GetRoles() const { return Roles; }

	static AActor* ResolveActor(AActor* Actor, const UWorld* World);

private:
	TWeakObjectPtr<const UWorld> World;
	TMap<FName, TWeakObjectPtr<AActor>> Roles;
	TMap<FName, TWeakObjectPtr<AActor>> Targets;
};
