// Fill out your copyright notice in the Description page of Project Settings.

#include "Components/Physics/PhysicalMontageComponent.h"
#include "Components/Physics/DollPhysicsComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/StageShiftAnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Physics/PhysicsActor.h"
#include "TimerManager.h"

namespace
{
	const FName PelvisBone(TEXT("pelvis"));
	const FName ChestBone(TEXT("spine_03"));
	const FName HeadBone(TEXT("head"));
	const FName DiveMontageName(TEXT("Jump"));
	const FName RagdollProfile(TEXT("Ragdoll"));
	constexpr float RecoveryRetryInterval = 0.2f;
	constexpr double RecoveryPropBypassDelay = 3.5;
	constexpr double PlayerDiveRecoveryTimeout = 2.5;
	constexpr float ShortcutRecoveryDelay = 0.24f;
	constexpr float ShortcutRecoveryPlayRate = 1.65f;

	bool FindRecoveryLocation(const UCapsuleComponent& Capsule, const UCharacterMovementComponent& Movement, float Clearance, const FVector& GroundProbe,
	    FVector& Location, const UPrimitiveComponent* IgnoredComponent = nullptr, TArray<AStagePhysicsActor*>* BypassedProps = nullptr)
	{
		const float Radius = Capsule.GetScaledCapsuleRadius() + FMath::Max(0.0f, Clearance);
		const float HalfHeight = FMath::Max(Capsule.GetScaledCapsuleHalfHeight(), Radius);
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(PhysicalMontageRecovery), false, Capsule.GetOwner());
		Query.AddIgnoredComponent(IgnoredComponent);
		FCollisionResponseParams Responses(Capsule.GetCollisionResponseToChannels());
		// Recovery needs room for the body, including props the walking capsule ignores.
		Responses.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Block);
		const FVector Start = GroundProbe + FVector::UpVector * (HalfHeight + 20.0f);
		const FVector End = GroundProbe + FVector::UpVector * (HalfHeight - FMath::Max(200.0f, HalfHeight * 2.0f));

		const UWorld* World = Capsule.GetWorld();
		const ECollisionChannel Channel = Capsule.GetCollisionObjectType();
		AActor* Blocker = nullptr;
		const auto TestLocation = [&]()
		{
			Blocker = nullptr;
			FHitResult Hit;
			if (!World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Channel, Shape, Query, Responses)) return false;
			if (Hit.bStartPenetrating || !Movement.IsWalkable(Hit) || !Hit.GetComponent() || Hit.GetComponent()->IsSimulatingPhysics(Hit.BoneName)
			    || !Hit.GetComponent()->CanCharacterStepUp(Cast<APawn>(Capsule.GetOwner())))
			{
				Blocker = Hit.GetActor();
				return false;
			}
			const float Footprint = Radius * 0.75f;
			const float SupportDepth = FMath::Max(8.0f, Footprint * FMath::Tan(FMath::DegreesToRadians(Movement.GetWalkableFloorAngle())));
			const float GroundZ = Hit.Location.Z - HalfHeight;
			for (const FVector& Offset : {FVector(Footprint, 0.0, 0.0), FVector(-Footprint, 0.0, 0.0), FVector(0.0, Footprint, 0.0), FVector(0.0, -Footprint, 0.0)})
			{
				const FVector Support(GroundProbe.X + Offset.X, GroundProbe.Y + Offset.Y, GroundZ);
				FHitResult SupportHit;
				if (!World->LineTraceSingleByChannel(SupportHit, Support + FVector::UpVector * (SupportDepth + 2.0f),
				        Support - FVector::UpVector * (SupportDepth + 2.0f), Channel, Query, Responses)
				    || SupportHit.bStartPenetrating || !Movement.IsWalkable(SupportHit) || !SupportHit.GetComponent()
				    || SupportHit.GetComponent()->IsSimulatingPhysics(SupportHit.BoneName))
				{
					Blocker = SupportHit.GetActor();
					return false;
				}
			}
			const FVector Candidate = Hit.Location + FVector::UpVector * 2.0f;
			if (World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, Channel, Shape, Query, Responses))
			{
				if (BypassedProps)
				{
					TArray<FOverlapResult> Overlaps;
					World->OverlapMultiByChannel(Overlaps, Candidate, FQuat::Identity, Channel, Shape, Query, Responses);
					for (const FOverlapResult& Overlap : Overlaps)
						if (Overlap.bBlockingHit)
						{
							Blocker = Overlap.GetActor();
							break;
						}
				}
				return false;
			}
			Location = Candidate - FVector::UpVector * (HalfHeight - Capsule.GetScaledCapsuleHalfHeight());
			return true;
		};

		while (!TestLocation())
		{
			auto* Prop = Cast<AStagePhysicsActor>(Blocker);
			if (!BypassedProps || !IsValid(Prop) || !Prop->GetStaticMeshComponent()->IsSimulatingPhysics() || BypassedProps->Contains(Prop)) return false;
			Query.AddIgnoredActor(Prop);
			BypassedProps->Add(Prop);
		}
		return true;
	}
}

void UPhysicalMontageComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	USkeletalMeshComponent* Mesh = GetSkeletalMesh();
	if (!bIsSimActive || !bHasRecoveryTarget || !Mesh) return;

	const FBodyInstance* Body = Mesh->GetBodyInstance(PelvisBone);
	if (!Body || !Body->IsValidBodyInstance()) return;
	const FVector Offset = (RecoveryTarget - Body->GetUnrealWorldTransform().GetLocation()) * FVector(1.0, 1.0, 0.0);
	const FVector Velocity = Mesh->GetPhysicsLinearVelocity(PelvisBone) * FVector(1.0, 1.0, 0.0);
	if (Velocity.SizeSquared() > FMath::Square(FMath::Max(0.0f, RecoveryMaxBodySpeed))) return;
	const FVector DesiredVelocity = Offset.GetSafeNormal() * FMath::Max(0.0f, RecoveryMoveSpeed);
	const FVector Acceleration = ((DesiredVelocity - Velocity) * 20.0f).GetClampedToMaxSize(700.0f);
	Mesh->AddForceToAllBodiesBelow(Acceleration, PelvisBone, true, true);
}

FPhysicalMontageSettings::FPhysicalMontageSettings()
{
	PhysicalAnimationData.bIsLocalSimulation = true;
	PhysicalAnimationData.OrientationStrength = 2000.0f;
	PhysicalAnimationData.AngularVelocityStrength = 100.0f;
}

UPhysicalMontageComponent::UPhysicalMontageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPhysicalMontageComponent::PostLoad()
{
	Super::PostLoad();
}

void UPhysicalMontageComponent::BeginPlay()
{
	Super::BeginPlay();

	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
	if (!Mesh) return;

	SetSkeletalMeshComponent(Mesh);
	Mesh->SetAllBodiesBelowPhysicsBlendWeight(PelvisBone, 0.0f);
	Mesh->OnComponentHit.AddUniqueDynamic(this, &ThisClass::OnFallFloorContact);
}

void UPhysicalMontageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USkeletalMeshComponent* Mesh = GetSkeletalMesh())
		Mesh->OnComponentHit.RemoveDynamic(this, &ThisClass::OnFallFloorContact);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LaunchTimerHandle);
		World->GetTimerManager().ClearTimer(ActivationTimerHandle);
		World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UPhysicalMontageComponent::StartPhysicsMontage(FName MontageName)
{
	if (const AActor* Owner = GetOwner())
	{
		StartPhysicsMontage(MontageName, Owner->GetVelocity());
	}
}

void UPhysicalMontageComponent::StartPhysicsMontage(FName MontageName, const FVector& InitialVelocity, const FVector& LaunchDirection)
{
	if (const FPhysicalMontageSettings* Settings = MontageSettings.Find(MontageName))
	{
		FPhysicalAnimationInput Input;
		Input.InitialVelocity = InitialVelocity;
		Input.LaunchDirection = LaunchDirection;
		BeginPhysicsAnimation(*Settings, Input, MontageName);
	}
}

bool UPhysicalMontageComponent::PlayPhysicsAnimation(const FPhysicalMontageSettings& Settings, const FPhysicalAnimationInput& Input)
{
	return BeginPhysicsAnimation(Settings, Input, NAME_None);
}

