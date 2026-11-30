// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "PhysicalMontageComponent.generated.h"

class UAnimMontage;
class USkeletalMeshComponent;

struct FPhysicsRecoverySelection
{
	UAnimMontage* Montage = nullptr;
	FVector FacingDirection = FVector::ZeroVector;
};

DECLARE_DELEGATE_RetVal_OneParam(FPhysicsRecoverySelection, FPhysicsRecoverySelector, const USkeletalMeshComponent*);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPhysAnimStarted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRecoveryEnded);

UENUM(BlueprintType)
enum class EPhysicsSimulationHandoff : uint8
{
	MatchAnimation,
	PreserveSimulation
};

USTRUCT(BlueprintType)

struct STAGESHIFT_API FPhysicalAnimationInput
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector InitialVelocity = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector LaunchDirection = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector Impulse = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector ImpulseLocation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ImpulseBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ToolTip = "Initial rotation of the physical pose around the pelvis, relative to the character."))
	FRotator InitialPoseRotation = FRotator::ZeroRotator;
};

USTRUCT(BlueprintType)

struct STAGESHIFT_API FPhysicalMontageSettings
{
	GENERATED_BODY()

	FPhysicalMontageSettings();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	TObjectPtr<UAnimMontage> Montage = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	bool bAllowWithoutAnimation = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0.0", Units = "s"))
	float LaunchDelay = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0.0", Units = "s"))
	float PhysicsActivationDelay = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (Units = "cm/s"))
	FVector LaunchVelocity = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (ClampMin = "0.0"))
	float InheritedVelocityScale = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	bool bApplyLaunchVelocity = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics")
	EPhysicsSimulationHandoff SimulationHandoff = EPhysicsSimulationHandoff::MatchAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics")
	FPhysicalAnimationData PhysicalAnimationData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics", meta = (ClampMin = "0.0"))
	float StrengthMultiplier = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics",
	    meta = (ClampMin = "0.0",
	        ToolTip = "Scales the root body's angular drive. Zero lets collision momentum determine the body's fall direction while the other joints follow the animation."))
	float RootAngularStrengthMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PhysicsBlendWeight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recovery", meta = (ClampMin = "0.1", Units = "s"))
	float TimeToRecovery = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recovery", meta = (ClampMin = "0.1"))
	float RecoveryPlayRate = 1.0f;
};

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))

class STAGESHIFT_API UPhysicalMontageComponent : public UPhysicalAnimationComponent
{
	GENERATED_BODY()

public:
	UPhysicalMontageComponent();

	virtual void PostLoad() override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "Physics Montage")
	void StartPhysicsMontage(FName MontageName);
	void StartPhysicsMontage(FName MontageName, const FVector& InitialVelocity, const FVector& LaunchDirection = FVector::ZeroVector);
	UFUNCTION(BlueprintCallable, Category = "Physics Montage")
	bool PlayPhysicsAnimation(const FPhysicalMontageSettings& Settings, const FPhysicalAnimationInput& Input);

	FSimpleMulticastDelegate OnPhysicsAnimationStarted;
	FPhysicsRecoverySelector RecoverySelector;

	bool IsPhysicsMontageActive() const { return bMeshCollisionSaved || bIsRecovering; }
	bool IsPlayingPhysicsMontage(FName MontageName) const { return bMeshCollisionSaved && ActiveMontageName == MontageName; }
	bool IsSimulatingPhysicsMontage() const { return bIsSimActive; }
	bool IsStayingDown() const { return bStayDown && (bIsSimActive || bMeshCollisionSaved); }
	bool StayDown(UAnimMontage* FallMontage, const FVector& PushDirection);
	void EndStageFall();
	bool RedirectPhysicsMontage(const FTransform& Link, const FVector& ExitFloor, const FVector& ExitForward, const UPrimitiveComponent* HeldComponent);

	UFUNCTION(BlueprintCallable)
	void ActivatePhysics(FName MontageName);

	UFUNCTION(BlueprintCallable)
	void RestorePhysics();

	UPROPERTY(BlueprintAssignable)
	FOnRecoveryEnded OnRecoveryEnded;

	UPROPERTY(BlueprintAssignable)
	FOnRecoveryEnded OnPhysAnimStarted;

protected:
	UPROPERTY(EditAnywhere, Category = "Audio")
	TObjectPtr<class USoundBase> FallSound;

	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ToolTip = "Plays once on the first solid floor contact during a fall. Replaces the sound played when simulation starts."))
	TObjectPtr<USoundBase> FallImpactSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	TMap<FName, FPhysicalMontageSettings> MontageSettings;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	TObjectPtr<UAnimMontage> RecoveryMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings", meta = (ClampMin = "0.0", Units = "s"))
	float RecoveryPoseBlendTime = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recovery", meta = (ClampMin = "0.0", Units = "cm"))
	float RecoverySearchRadius = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recovery", meta = (ClampMin = "0.0", Units = "cm"))
	float RecoveryClearance = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recovery", meta = (ClampMin = "0.0", Units = "cm/s"))
	float RecoveryMoveSpeed = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recovery", meta = (ClampMin = "0.0", Units = "cm/s"))
	float RecoveryMaxBodySpeed = 60.0f;

private:
	bool BeginPhysicsAnimation(const FPhysicalMontageSettings& Settings, const FPhysicalAnimationInput& Input, FName ActionName);
	bool PreparePhysics(const FPhysicalMontageSettings& Settings, const FPhysicalAnimationInput& Input, FName ActionName);
	void LaunchMontage();
	void RestoreMeshCollision();
	void OnRecoveryMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void RetryRecovery();

	UFUNCTION()
	void OnFallFloorContact(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse,
	    const FHitResult& Hit);

	UPROPERTY()
	FPhysicalAnimationData PhysicalAnimationData;

	UPROPERTY()
	float PhysicsActivationDelay = 0.12f;

	UPROPERTY()
	float TimeToRecovery = 1.0f;

	UPROPERTY(Transient)
	FPhysicalMontageSettings ActiveSettings;
	UPROPERTY(Transient)
	FPhysicalAnimationInput ActiveInput;

	FTimerHandle LaunchTimerHandle;
	FTimerHandle ActivationTimerHandle;
	FTimerHandle RecoveryTimerHandle;
	FTransform MeshRelativeTransform;
	FVector MontageLaunchVelocity = FVector::ZeroVector;
	FVector RecoveryTarget = FVector::ZeroVector;
	TOptional<FVector> PreDiveFloorProbe;
	bool bHasRecoveryTarget = false;
	FName ActiveMontageName;
	FCollisionResponseContainer CurrentCollisionResponses;
	TEnumAsByte<ECollisionChannel> CurrentCollisionObjectType = ECC_Pawn;
	ECollisionResponse SavedCapsulePhysicsBodyResponse = ECR_Ignore;
	float SavedStrength = 1.0f;
	double RecoveryBlockedSince = -1.0;
	bool bMeshCollisionSaved = false;
	FName CurrentCollisionProfile = TEXT("");
	TEnumAsByte<ECollisionEnabled::Type> CurrentCollisionEnabled = ECollisionEnabled::NoCollision;
	bool bIsSimActive = false;
	bool bIsRecovering = false;
	bool bStayDown = false;
	bool bQuickRecovery = false;
	bool bAwaitingFallImpact = false;
};
