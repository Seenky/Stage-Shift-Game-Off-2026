// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "PhysicsTypes.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "PhysicsManipulationComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnItemPickedUp, AActor*, PickedItem);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStagePropReadinessChanged, bool, bReady);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))

class STAGESHIFT_API UPhysicsManipulationComponent : public UPhysicsHandleComponent
{
	GENERATED_BODY()

public:
	UPhysicsManipulationComponent();

	UFUNCTION(BlueprintCallable, Category = "Physics Interaction")
	void SetCarryPoint(USceneComponent* NewCarryPoint);
	USceneComponent* GetCarryPoint() const { return CarryPoint.Get(); }

	UFUNCTION(BlueprintPure, Category = "Physics Interaction")
	bool CanManipulate(const FHitResult& Hit, EPhysicsInteractionType Type) const;

	UFUNCTION(BlueprintCallable, Category = "Physics Interaction")
	bool BeginManipulation(const FHitResult& Hit, EPhysicsInteractionType Type);

	UFUNCTION(BlueprintCallable, Category = "Physics Interaction")
	void EndManipulation(float HoldDuration, bool bCancelled);
	bool IsThrowCharged(float HoldDuration) const { return HoldDuration > TapDuration; }

	UFUNCTION(BlueprintPure, Category = "Physics Interaction")

	UPrimitiveComponent* GetManipulatedComponent() const { return ManipulatedComponent.Get(); }

	bool IsCarrying() const { return bCarryAttached; }
	bool IsCatchingProp() const { return CatchStartedAt >= 0.0; }

	UFUNCTION(BlueprintPure, Category = "Physics Interaction|Stage Props")
	bool CanReceiveStageProp() const;
	bool CanReceiveStagePropAt(double AcceptedAt, const AActor* Prop = nullptr, bool bRequirePickupWindow = false) const;
	UFUNCTION(BlueprintCallable, Category = "Physics Interaction|Stage Props")
	void SetAcceptStageProps(bool bAccept);
	UPROPERTY(BlueprintAssignable, Category = "Physics Interaction|Stage Props")
	FOnStagePropReadinessChanged OnStagePropReadinessChanged;

	bool IsDragging() const { return ActiveType == EPhysicsInteractionType::Drag && ManipulatedComponent.IsValid(); }

	float GetDragMovementScale() const;
	FVector ConstrainDragMovement(const FVector& Delta) const;
	bool GetDragPose(FVector& LeftHand, FVector& RightHand, FVector& Facing, float& Effort) const;

	void SetThrowDirection(const FVector& Direction)
	{
		ThrowAim.Direction = Direction.GetSafeNormal2D();
		ThrowAim.bHasTarget = false;
	}

	UFUNCTION(BlueprintCallable, Category = "Physics Interaction|Throw")
	void SetThrowTarget(const FVector& WorldLocation, const FVector& SurfaceNormal = FVector::UpVector);
	void SetThrowTargetFromView(const FVector& WorldLocation, const FVector& SurfaceNormal, const FVector& ViewDirection);

	void ClearThrowTarget() { ThrowAim.bHasTarget = false; }

	bool PredictThrow(float HoldDuration, TArray<FVector>& Path, FHitResult& Hit, bool bDrawDebug = false,
	    bool* bOutBlocked = nullptr, bool* bOutUsesHighArc = nullptr) const;

	static void AddThrowIgnoredCharacters(const UWorld& World, FCollisionQueryParams& Query);

	bool GetPickupTarget(FVector& WorldLocation, float& Weight, FVector* HandOffset = nullptr) const;