bool UPhysicalMontageComponent::StayDown(UAnimMontage* FallMontage, const FVector& PushDirection)
{
	if (!GetWorld()) return false;
	if (IsStayingDown()) return true;
	bStayDown = true;
	bHasRecoveryTarget = false;
	GetWorld()->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	if (bMeshCollisionSaved)
	{
		if (bIsSimActive) SetStrengthMultiplyer(0.0f);
		return true;
	}

	// An ongoing get-up can be replaced by the new fall without queuing another recovery.
	const bool bWasRecovering = bIsRecovering;
	bIsRecovering = false;
	FPhysicalMontageSettings Settings;
	Settings.Montage = FallMontage;
	Settings.bAllowWithoutAnimation = true;
	Settings.bApplyLaunchVelocity = false;
	Settings.StrengthMultiplier = 0.0f;
	Settings.PhysicsActivationDelay = FallMontage ? 0.15f : 0.0f;
	FPhysicalAnimationInput Input;
	if (const AActor* Owner = GetOwner()) Input.InitialVelocity = Owner->GetVelocity();
	Input.InitialVelocity += PushDirection.GetSafeNormal2D() * 85.0f;
	if (BeginPhysicsAnimation(Settings, Input, NAME_None) && IsStayingDown()) return true;
	bStayDown = false;
	bIsRecovering = bWasRecovering;
	return false;
}

void UPhysicalMontageComponent::EndStageFall()
{
	if (!bStayDown) return;
	bStayDown = false;
	if (bIsSimActive && GetWorld()) GetWorld()->GetTimerManager().SetTimer(RecoveryTimerHandle, this, &ThisClass::RestorePhysics, 0.1f, false);
}

bool UPhysicalMontageComponent::RedirectPhysicsMontage(const FTransform& Link, const FVector& ExitFloor, const FVector& ExitForward,
    const UPrimitiveComponent* HeldComponent)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = GetSkeletalMesh();
	if (!Character || !Mesh || !bMeshCollisionSaved || bStayDown || ExitForward.IsNearlyZero()) return false;

	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	const FRotator Rotation = Link.TransformRotation(Character->GetActorQuat()).Rotator();
	FVector AnchorVelocity = Movement->Velocity;
	FVector Anchor = Character->GetActorLocation();
	struct FBodyPose
	{
		FBodyInstance* Body;
		FTransform Transform;
		FVector Velocity;
		FVector AngularVelocity;
	};
	TArray<FBodyPose, TInlineAllocator<24>> Pose;
	if (bIsSimActive)
	{
		const UPhysicsAsset* Asset = Mesh->GetPhysicsAsset();
		const FBodyInstance* Pelvis = Mesh->GetBodyInstance(PelvisBone);
		if (!Asset || !Pelvis || !Pelvis->IsValidBodyInstance()) return false;
		Mesh->HandleExistingParallelEvaluationTask(true, true);
		Anchor = Pelvis->GetUnrealWorldTransform().GetLocation();
		AnchorVelocity = Pelvis->GetUnrealWorldVelocity();
		for (const USkeletalBodySetup* Setup : Asset->SkeletalBodySetups)
		{
			FBodyInstance* Body = Setup ? Mesh->GetBodyInstance(Setup->BoneName) : nullptr;
			if (Body && Body->IsInstanceSimulatingPhysics())
				Pose.Add({Body, Body->GetUnrealWorldTransform(), Body->GetUnrealWorldVelocity(), Body->GetUnrealWorldAngularVelocityInRadians()});
		}
	}

	const FVector MappedAnchor = Link.TransformPositionNoScale(Anchor);
	const FVector MappedVelocity = Link.TransformVectorNoScale(AnchorVelocity);
	// The head can reach the opening after the capsule has already glanced off the frame.
	const double ForwardSpeed = FVector::DotProduct(MappedVelocity, ExitForward);
	const double LaunchSpeed = FVector::DotProduct(Link.TransformVectorNoScale(MontageLaunchVelocity), ExitForward);
	const FVector ExitVelocityCorrection = ForwardSpeed < 150.0
	    ? ExitForward * FMath::Max(0.0, FMath::Min(LaunchSpeed, 300.0) - ForwardSpeed)
	    : FVector::ZeroVector;
	for (const float Inset : {80.0f, 40.0f, 0.0f})
	{
		// Nudge outward only as needed for the capsule. Preserve the crossing's sideways offset.
		const double Push = FMath::Max(0.0, FVector::DotProduct(ExitFloor - MappedAnchor, ExitForward) - Inset);
		const FVector MappedLocation = MappedAnchor + ExitForward * Push;
		const FVector FloorProbe(MappedLocation.X, MappedLocation.Y, ExitFloor.Z);
		FVector StandingLocation;
		if (!FindRecoveryLocation(*Capsule, *Movement, 0.0f, FloorProbe, StandingLocation, HeldComponent)) continue;
		FVector CapsuleLocation = StandingLocation;
		if (!bIsSimActive) CapsuleLocation.Z = FMath::Max(CapsuleLocation.Z, MappedLocation.Z);
		if (!Character->TeleportTo(CapsuleLocation, Rotation)) continue;

		bQuickRecovery = true;
		if (bIsSimActive)
		{
			const double FloorZ = StandingLocation.Z - Capsule->GetScaledCapsuleHalfHeight();
			const double Lift = FMath::Max(0.0, FloorZ + 25.0 - MappedLocation.Z);
			const FVector Clearance = ExitForward * Push + FVector::UpVector * Lift + Character->GetActorLocation() - CapsuleLocation;
			for (const FBodyPose& Bone : Pose)
			{
				FTransform Transform = Bone.Transform;
				Transform.SetLocation(Link.TransformPositionNoScale(Transform.GetLocation()) + Clearance);
				Transform.SetRotation(Link.TransformRotation(Transform.GetRotation()));
				Bone.Body->SetBodyTransform(Transform, ETeleportType::TeleportPhysics);
				Bone.Body->SetLinearVelocity(Link.TransformVectorNoScale(Bone.Velocity) + ExitVelocityCorrection, false);
				Bone.Body->SetAngularVelocityInRadians(Link.TransformVectorNoScale(Bone.AngularVelocity), false);
			}
			Movement->DisableMovement();
			bHasRecoveryTarget = false;
			GetWorld()->GetTimerManager().SetTimer(RecoveryTimerHandle, this, &ThisClass::RestorePhysics, ShortcutRecoveryDelay, false);
		}
		else
		{
			Movement->SetMovementMode(MOVE_Falling);
			Movement->Velocity = MappedVelocity + ExitVelocityCorrection;
		}
		return true;
	}
	return false;
}

