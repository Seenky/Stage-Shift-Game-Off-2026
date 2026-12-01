#include "StageCastTransition.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/Interaction/InteractionComponent.h"
#include "Components/Physics/DollPhysicsComponent.h"
#include "Components/Physics/PhysicalMontageComponent.h"
#include "Core/StageShiftCharacterMovementComponent.h"
#include "Engine/BlockingVolume.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Navigation/PathFollowingComponent.h"
#include "Physics/PhysicsManipulationComponent.h"
#include "Stage/Core/StageManager.h"
#include "Stage/Environment/StageDoor.h"
#include "Stage/Core/StageCastIntroductionLabel.h"

namespace
{
	constexpr float CastWalkTimeout = 8.f;
	constexpr double DressingTravelTimeout = 18.;
	constexpr double CastMoveRetryInterval = 0.35;
	constexpr double DressingApproachDistance = 140.;
	constexpr double DressingInteriorDistance = 74.;
	constexpr float DoorArrivalRadius = 24.f;
	constexpr float StoppedCastMarkRadius = 120.f;
	const FName DressingDoorTag(TEXT("StageDressingDoor"));
	constexpr float MarkRadius = 55.f;
	constexpr double CastEntranceInterval = 0.8;
	constexpr double DressingEntranceInterval = 0.60;
	constexpr float DressingEntranceSpeedScale = 1.4f;
	constexpr double NameDelay = 0.32;
	constexpr double NameDuration = 2.15;
	constexpr double NameFade = 0.18;

	AStageDoor* FindDressingDoor(UWorld& World, const AActor& Room)
	{
		for (TActorIterator<AStageDoor> It(&World); It; ++It)
			if (It->ActorHasTag(DressingDoorTag) && FVector::DistSquared2D(It->GetActorLocation(), Room.GetActorLocation()) < FMath::Square(120.))
				return *It;
		return nullptr;
	}

	void SetDressingDoor(AStageDoor& Door, bool bOpen)
	{
		static const FGameplayTag Open = FGameplayTag::RequestGameplayTag(TEXT("Interaction.Door.Open"));
		static const FGameplayTag Close = FGameplayTag::RequestGameplayTag(TEXT("Interaction.Door.Close"));
		FInteractionContext Context;
		Context.InteractionPhase = EInteractionPhase::Start;
		Context.ActionTag = bOpen ? Open : Close;
		Door.OnInteraction_Implementation(Context);
	}

	bool IsAtCastWaypoint(const AActor& Actor, const FVector& Location, float Radius)
	{
		return FVector::DistSquared2D(Actor.GetActorLocation(), Location) <= FMath::Square(Radius);
	}
}

FVector FStageCastTransition::RoomWaypoint(const AActor& Room, bool bInside)
{
	return Room.GetActorLocation() + Room.GetActorForwardVector() * (bInside ? -DressingInteriorDistance : DressingApproachDistance);
}

void FStageCastTransition::Begin(TConstArrayView<FRequest> Requests, bool bInEntering, double Now)
{
	Reset();
	bEntering = bInEntering;
	MoveDeadline = Now + CastWalkTimeout;
	IntroductionEnd = Now;
	CastMoves.Reserve(Requests.Num());

	for (const FRequest& Request : Requests)
	{
		AActor* Actor = Request.Actor.Get();
		if (!Actor)
		{
			continue;
		}

		FCastMove& Move = CastMoves.AddDefaulted_GetRef();
		static_cast<FRequest&>(Move) = Request;
		if (const AActor* Room = Move.DressingRoom.Get())
		{
			Move.DressingDoor = FindDressingDoor(*Actor->GetWorld(), *Room);
			MoveDeadline = Now + DressingTravelTimeout;
		}
		const double EntranceInterval = Move.DressingRoom.IsValid() ? DressingEntranceInterval : CastEntranceInterval;
		Move.StartAt = Now + (CastMoves.Num() - 1) * (bEntering ? EntranceInterval : .18);
		if (!bEntering)
		{
			if (auto* Physics = Actor->FindComponentByClass<UPhysicalMontageComponent>()) Physics->EndStageFall();
			if (auto* Interaction = Actor->FindComponentByClass<UInteractionComponent>()) Interaction->CancelInteraction();
			if (auto* Manipulation = Actor->FindComponentByClass<UPhysicsManipulationComponent>()) Manipulation->EndManipulation(0.f, true);
		}
	}

	for (FCastMove& Move : CastMoves)
	{
		const auto* Character = Cast<ACharacter>(Move.Actor.Get());
		if (!Character) continue;
		// Match the navigation agent's capsule while walking through the scenery.
		if (auto* Movement = Cast<UStageShiftCharacterMovementComponent>(Character->GetCharacterMovement()))
		{
			const float SpeedScale = bEntering && Move.DressingRoom.IsValid() ? DressingEntranceSpeedScale : 1.f;
			Movement->SetStageTransitionMovement(true, SpeedScale);
		}
		auto* Capsule = Character->GetCapsuleComponent();
		const auto IgnoreDuringTransition = [&](AActor* OtherActor)
		{
			if (!OtherActor || OtherActor == Character || Capsule->GetMoveIgnoreActors().Contains(OtherActor)) return;
			Capsule->IgnoreActorWhenMoving(OtherActor, true);
			Move.AddedMoveIgnores.Add(OtherActor);
		};
		for (const FCastMove& Other : CastMoves) IgnoreDuringTransition(Other.Actor.Get());
		if (const AStageDoor* Door = Move.DressingDoor.Get()) IgnoreDuringTransition(Door->GetCastBarrier());
		// Capsule ignores do not affect the simulated bodies that drive the doll mesh.
		if (auto* Doll = Character->FindComponentByClass<UDollPhysicsComponent>(); Doll && Doll->bEnabled)
		{
			Move.bRestoreDollPhysics = true;
			Doll->bEnabled = false;
		}
	}
}

