#include "Stage/Core/StageBindingSnapshot.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

FStageBindingSnapshot::FStageBindingSnapshot(const UWorld* InWorld, const TMap<FName, AActor*>& InRoles,
    const TMap<FName, TObjectPtr<AActor>>& InTargets)
    : World(InWorld)
{
	Roles.Reserve(InRoles.Num());
	for (const auto& [Role, Actor] : InRoles) Roles.Add(Role, Actor);
	Targets.Reserve(InTargets.Num());
	for (const auto& [Target, Actor] : InTargets) Targets.Add(Target, Actor.Get());
}

AActor* FStageBindingSnapshot::ResolveActor(AActor* Actor, const UWorld* World)
{
	return World && IsValid(Actor) && !Actor->IsActorBeingDestroyed() && Actor->GetWorld() == World ? Actor : nullptr;
}

AActor* FStageBindingSnapshot::FindRole(FName Id) const
{
	return ResolveActor(Roles.FindRef(Id).Get(), World.Get());
}

AActor* FStageBindingSnapshot::FindTarget(FName Id) const
{
	return ResolveActor(Targets.FindRef(Id).Get(), World.Get());
}