bool UPhysicalMontageComponent::BeginPhysicsAnimation(const FPhysicalMontageSettings& Settings, const FPhysicalAnimationInput& Input, FName ActionName)
{
	if (IsPhysicsMontageActive() || !PreparePhysics(Settings, Input, ActionName)) return false;
	OnPhysicsAnimationStarted.Broadcast();
	OnPhysAnimStarted.Broadcast();

	if (ActiveSettings.bApplyLaunchVelocity && ActiveSettings.LaunchDelay > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(LaunchTimerHandle, this, &ThisClass::LaunchMontage, ActiveSettings.LaunchDelay, false);
	}
	else if (ActiveSettings.bApplyLaunchVelocity)
	{
		LaunchMontage();
	}

	const float ActivationDelay = FMath::Max(ActiveSettings.bApplyLaunchVelocity ? ActiveSettings.LaunchDelay : 0.0f, ActiveSettings.PhysicsActivationDelay);
	if (ActivationDelay > 0.0f)
	{
		FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &ThisClass::ActivatePhysics, ActionName);
		GetWorld()->GetTimerManager().SetTimer(ActivationTimerHandle, Delegate, ActivationDelay, false);
	}
	else
	{
		ActivatePhysics(ActionName);
	}
	return true;
}

bool UPhysicalMontageComponent::PreparePhysics(const FPhysicalMontageSettings& Settings, const FPhysicalAnimationInput& Input, FName ActionName)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = GetSkeletalMesh();
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	const UPhysicsAsset* Asset = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
	if (!Character || !AnimInstance || !Asset || Asset->FindBodyIndex(PelvisBone) == INDEX_NONE) return false;
	if (!Settings.Montage && !Settings.bAllowWithoutAnimation) return false;
	if (Settings.Montage && AnimInstance->Montage_Play(Settings.Montage) <= 0.0f) return false;

	ActiveSettings = Settings;
	bHasRecoveryTarget = false;
	RecoveryBlockedSince = -1.0;
	PreDiveFloorProbe.Reset();
	if (ActionName == DiveMontageName && Character->IsPlayerControlled() && Character->GetCharacterMovement()->IsMovingOnGround())
	{
		const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
		PreDiveFloorProbe = Capsule->GetComponentLocation() - FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
	}
	bQuickRecovery = false;
	bAwaitingFallImpact = FallImpactSound && ActionName != DiveMontageName;
	ActiveInput = Input;
	if (!Settings.Montage) ActiveSettings.StrengthMultiplier = 0.0f;
	ActiveMontageName = ActionName;
	const FVector Direction = Input.LaunchDirection.GetSafeNormal2D();
	FVector InheritedVelocity = Input.InitialVelocity;
	if (!Direction.IsNearlyZero())
	{
		Character->SetActorRotation(Direction.Rotation());
		InheritedVelocity = Direction * Input.InitialVelocity.Size2D() + FVector::UpVector * Input.InitialVelocity.Z;
	}
	MontageLaunchVelocity = InheritedVelocity * ActiveSettings.InheritedVelocityScale + Character->GetActorRotation().RotateVector(ActiveSettings.LaunchVelocity);
	SavedCapsulePhysicsBodyResponse = Character->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_PhysicsBody);
	CurrentCollisionProfile = Mesh->GetCollisionProfileName();
	CurrentCollisionEnabled = Mesh->GetCollisionEnabled();
	CurrentCollisionObjectType = Mesh->GetCollisionObjectType();
	CurrentCollisionResponses = Mesh->GetCollisionResponseToChannels();
	bMeshCollisionSaved = true;
	return true;
}