void FStageCastTransition::ReleaseParkedActor(FCastMove& Move, AActor& Actor)
{
	if (!Move.bParkedInDressingRoom) return;
	Move.bParkedInDressingRoom = false;
	Actor.SetActorEnableCollision(Move.bRestoreActorCollision);
	if (auto* Character = Cast<ACharacter>(&Actor)) Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Actor.SetActorHiddenInGame(false);
}

void FStageCastTransition::Reset()
{
	TSet<AStageDoor*> Doors;
	for (FCastMove& Move : CastMoves)
	{
		if (AStageDoor* Door = Move.DressingDoor.Get()) Doors.Add(Door);
		auto* Character = Cast<ACharacter>(Move.Actor.Get());
		if (Character) ReleaseParkedActor(Move, *Character);
		if (!Character) continue;
		if (auto* Controller = Character->GetController<AAIController>()) Controller->StopMovement();
		if (auto* Movement = Cast<UStageShiftCharacterMovementComponent>(Character->GetCharacterMovement()))
			Movement->SetStageTransitionMovement(false);
		for (const auto& Ignored : Move.AddedMoveIgnores)
			if (AActor* Actor = Ignored.Get()) Character->GetCapsuleComponent()->IgnoreActorWhenMoving(Actor, false);
		if (Move.bRestoreDollPhysics)
			if (auto* Doll = Character->FindComponentByClass<UDollPhysicsComponent>()) Doll->bEnabled = true;
	}
	for (AStageDoor* Door : Doors) SetDressingDoor(*Door, false);
	CastMoves.Reset();
}

void FStageCastTransition::AppendIntroductionLabels(double Now, TArray<FStageCastIntroductionLabel>& OutLabels) const
{
	for (const FCastMove& Move : CastMoves)
	{
		if (Move.IntroductionAt < 0.) continue;
		const double Age = Now - Move.IntroductionAt - NameDelay;
		if (Move.IntroductionName.IsEmpty() || Age < 0.0 || Age >= NameDuration || !Move.Actor.IsValid()) continue;
		const float Opacity = FMath::Clamp(static_cast<float>(FMath::Min(Age, NameDuration - Age) / NameFade), 0.f, 1.f);
		OutLabels.Add({Move.Actor.Get(), Move.IntroductionName, Opacity});
	}
}

void FStageCastTransition::Finish()
{
	for (const auto& Move : CastMoves)
	{
		AActor* Actor = Move.Actor.Get();
		if (!Actor) continue;
		const auto* Pawn = Cast<APawn>(Actor);
		if (auto* Controller = Pawn ? Pawn->GetController<AAIController>() : nullptr) Controller->StopMovement();
		if (bEntering)
		{
			if (Move.Destination.IsSet())
			{
				const FTransform& Destination = Move.Destination.GetValue();
				if (!Move.DressingRoom.IsValid() && !IsAtCastWaypoint(*Actor, Destination.GetLocation(), MarkRadius))
				{
					const auto* Character = Cast<ACharacter>(Actor);
					const double Height = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.;
					Actor->SetActorLocation(Destination.GetLocation() + FVector(0., 0., Height), false, nullptr, ETeleportType::TeleportPhysics);
				}
				Actor->SetActorRotation(Destination.GetRotation());
			}
		}
		else Actor->Destroy();
	}
	Reset();
}