	virtual void ReleaseComponent() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(BlueprintAssignable)
	FOnItemPickedUp OnItemPickedUp;

protected:
	virtual void BeginPlay() override;
	virtual void OnUnregister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, Category = "Audio")
	TObjectPtr<class USoundBase> GrabSound;

	UPROPERTY(EditAnywhere, Category = "Audio")
	TObjectPtr<class USoundBase> ReleaseSound;

	UPROPERTY(EditAnywhere, Category = "Audio")
	TObjectPtr<class USoundBase> ThrowSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Drag", meta = (ClampMin = "1.0", Units = "cm"))
	float DragDistance = 100.0f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "1.0", Units = "cm"))
	float DragReachSlack = 24.0f;

	// Force at a 25 kg reference load, in Newtons. Scales with DragReferenceMass.
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "1.0", Units = "N"))
	float DragMaxForce = 650.0f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "1.0"))
	float DragMaxAcceleration = 1800.0f; // cm/s^2; limits light props as well as the absolute force limit.
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "1.0"))
	float DragSpringStiffness = 1800.0f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "0.1", ClampMax = "2.0"))
	float DragDampingRatio = 1.1f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "0.0"))
	float DragAngularDamping = 3.0f;
	UPROPERTY(EditAnywhere, Category = "Drag|Turning", meta = (ClampMin = "1.0", Units = "deg/s"))
	float DragTurnSpeed = 90.0f; // Grip orbit speed around the character.
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "0.1", Units = "kg"))
	// Raising the reference load increases pulling strength and spring stiffness as well as movement speed.
	float DragReferenceMass = 25.0f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float DragSpeedMultiplier = 0.95f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float DragMinimumSpeedMultiplier = 0.10f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "1.0", Units = "cm"))
	float DragHandSpacing = 32.0f;
	UPROPERTY(EditAnywhere, Category = "Drag", meta = (ClampMin = "1.0", Units = "cm"))
	float DragBreakDistance = 180.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Throw", meta = (ClampMin = "0.0", Units = "s"))
	float TapDuration = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Throw", meta = (ClampMin = "0.01", Units = "s"))
	float MaxChargeDuration = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Throw", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MinThrowSpeed = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Throw", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MaxThrowSpeed = 1400.0f;
	UPROPERTY(EditAnywhere, Category = "Throw", meta = (ClampMin = "0.0", Units = "cm/s", ToolTip = "Speed limit for player aim assistance when reaching the target or clearing an obstruction."))
	float MaxAimAssistThrowSpeed = 1550.0f;
	UPROPERTY(EditAnywhere, Category = "Throw", meta = (ClampMin = "0.0", Units = "cm", ToolTip = "Maximum rise above the ordinary arc's first obstruction. Zero disables assisted lobs."))
	float MaxThrowLobHeight = 300.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Throw")
	bool bAssistTargetRange = true;
	UPROPERTY(EditAnywhere, Category = "Throw", meta = (ClampMin = "0.0", Units = "cm"))
	float ThrowReleaseClearance = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Throw", meta = (ClampMin = "0.0", Units = "cm"))
	float ThrowMaxReleaseAdjustment = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Throw", meta = (ClampMin = "0.0"))
	float ThrowUpwardBias = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup")
	FName GripSocket = TEXT("Grip");