void UPhysicalMontageComponent::LaunchMontage()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !bMeshCollisionSaved || bIsSimActive || !ActiveSettings.bApplyLaunchVelocity) return;

	GetWorld()->GetTimerManager().ClearTimer(LaunchTimerHandle);

	Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	Character->LaunchCharacter(MontageLaunchVelocity, true, true);
}

void UPhysicalMontageComponent::ActivatePhysics(FName MontageName)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = GetSkeletalMesh();
	if (!Character || !Mesh || bIsSimActive || bIsRecovering) return;
	if (!bMeshCollisionSaved)
	{
		const FPhysicalMontageSettings* Settings = MontageSettings.Find(MontageName);
		FPhysicalAnimationInput Input;
		Input.InitialVelocity = Character->GetVelocity();
		if (!Settings || !PreparePhysics(*Settings, Input, MontageName)) return;
		OnPhysicsAnimationStarted.Broadcast();
		LaunchMontage();
	}
	if (MontageName != ActiveMontageName) return;
	if (GetWorld()->GetTimerManager().IsTimerActive(LaunchTimerHandle))
	{
		LaunchMontage();
	}

	GetWorld()->GetTimerManager().ClearTimer(ActivationTimerHandle);
	const bool bPreserveSimulation = ActiveSettings.SimulationHandoff == EPhysicsSimulationHandoff::PreserveSimulation && Mesh->IsSimulatingPhysics(PelvisBone);
	if (UDollPhysicsComponent* Doll = Character->FindComponentByClass<UDollPhysicsComponent>())
	{
		Doll->SuspendForRagdoll();
	}
	Mesh->HandleExistingParallelEvaluationTask(true, true);
	Mesh->SetCollisionProfileName(RagdollProfile);
	Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	const FBodyInstance* Pelvis = Mesh->GetBodyInstance(PelvisBone);
	if (!Pelvis || !Pelvis->IsValidBodyInstance())
	{
		RestoreMeshCollision();
		return;
	}

	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();

	if (ActiveSettings.bApplyLaunchVelocity) Movement->HandlePendingLaunch();
	const FVector InitialVelocity = ActiveSettings.bApplyLaunchVelocity ? Movement->Velocity : ActiveInput.InitialVelocity;
	MeshRelativeTransform = Mesh->GetRelativeTransform();
	SavedStrength = StrengthMultiplyer;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();

	ApplyPhysicalAnimationSettingsBelow(PelvisBone, ActiveSettings.PhysicalAnimationData, false);

	FPhysicalAnimationData PelvisDrive = ActiveSettings.PhysicalAnimationData;
	PelvisDrive.bIsLocalSimulation = false;
	PelvisDrive.PositionStrength = 0.0f;
	PelvisDrive.VelocityStrength = 0.0f;
	PelvisDrive.OrientationStrength *= ActiveSettings.RootAngularStrengthMultiplier;
	PelvisDrive.AngularVelocityStrength *= ActiveSettings.RootAngularStrengthMultiplier;

	ApplyPhysicalAnimationSettings(PelvisBone, PelvisDrive);

	SetStrengthMultiplyer(ActiveSettings.StrengthMultiplier);

	if (!bPreserveSimulation)
	{
		Mesh->UpdateKinematicBonesToAnim(Mesh->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics, false, EAllowKinematicDeferral::DisallowDeferral);
	}
	Mesh->SetAllBodiesBelowSimulatePhysics(PelvisBone, true, true);
	Mesh->SetAllBodiesBelowPhysicsBlendWeight(PelvisBone, ActiveSettings.PhysicsBlendWeight);
	if (!bPreserveSimulation)
	{
		if (!ActiveInput.InitialPoseRotation.IsNearlyZero())
		{
			// Rotate the ragdoll together while keeping the character capsule upright for recovery.
			const FQuat Facing = Character->GetActorQuat();
			const FQuat PoseRotation = Facing * ActiveInput.InitialPoseRotation.Quaternion() * Facing.Inverse();
			const FVector Pivot = Pelvis->GetUnrealWorldTransform().GetLocation();
			Mesh->ForEachBodyBelow(PelvisBone, true, false, [&](FBodyInstance* Body)
			{
				if (!Body->IsInstanceSimulatingPhysics()) return;
				FTransform Transform = Body->GetUnrealWorldTransform();
				Transform.SetLocation(Pivot + PoseRotation.RotateVector(Transform.GetLocation() - Pivot));
				Transform.SetRotation(PoseRotation * Transform.GetRotation());
				Body->SetBodyTransform(Transform, ETeleportType::ResetPhysics);
			});
		}
		Mesh->SetAllPhysicsLinearVelocity(InitialVelocity);
	}
	if (!ActiveInput.Impulse.IsNearlyZero())
	{
		Mesh->AddImpulseAtLocation(ActiveInput.Impulse, ActiveInput.ImpulseLocation, ActiveInput.ImpulseBone);
	}
	bIsSimActive = true;
	if (FallSound && !FallImpactSound && MontageName != DiveMontageName)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FallSound, Mesh->GetSocketLocation(PelvisBone));
	}

	if (!bStayDown)
		GetWorld()->GetTimerManager().SetTimer(RecoveryTimerHandle, this, &ThisClass::RestorePhysics,
		    bQuickRecovery ? ShortcutRecoveryDelay : FMath::Max(ActiveSettings.TimeToRecovery, 0.1f), false);
}

