#pragma once

#include "CoreMinimal.h"

class AActor;
class AStageDoor;
struct FStageCastIntroductionLabel;

// Drives cast movement and entrance labels. Production decides what happens after the crossing.
class FStageCastTransition
{
public:
	struct FRequest
	{
		FName RoleId;
		TWeakObjectPtr<AActor> Actor;
		TOptional<FTransform> Destination;
		TWeakObjectPtr<AActor> DressingRoom;
		FText IntroductionName;
		bool bParkedInDressingRoom = false;
		bool bRestoreActorCollision = true;
		bool bRestoreDollPhysics = false;
	};

	void Begin(TConstArrayView<FRequest> Requests, bool bEntering, double Now);
	bool Tick(double Now, int32 SceneIndex);
	void Finish();
	void Reset();
	void AppendIntroductionLabels(double Now, TArray<FStageCastIntroductionLabel>& OutLabels) const;
	static FVector RoomWaypoint(const AActor& Room, bool bInside);

private:
	enum class ECastTravel : uint8 { Waiting, Approach, OpenDoor, CrossDoor, StageMark, Arrived };
	struct FCastMove : FRequest
	{
		TWeakObjectPtr<AStageDoor> DressingDoor;
		TArray<TWeakObjectPtr<AActor>> AddedMoveIgnores;
		ECastTravel Travel = ECastTravel::Waiting;
		double IntroductionAt = -1.;
		double StartAt = 0.;
		double MoveRetryAt = 0.;
	};
	static void ReleaseParkedActor(FCastMove& Move, AActor& Actor);

	TArray<FCastMove> CastMoves;
	bool bEntering = false;
	double MoveDeadline = 0.;
	double IntroductionEnd = 0.;
};