private:
	friend class AStagePhysicsActor;
	friend class UStageMemberComponent;
	bool BeginCatch(class AStagePhysicsActor& Prop, AActor& Source, FDelegateHandle RequestId);
	bool TransferCarriedPropTo(UPhysicsManipulationComponent& Receiver);
	UFUNCTION()
	void UpdateStagePropReadiness();

	UPROPERTY(EditAnywhere, Category = "Stage Props", meta = (AllowPrivateAccess))
	bool bAcceptStageProps = false;
	bool bLastPropReady = false;
	bool bPropPlayEnded = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<USceneComponent> CarryPoint;

	UPROPERTY(Transient)
	TWeakObjectPtr<UPrimitiveComponent> ManipulatedComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> ManipulatedActor;

	EPhysicsInteractionType ActiveType = EPhysicsInteractionType::None;
	ECollisionEnabled::Type PreviousCollision = ECollisionEnabled::QueryAndPhysics;
	bool bWasSimulatingPhysics = false;
	TWeakObjectPtr<class ACharacter> DragCharacter;
	FName DragBoneName;
	FVector DragLocalHands[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector DragLocalGripNormal = FVector::ZeroVector;
	float DragTargetYaw = 0.0f;
	float DragMass = 0.0f;
	float DragRestDistance = 0.0f;
	float DragReach = 0.0f;
	float DragEffort = 0.0f;
	float SavedDragAngularDamping = 0.0f;
	float AppliedDragAngularDamping = 0.0f;
	bool bSavedOrientToMovement = false;
	bool bSavedControllerDesiredRotation = false;
	bool bSavedControllerYaw = false;
	FVector LocalGripLocation = FVector::ZeroVector;
	FVector GrabLocation = FVector::ZeroVector;
	FVector LocalCarryCenter = FVector::ZeroVector;
	struct FThrowAim
	{
		FVector Direction = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		FVector SurfaceNormal = FVector::UpVector;
		FVector ViewDirection = FVector::ZeroVector;
		bool bHasTarget = false;
	};
	FThrowAim ThrowAim;
	TWeakObjectPtr<class UAnimInstance> PickupInstance;
	TWeakObjectPtr<class UAnimMontage> PickupMontage;
	TWeakObjectPtr<AActor> CatchSource;
	FTransform CatchStartTransform;
	double CatchStartedAt = -1.0;
	FDelegateHandle CatchRequestId;
	bool IsCatchRequestActive() const;
	float CatchReachTime = 0.0f;
	bool bPickupPending = false;
	bool bCarryAttached = false;

	bool AttachCarriedObject();
	void ReserveCarriedObject(UPrimitiveComponent& Component);
	void WatchPickupPlayback(UAnimInstance& Instance, UAnimMontage& Montage);
	void CompletePickup();
	void UpdateCatch();
	void BeginDrag(const FHitResult& Hit);
	void SetDragGrip(const FVector& GripPoint);
	void UpdateDrag(float DeltaTime);
	void CancelManipulation();
	FTransform GetDragFrame() const;
	void ClearPickupPlayback(bool bStopMontage = false);
	struct FThrowRelease
	{
		FVector Adjustment = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
	};

	FThrowRelease PlanThrowRelease(UPrimitiveComponent& Component, float HoldDuration, TArray<FVector>* Path = nullptr, FHitResult* Hit = nullptr,
	    bool bDrawDebug = false, bool* bOutBlocked = nullptr, bool* bOutUsesHighArc = nullptr) const;

	FVector CalculateThrowVelocity(
	    const UPrimitiveComponent& Component, const FThrowAim& Aim, const FVector& Center, const FVector& Start, float HoldDuration, double SweepRadius,
	    FVector& OutTarget, float& OutLobSpeedLimit) const;
	FVector ResolveThrowVelocity(UPrimitiveComponent& Component, const FThrowAim& Aim, const FVector& Center, const FVector& Start, float HoldDuration,
	    TArray<FVector>* Path = nullptr, FHitResult* OutHit = nullptr, bool bDrawDebug = false, bool* bOutBlocked = nullptr,
	    bool* bOutUsesHighArc = nullptr) const;
	FVector TraceThrowPath(const UPrimitiveComponent& Component, const FVector& Start, const FVector& Velocity, double SweepRadius,
	    const FCollisionQueryParams& Query, TArray<FVector>* Path, FHitResult& Hit, bool bDrawDebug) const;
	FVector GetThrowReleaseAdjustment(const UPrimitiveComponent& Component, const FVector& Start) const;

	UFUNCTION()
	void OnPickupNotify(FName Name, const struct FBranchingPointNotifyPayload& Payload);

	UFUNCTION()
	void OnPickupMontageEnded(class UAnimMontage* Montage, bool bInterrupted);

	UFUNCTION()
	void OnManipulatedActorEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
};