void UPhysicalMontageComponent::OnFallFloorContact(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
    FVector NormalImpulse, const FHitResult& Hit)
{
	if (!bAwaitingFallImpact || !bIsSimActive || !FallImpactSound || !OtherComponent || OtherActor == GetOwner()
	    || OtherComponent->IsSimulatingPhysics(Hit.BoneName) || FVector::DotProduct(NormalImpulse, Hit.ImpactNormal) <= UE_SMALL_NUMBER)
		return;

	const FName Bone = Hit.MyBoneName;
	if (Bone != PelvisBone && Bone != ChestBone && Bone != HeadBone) return;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetCharacterMovement()->IsWalkable(Hit)) return;

	bAwaitingFallImpact = false;
	UGameplayStatics::PlaySoundAtLocation(this, FallImpactSound, Hit.ImpactPoint);
}

void UPhysicalMontageComponent::RestorePhysics()
{
	if (bStayDown) return;
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = GetSkeletalMesh();
	if (!Character || !Mesh || !bIsSimActive) return;

	UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	const FBodyInstance* Pelvis = Mesh->GetBodyInstance(PelvisBone);
	const FVector PelvisLocation = Pelvis ? Pelvis->GetUnrealWorldTransform().GetLocation() : Mesh->GetBoneLocation(PelvisBone);
	FVector RecoveryLocation;
	const double Now = GetWorld()->GetTimeSeconds();
	if (RecoveryBlockedSince < 0.0) RecoveryBlockedSince = Now;
	TArray<AStagePhysicsActor*> BypassedProps;
	const bool bCanBypassProps = Now - RecoveryBlockedSince >= RecoveryPropBypassDelay;

	const bool bCurrentLocationClear = FindRecoveryLocation(*Capsule, *Movement, RecoveryClearance, PelvisLocation, RecoveryLocation, nullptr,
	    bCanBypassProps ? &BypassedProps : nullptr);
	if (bCurrentLocationClear)
		for (AStagePhysicsActor* Prop : BypassedProps) Prop->IgnoreCharacterUntilClear(*Character);
	const float FloorHeight = bCurrentLocationClear ? RecoveryLocation.Z - Capsule->GetScaledCapsuleHalfHeight() : 0.0f;
	bool bOnFloor = bCurrentLocationClear && PelvisLocation.Z - FloorHeight <= Capsule->GetScaledCapsuleHalfHeight();
	const bool bDiveTimedOut = PreDiveFloorProbe.IsSet() && Now - RecoveryBlockedSince >= PlayerDiveRecoveryTimeout;
	bHasRecoveryTarget = false;
	if (!bCurrentLocationClear)
	{
		const float Step = FMath::Max(Capsule->GetScaledCapsuleRadius(), 25.0f);
		FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
		Responses.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Block);
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(PhysicalMontageRecoveryPath), false, Character);
		for (float Radius = Step; Radius <= RecoverySearchRadius && !bHasRecoveryTarget; Radius += Step)
		{
			for (int32 Direction = 0; Direction < 12 && !bHasRecoveryTarget; ++Direction)
			{
				const float Angle = FMath::DegreesToRadians(Direction * 30.0f);
				const FVector Offset(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0);
				FVector Candidate;
				if (!FindRecoveryLocation(*Capsule, *Movement, RecoveryClearance, PelvisLocation + Offset, Candidate)) continue;
				if (Candidate.Z - Capsule->GetScaledCapsuleHalfHeight() >= PelvisLocation.Z) continue;
				const FVector PathStart = PelvisLocation + FVector::UpVector * 10.0f;
				const FVector PathEnd(Candidate.X, Candidate.Y, PathStart.Z);
				if (GetWorld()->LineTraceTestByChannel(PathStart, PathEnd, Capsule->GetCollisionObjectType(), Query, Responses)) continue;
				RecoveryTarget = Candidate;
				bHasRecoveryTarget = true;
			}
		}
	}
	// If the ragdoll cannot slide clear, stand at a freshly validated floor location.
	// Do not teleport to a point on the other side of a wall from the radial search.
	if (!bOnFloor && bDiveTimedOut)
	{
		if (bHasRecoveryTarget)
		{
			RecoveryLocation = RecoveryTarget;
			bOnFloor = true;
		}
		else
		{
			bOnFloor = FindRecoveryLocation(*Capsule, *Movement, RecoveryClearance, PreDiveFloorProbe.GetValue(), RecoveryLocation);
		}
		if (bOnFloor) bHasRecoveryTarget = false;
	}
	if (!bOnFloor)
	{
		GetWorld()->GetTimerManager().SetTimer(RecoveryTimerHandle, this, &ThisClass::RestorePhysics, RecoveryRetryInterval, false);
		return;
	}

	Mesh->HandleExistingParallelEvaluationTask(true, true);
	UAnimInstance* AnimInstance = Mesh->GetAnimInstance();
	UStageShiftAnimInstance* StageAnimInstance = Cast<UStageShiftAnimInstance>(AnimInstance);
	const FTransform PreviousMeshTransform = Mesh->GetComponentTransform();
	FPoseSnapshot RagdollPose;
	if (StageAnimInstance)
	{
		StageAnimInstance->SnapshotPose(RagdollPose);
	}

	const FPhysicsRecoverySelection Selection = RecoverySelector.IsBound() ? RecoverySelector.Execute(Mesh) : FPhysicsRecoverySelection();
	// A blocked get-up can re-enter simulation. After the deadline, avoid another
	// montage retry once a valid standing location is found.
	UAnimMontage* SelectedRecovery = bDiveTimedOut ? nullptr : (Selection.Montage ? Selection.Montage : RecoveryMontage.Get());
	FRotator RecoveryRotation = Capsule->GetComponentRotation();
	if (SelectedRecovery)
	{
		if (!Selection.FacingDirection.IsNearlyZero())
		{
			RecoveryRotation.Yaw = Selection.FacingDirection.Rotation().Yaw;
		}
	}

	GetWorld()->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	Mesh->SetAllBodiesBelowSimulatePhysics(PelvisBone, false, true);
	Mesh->SetAllBodiesBelowPhysicsBlendWeight(PelvisBone, 0.0f);
	SetStrengthMultiplyer(SavedStrength);
	Capsule->SetWorldLocationAndRotation(RecoveryLocation, RecoveryRotation, false, nullptr, ETeleportType::TeleportPhysics);
	Mesh->SetRelativeTransform(MeshRelativeTransform, false, nullptr, ETeleportType::TeleportPhysics);
	RestoreMeshCollision();

	bIsSimActive = false;
	if (const UDollPhysicsComponent* Doll = Character->FindComponentByClass<UDollPhysicsComponent>(); Doll && Doll->bEnabled)
	{
		// The get-up montage is kinematic. Restore physical collision when the doll drives resume.
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	const bool bHasPoseBlend = StageAnimInstance && StageAnimInstance->BlendFromRagdollPose(MoveTemp(RagdollPose), PreviousMeshTransform, RecoveryPoseBlendTime);
	if (AnimInstance && SelectedRecovery)
	{
		FAlphaBlendArgs BlendIn = SelectedRecovery->GetBlendInArgs();
		if (bHasPoseBlend)
		{
			BlendIn.BlendTime = 0.0f;
		}
		const float PlayRate = bQuickRecovery ? ShortcutRecoveryPlayRate : FMath::Max(ActiveSettings.RecoveryPlayRate, 0.1f);
		if (AnimInstance->Montage_PlayWithBlendIn(SelectedRecovery, BlendIn, PlayRate) > 0.0f)
		{
			bIsRecovering = true;
			FOnMontageEnded EndDelegate;
			EndDelegate.BindUObject(this, &ThisClass::OnRecoveryMontageEnded);
			AnimInstance->Montage_SetEndDelegate(EndDelegate, SelectedRecovery);
		}
	}
	if (!bIsRecovering)
	{
		if (SelectedRecovery)
		{
			RetryRecovery();
			return;
		}
		if (AnimInstance && ActiveSettings.Montage)
		{
			AnimInstance->Montage_Stop(0.0f, ActiveSettings.Montage);
		}
		Movement->SetMovementMode(MOVE_Walking);
	}
	if (bHasPoseBlend)
	{
		// Publish the snapshot with the get-up montage already selected as its target.
		Mesh->TickAnimation(0.0f, false);
		Mesh->RefreshBoneTransforms(nullptr);
		Mesh->RefreshFollowerComponents();
	}
	if (!bIsRecovering) OnRecoveryEnded.Broadcast();
}