bool FStageCastTransition::Tick(double Now, int32 SceneIndex)
{
	for (FCastMove& Move : CastMoves)
	{
		auto* Pawn = Cast<APawn>(Move.Actor.Get());
		if (!Pawn || Now < Move.StartAt || Move.Travel == ECastTravel::Arrived) continue;
		const FVector Destination = Move.Destination.IsSet() ? Move.Destination->GetLocation() : Pawn->GetActorLocation();
		auto* Controller = Pawn->GetController<AAIController>();
		if (!Controller) continue;
		const auto* Physics = Pawn->FindComponentByClass<UPhysicalMontageComponent>();
		if (Physics && Physics->IsPhysicsMontageActive()) continue;
		const AActor* Room = Move.DressingRoom.Get();

		const auto TryWalkTo = [&](const FVector& Location, float Radius, bool bFindPath = true)
		{
			if (Now < Move.MoveRetryAt)
			{
				return false;
			}
			const auto Result = Controller->MoveToLocation(Location, Radius, false, bFindPath, bFindPath, false, nullptr, false);
			if (Result == EPathFollowingRequestResult::Failed)
			{
				if (Move.MoveRetryAt == 0.)
				{
					UE_LOG(LogStageShiftStage, Warning,
					    TEXT("Cast move rejected: scene %d, role %s, phase %d, room %s, goal %s."),
					    SceneIndex, *Move.RoleId.ToString(), static_cast<int32>(Move.Travel), *GetNameSafe(Room),
					    *Location.ToCompactString());
				}
				Move.MoveRetryAt = Now + CastMoveRetryInterval;
				return false;
			}
			Move.MoveRetryAt = 0.;
			UE_LOG(LogStageShiftStage, Verbose,
			    TEXT("Cast move accepted: scene %d, role %s, phase %d, goal %s, already at goal %d."),
			    SceneIndex, *Move.RoleId.ToString(), static_cast<int32>(Move.Travel), *Location.ToCompactString(),
			    Result == EPathFollowingRequestResult::AlreadyAtGoal);
			return true;
		};
		const auto Introduce = [&]()
		{
			if (Move.IntroductionName.IsEmpty() || Move.IntroductionAt >= 0.) return;
			Move.IntroductionAt = Now;
			IntroductionEnd = FMath::Max(IntroductionEnd, Now + NameDelay + NameDuration);
		};

		switch (Move.Travel)
		{
		case ECastTravel::Waiting:
			if (!Room)
			{
				if (TryWalkTo(Destination, MarkRadius))
				{
					if (bEntering)
					{
						Introduce();
					}
					Move.Travel = ECastTravel::StageMark;
				}
			}
			else if (bEntering)
			{
				if (auto* Door = Move.DressingDoor.Get()) SetDressingDoor(*Door, true);
				Move.Travel = ECastTravel::OpenDoor;
			}
			else
			{
				if (TryWalkTo(RoomWaypoint(*Room, false), DoorArrivalRadius))
				{
					Move.Travel = ECastTravel::Approach;
				}
			}
			break;
		case ECastTravel::Approach:
			if (Room && IsAtCastWaypoint(*Pawn, RoomWaypoint(*Room, false), DoorArrivalRadius * 1.5f))
			{
				if (auto* Door = Move.DressingDoor.Get()) SetDressingDoor(*Door, true);
				Move.Travel = ECastTravel::OpenDoor;
			}
			break;
		case ECastTravel::OpenDoor:
			if (Room && (!Move.DressingDoor.IsValid() || Move.DressingDoor->IsFullyOpen()))
			{
				if (bEntering) ReleaseParkedActor(Move, *Pawn);
				if (TryWalkTo(RoomWaypoint(*Room, !bEntering), DoorArrivalRadius, false))
				{
					Move.Travel = ECastTravel::CrossDoor;
				}
			}
			break;
		case ECastTravel::CrossDoor:
			if (Room && IsAtCastWaypoint(*Pawn, RoomWaypoint(*Room, !bEntering), DoorArrivalRadius * 1.5f))
			{
				if (bEntering)
				{
					if (TryWalkTo(Destination, MarkRadius))
					{
						Introduce();
						Move.Travel = ECastTravel::StageMark;
					}
				}
				else
				{
					// Swap the cast only after they cross the doorway into the masked room.
					Pawn->SetActorHiddenInGame(true);
					Move.Travel = ECastTravel::Arrived;
				}
			}
			break;
		case ECastTravel::StageMark:
			if (IsAtCastWaypoint(*Pawn, Destination, MarkRadius) ||
			    (Room && Controller->GetMoveStatus() == EPathFollowingStatus::Idle &&
			        IsAtCastWaypoint(*Pawn, Destination, StoppedCastMarkRadius)))
				Move.Travel = ECastTravel::Arrived;
			break;
		default: break;
		}
	}
	const bool bEveryoneArrived = !CastMoves.ContainsByPredicate([](const FCastMove& Move)
	{
		return Move.Actor.IsValid() && Move.Travel != ECastTravel::Arrived;
	});
	if (bEveryoneArrived && Now >= IntroductionEnd)
	{
		return true;
	}
	if (Now >= MoveDeadline)
	{
		if (bEntering)
			for (FCastMove& Move : CastMoves)
				if (Move.Actor.IsValid() && Move.Travel != ECastTravel::Arrived) Move.Actor->SetActorHiddenInGame(false);
		for (const FCastMove& Move : CastMoves)
			if (AActor* Actor = Move.Actor.Get(); Actor && Move.Travel != ECastTravel::Arrived)
				UE_LOG(LogStageShiftStage, Warning, TEXT("Stalled cast %s (%s), travel phase %d, at %s, destination %s."), *GetNameSafe(Actor), *GetNameSafe(Actor->GetClass()), static_cast<int32>(Move.Travel), *Actor->GetActorLocation().ToCompactString(), *Move.Destination.Get(FTransform::Identity).GetLocation().ToCompactString());
		UE_LOG(LogStageShiftStage, Warning, TEXT("Cast transition exceeded its dressing-room walk budget (scene %d, entering %d)."), SceneIndex, bEntering);
		return true;
	}
	return false;
}
