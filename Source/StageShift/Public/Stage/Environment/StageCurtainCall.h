#pragma once

#include "GameFramework/Actor.h"
#include "Stage/Environment/StageCurtainCallTypes.h"
#include "StageCurtainCall.generated.h"

class ACameraActor;
class APlayerController;
class AStageAudience;
class AStageCurtainRail;
class AStageShiftCharacter;
class UAnimMontage;
class UAnimSequence;
class URectLightComponent;
class UStaticMeshComponent;


UCLASS(NotBlueprintable)
class STAGESHIFT_API AStageCurtainCall : public AActor
{
	GENERATED_BODY()

public:
	AStageCurtainCall();
	bool Start(AStageCurtainRail& Rail, AStageAudience& Audience, TConstArrayView<FStageCurtainCallRole> Cast,
	    int32 Score, int32 ThreeStarThreshold, FSimpleDelegate OnResultReady);
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION(BlueprintPure, Category = "Curtain Call")
	bool IsThrowingFlowers() const { return bFlowers; }
	UFUNCTION(BlueprintPure, Category = "Curtain Call")
	int32 GetThrownCount() const { return ThrownCount; }
	UFUNCTION(BlueprintPure, Category = "Curtain Call")
	int32 GetPerformerCount() const { return Performers.Num(); }
	UFUNCTION(BlueprintPure, Category = "Curtain Call")
	int32 GetContactCount() const { return ContactCount; }
	UFUNCTION(BlueprintPure, Category = "Curtain Call")
	int32 GetFallenCount() const { return FallenCount; }

private:
	struct FPerformer
	{
		TWeakObjectPtr<AStageShiftCharacter> Actor;
		FVector Start;
		FVector Mark;
		double EntranceDelay = 0.0;
		bool bBowing = false;
		bool bFallen = false;
	};
	struct FThrow
	{
		FVector Origin = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		FVector Fall = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		FRotator Spin = FRotator::ZeroRotator;
		double Release = -1.0;
		double Duration = 1.0;
		double Height = 100.0;
		double Scale = 1.0;
		int32 Viewer = INDEX_NONE;
		int32 AimIndex = INDEX_NONE;
		FVector PreviousPosition = FVector::ZeroVector;
		bool bReleased = false;
		bool bRebounding = false;
	};

	void SetEntrance(double Age);
	void StartBow(double Age);
	void QueueWave(double Age);
	void UpdateThrows(double Age);
	bool ResolveImpact(FThrow& Item, const FVector& Position, double Age);
	void SetShot(double Age);
	void ReleasePlayer();
	FVector FindFloor(FVector Position) const;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> PropPool;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<URectLightComponent> FaceWash;
	UPROPERTY()
	TObjectPtr<UAnimSequence> Bow;
	UPROPERTY()
	TObjectPtr<UAnimMontage> FallMontage;
	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;

	TWeakObjectPtr<AStageCurtainRail> Curtain;
	TWeakObjectPtr<AStageAudience> Spectators;
	TWeakObjectPtr<APlayerController> Player;
	TWeakObjectPtr<APawn> HiddenPawn;
	TWeakObjectPtr<AActor> OriginalView;
	bool bOriginalPawnHidden = false;
	bool bLockInput = false;
	bool bFlowers = false;
	bool bResultSent = false;
	FVector Frame = FVector::ZeroVector;
	FVector TowardAudience = FVector::ZeroVector;
	FVector Right = FVector::ZeroVector;
	FVector LineCenter = FVector::ZeroVector;
	FVector CameraStart = FVector::ZeroVector;
	TArray<FPerformer> Performers;
	TArray<FThrow> Throws;
	TArray<int32> Throwers;
	FRandomStream SequenceRandom;
	FRandomStream HitRandom;
	FSimpleDelegate ShowResults;
	double StartedAt = 0.0;
	double NextWave = 0.0;
	int32 NextSlot = 0;
	int32 ThrownCount = 0;
	int32 ContactCount = 0;
	int32 FallenCount = 0;
	double NextFallAt = 0.0;
};