void UPhysicalMontageComponent::OnRecoveryMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bIsRecovering) return;

	bIsRecovering = false;
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		FVector Location;
		const FVector Feet = Capsule->GetComponentLocation() - FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
		TArray<AStagePhysicsActor*> BypassedProps;
		const bool bCanBypassProps = RecoveryBlockedSince >= 0.0 && GetWorld()->GetTimeSeconds() - RecoveryBlockedSince >= RecoveryPropBypassDelay;
		const bool bSafe = FindRecoveryLocation(*Capsule, *Movement, RecoveryClearance, Feet, Location, nullptr, bCanBypassProps ? &BypassedProps : nullptr)
		    && FMath::Abs(Location.Z - Capsule->GetComponentLocation().Z) <= 5.0f;
		if (bInterrupted || !bSafe)
		{
			RetryRecovery();
			return;
		}
		for (AStagePhysicsActor* Prop : BypassedProps) Prop->IgnoreCharacterUntilClear(*Character);

		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		OnRecoveryEnded.Broadcast();
	}
}

void UPhysicalMontageComponent::RetryRecovery()
{
	// Re-enter simulation from the evaluated get-up pose without replaying the fall.
	bMeshCollisionSaved = true;
	ActiveInput = {};
	ActiveSettings.bApplyLaunchVelocity = false;
	ActiveMontageName = NAME_None;
	ActivatePhysics(NAME_None);
	if (bIsSimActive)
	{
		GetWorld()->GetTimerManager().SetTimer(RecoveryTimerHandle, this, &ThisClass::RestorePhysics, RecoveryRetryInterval, false);
	}
}

void UPhysicalMontageComponent::RestoreMeshCollision()
{
	bAwaitingFallImpact = false;
	GetWorld()->GetTimerManager().ClearTimer(LaunchTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(ActivationTimerHandle);
	USkeletalMeshComponent* Mesh = GetSkeletalMesh();
	Mesh->SetCollisionProfileName(CurrentCollisionProfile);
	Mesh->SetCollisionEnabled(CurrentCollisionEnabled);
	Mesh->SetCollisionObjectType(CurrentCollisionObjectType);
	Mesh->SetCollisionResponseToChannels(CurrentCollisionResponses);
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_PhysicsBody, SavedCapsulePhysicsBodyResponse);
	}
	ActiveMontageName = NAME_None;
	bMeshCollisionSaved = false;
}
