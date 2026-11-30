#include "Stage/Environment/StageCurtainCall.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/Interaction/InteractionComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/Physics/DollPhysicsComponent.h"
#include "Components/Physics/PhysicalMontageComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/StageShiftCharacter.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Physics/PhysicsManipulationComponent.h"
#include "Stage/Environment/StageAudience.h"
#include "Stage/Environment/StageCurtainRail.h"

namespace
{
	constexpr int32 PropCapacity = 16;
	constexpr double RevealTime = 1.40;
	constexpr double WalkStart = .63;
	constexpr double WalkTime = 2.55;
	constexpr double BowStart = 3.45;
	constexpr double ResultsTime = 6.38;
	constexpr double FirstThrowAt = 3.62;
	constexpr double ThrowGestureLead = .28;
	constexpr double PropHold = 2.55;
	const FName FinalRoleTag(TEXT("CurtainCallPerformer"));
	const TCHAR* FinaleFolder = TEXT("/Game/DEV/Stage/Finale/");

	template <class AssetType>
	AssetType* LoadFinaleAsset(const TCHAR* AssetName)
	{
		return LoadObject<AssetType>(nullptr, *(FString(FinaleFolder) + AssetName + TEXT(".") + AssetName));
	}


}

AStageCurtainCall::AStageCurtainCall()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CurtainCallRoot")));
	FaceWash = CreateDefaultSubobject<URectLightComponent>(TEXT("CurtainCallFaceWash"));
	FaceWash->SetupAttachment(GetRootComponent());
	FaceWash->SetMobility(EComponentMobility::Movable);
	FaceWash->SetVisibility(false);
	FaceWash->SetCastShadows(false);
	FaceWash->SetIntensity(14500.f);
	FaceWash->SetLightColor(FLinearColor(1.0, .86, .72));
	FaceWash->SetSourceWidth(710.f);
	FaceWash->SetSourceHeight(360.f);
	FaceWash->SetAttenuationRadius(1120.f);
}

FVector AStageCurtainCall::FindFloor(FVector Position) const
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CurtainCallFloor), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Position + FVector(0, 0, 26), Position - FVector(0, 0, 94), ECC_Visibility, Query))
		Position.Z = Hit.ImpactPoint.Z;
	return Position;
}

bool AStageCurtainCall::Start(AStageCurtainRail& Rail, AStageAudience& Audience, TConstArrayView<FStageCurtainCallRole> Roles,
    int32 Score, int32 ThreeStarThreshold, FSimpleDelegate OnResultReady)
{
	auto* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->IsLocalController() || Roles.IsEmpty() || !Rail.GetCurtainCallOrigin(Frame)) return false;
	TowardAudience = (Audience.GetActorLocation() - Frame).GetSafeNormal2D();
	if (TowardAudience.IsNearlyZero()) return false;

	// Compare the exact half rather than truncating odd thresholds; a tie gets tomatoes.
	bFlowers = ThreeStarThreshold > 0 && int64(Score) * 2 > ThreeStarThreshold;
	Bow = LoadFinaleAsset<UAnimSequence>(TEXT("AS_Finale_EnsembleBow"));
	UStaticMesh* PropMesh = LoadFinaleAsset<UStaticMesh>(bFlowers ? TEXT("SM_Finale_Bouquet") : TEXT("SM_Finale_Tomato"));
	if (!Bow || !PropMesh) return false;
	Right = FVector::CrossProduct(FVector::UpVector, TowardAudience);
	LineCenter = Frame - TowardAudience * 207.;
	CameraStart = LineCenter + TowardAudience * 995. + FVector(0, 0, 322.);
	Audience.GetCurtainCallThrowers(Frame, Right, Throwers);
	if (Throwers.IsEmpty()) return false;

	Player = Controller;
	Curtain = &Rail;
	Spectators = &Audience;
	AddTickPrerequisiteActor(&Audience);
	OriginalView = Controller->GetViewTarget();
	SequenceRandom.Initialize(bFlowers ? 41845 : 93213);
	HitRandom.Initialize(FMath::Rand());
	FallMontage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/ANIMATIONS/Actions/Montage/AM_FallBackward.AM_FallBackward"));
	ShowResults = MoveTemp(OnResultReady);
	const auto* Stagehand = Cast<AStageShiftCharacter>(Controller->GetPawn());
	const int32 Count = Roles.Num() + (Stagehand != nullptr);
	const double Spacing = FMath::Clamp(850. / FMath::Max(1, Count - 1), 92., 149.);
	int32 RoleIndex = 0;
	for (int32 Slot = 0; Slot < Count; ++Slot)
	{
		const bool bStagehand = Stagehand && Slot == Count / 2;
		const FStageCurtainCallRole& Entry = Roles[FMath::Min(RoleIndex, Roles.Num() - 1)];
		const double Column = Slot - (Count - 1) * .5;
		const double Side = Column < 0 ? -1. : 1.;
		const FVector Mark = LineCenter + Right * (Column * Spacing) - TowardAudience * (FMath::Abs(Column) * 9.);
		const FVector StartMark = Mark + Right * (Side * 720.) - TowardAudience * 32.;
		const FVector Entrance = FindFloor(StartMark);
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.bDeferConstruction = true;
		auto* Actor = GetWorld()->SpawnActor<AStageShiftCharacter>(Entry.Class, Entrance + FVector(0, 0, 94), (Mark - StartMark).Rotation(), Params);
		if (!Actor)
		{
			if (!bStagehand) ++RoleIndex;
			continue;
		}
		Actor->AutoPossessAI = EAutoPossessAI::Disabled;
		Actor->FinishSpawning(Actor->GetActorTransform());
		Actor->ApplyAppearance(bStagehand ? Stagehand->GetAppearance() : Entry.Appearance);
		Actor->Tags.Add(FinalRoleTag);
		Actor->Tags.Add(bStagehand ? FName(TEXT("Stagehand")) : Entry.Role);
		Actor->SetActorEnableCollision(false);
		if (auto* PuppetPhysics = Actor->GetDollPhysics()) PuppetPhysics->bEnabled = false;
		auto* Movement = Actor->GetCharacterMovement();
		Movement->SetMovementMode(MOVE_Walking);
		Movement->SetComponentTickEnabled(false);
		const FVector Lift(0, 0, Actor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const double Delay = .07 * FMath::Abs(Column);
		const FVector OnFloor = FindFloor(Mark);
		Performers.Add({Actor, Entrance + Lift, OnFloor + Lift, Delay});
		Actor->SetActorLocation(Entrance + Lift, false, nullptr, ETeleportType::TeleportPhysics);
		Actor->SetActorHiddenInGame(true);
		if (!bStagehand) ++RoleIndex;
	}
	if (Performers.IsEmpty()) return false;

	Camera = GetWorld()->SpawnActor<ACameraActor>(CameraStart, FRotator::ZeroRotator);
	if (!Camera) return false;
	Camera->GetCameraComponent()->SetFieldOfView(68.f);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	SetShot(0.0);

	if (APawn* Pawn = Controller->GetPawn())
	{
		HiddenPawn = Pawn;
		bOriginalPawnHidden = Pawn->IsHidden();
		if (auto* Interaction = Pawn->FindComponentByClass<UInteractionComponent>()) Interaction->CancelInteraction();
		if (auto* Grip = Pawn->FindComponentByClass<UPhysicsManipulationComponent>()) Grip->EndManipulation(0.f, true);
		Pawn->SetActorHiddenInGame(true);
	}
	Controller->SetIgnoreMoveInput(true);
	Controller->SetIgnoreLookInput(true);
	bLockInput = true;
	Controller->SetViewTargetWithBlend(Camera, .65f, VTBlend_Cubic);

	Throws.SetNum(PropCapacity);
	for (int32 Index = 0; Index < PropCapacity; ++Index)
	{
		auto* Prop = NewObject<UStaticMeshComponent>(this);
		Prop->SetupAttachment(GetRootComponent());
		Prop->SetMobility(EComponentMobility::Movable);
		Prop->SetStaticMesh(PropMesh);
		Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Prop->SetCanEverAffectNavigation(false);
		Prop->SetVisibility(false);
		Prop->RegisterComponent();
		PropPool.Add(Prop);
	}

	const FVector WashLocation = LineCenter + TowardAudience * 412. - Right * 172. + FVector(0, 0, 325.);
	FaceWash->SetWorldLocationAndRotation(WashLocation, (LineCenter + FVector(0, 0, 102.) - WashLocation).Rotation());
	FaceWash->SetVisibility(true);
	StartedAt = GetWorld()->GetTimeSeconds();
	NextWave = FirstThrowAt;
	SetActorTickEnabled(true);
	UE_LOG(LogTemp, Display, TEXT("CurtainCall: score=%d threshold=%d reaction=%s cast=%d"), Score, ThreeStarThreshold,
	    bFlowers ? TEXT("Flowers") : TEXT("Tomatoes"), Performers.Num());
	return true;
}

void AStageCurtainCall::SetShot(double Age)
{
	const double Push = FMath::SmoothStep(0., ResultsTime, Age);
	const FVector Location = CameraStart - TowardAudience * (Push * 93.) - FVector(0, 0, Push * 22.);
	Camera->SetActorLocationAndRotation(Location, (LineCenter + FVector(0, 0, 64.) - Location).Rotation());
}

void AStageCurtainCall::SetEntrance(double Age)
{
	for (const FPerformer& Performer : Performers)
	{
		auto* Actor = Performer.Actor.Get();
		if (!Actor || Age < WalkStart + Performer.EntranceDelay) continue;
		Actor->SetActorHiddenInGame(false);
		const double T = FMath::Clamp((Age - WalkStart - Performer.EntranceDelay) / WalkTime, 0., 1.);
		const double Position = FMath::SmoothStep(0., 1., T);
		const FVector Path = Performer.Mark - Performer.Start;
		Actor->SetActorLocation(Performer.Start + Path * Position, false, nullptr, ETeleportType::TeleportPhysics);
		Actor->GetCharacterMovement()->Velocity = Path * (6. * T * (1. - T) / WalkTime);
		const double Turn = FMath::SmoothStep(.56, 1.0, T);
		const double Yaw = Path.Rotation().Yaw + FMath::FindDeltaAngleDegrees(Path.Rotation().Yaw, TowardAudience.Rotation().Yaw) * Turn;
		Actor->SetActorRotation(FRotator(0, Yaw, 0));
	}
}

void AStageCurtainCall::StartBow(double Age)
{
	for (int32 I = 0; I < Performers.Num(); ++I)
	{
		FPerformer& Performer = Performers[I];
		if (Performer.bBowing || Age < BowStart + .035 * double(I % 4)) continue;
		if (auto* Actor = Performer.Actor.Get())
		{
			Actor->GetCharacterMovement()->Velocity = FVector::ZeroVector;
			Actor->GetMesh()->PlayAnimation(Bow, false);
		}
		Performer.bBowing = true;
	}
}

void AStageCurtainCall::QueueWave(double Age)
{
	auto* Audience = Spectators.Get();
	if (!Audience) return;
	const int32 InWave = SequenceRandom.RandRange(3, 4);
	const int32 Offset = SequenceRandom.RandRange(0, Throwers.Num() - 1);
	for (int32 I = 0; I < InWave; ++I)
	{
		const int32 Seat = Throwers[(Offset + I * FMath::Max(1, Throwers.Num() / InWave)) % Throwers.Num()];
		FThrow& Item = Throws[NextSlot];
		Item = FThrow{};
		PropPool[NextSlot]->SetVisibility(false);
		NextSlot = (NextSlot + 1) % PropCapacity;
		Item.Viewer = Seat;
		Item.Release = Age + ThrowGestureLead + I * .13 + SequenceRandom.FRandRange(0.f, .08f);
		Item.Duration = SequenceRandom.FRandRange(.82f, 1.23f);
		Item.Height = SequenceRandom.FRandRange(125.f, bFlowers ? 196.f : 165.f);
		Item.Scale = SequenceRandom.FRandRange(.89f, 1.13f) * (bFlowers ? 3.36 : 1.25);
		Item.Rotation = FRotator(SequenceRandom.FRandRange(-28.f, 27.f), SequenceRandom.FRandRange(0.f, 360.f), 0.f);
		Item.Spin = FRotator(SequenceRandom.FRandRange(-320.f, 320.f), SequenceRandom.FRandRange(115.f, 250.f), SequenceRandom.FRandRange(-170.f, 170.f));
		// Prefer varied columns, including outboard cast visible beside the result card.
		const int32 LandingIndex = (ThrownCount + I * 3 + Offset) % Performers.Num();
		Item.Target = Performers[LandingIndex].Mark + TowardAudience * SequenceRandom.FRandRange(47.f, 111.f)
		    + Right * SequenceRandom.FRandRange(-36.f, 35.f);
		Item.Target.Z = LineCenter.Z;
		Item.Target = FindFloor(Item.Target) + FVector(0, 0, (bFlowers ? 10. : 7.) * Item.Scale);
		if ((I == 0 || (I == 2 && !bFlowers)) && !Performers[LandingIndex].bFallen)
			Item.AimIndex = LandingIndex;
		Item.Fall = TowardAudience * SequenceRandom.FRandRange(-33.f, -15.f) + Right * SequenceRandom.FRandRange(-18.f, 18.f);
		Audience->QueueCurtainCallThrow(Seat, Item.Target, StartedAt + Item.Release - ThrowGestureLead);
	}
	if (ThrownCount == 0) Audience->ReactToCurtainCall(bFlowers);
	NextWave = Age + SequenceRandom.FRandRange(1.28f, 1.70f);
}

bool AStageCurtainCall::ResolveImpact(FThrow& Item, const FVector& Position, double Age)
{
	const FVector Start = Item.PreviousPosition;
	const FVector Delta = Position - Start;
	if (Delta.IsNearlyZero()) return false;
	FPerformer* HitPerformer = nullptr;
	FVector HitPoint = Position;
	double FirstAlong = TNumericLimits<double>::Max();
	for (FPerformer& Performer : Performers)
	{
		auto* Actor = Performer.Actor.Get();
		if (!Actor || Actor->IsHidden() || !Performer.bBowing || Performer.bFallen) continue;
		const auto* Mesh = Actor->GetMesh();
		FVector OnFlight, OnBody;
		FMath::SegmentDistToSegmentSafe(Start, Position, Mesh->GetBoneLocation(TEXT("pelvis")),
		    Mesh->GetBoneLocation(TEXT("head")), OnFlight, OnBody);
		const double Radius = 22. + (bFlowers ? 11. : 8.) * Item.Scale;
		const double Along = FVector::DotProduct(OnFlight - Start, Delta);
		if (Along >= FirstAlong || FVector::DistSquared(OnFlight, OnBody) > FMath::Square(Radius)) continue;
		FirstAlong = Along;
		HitPoint = OnFlight;
		HitPerformer = &Performer;
	}
	if (!HitPerformer) return false;

	++ContactCount;
	Item.Origin = HitPoint;
	Item.Target = HitPoint + TowardAudience * 72. + Right * SequenceRandom.FRandRange(-24., 24.);
	Item.Target.Z = Frame.Z;
	Item.Target = FindFloor(Item.Target) + FVector(0., 0., (bFlowers ? 10. : 7.) * Item.Scale);
	Item.Release = Age;
	Item.Duration = .40;
	Item.Height = 12.;
	Item.bRebounding = true;

	// Leave most of the ensemble standing and never count the cosmetic knockdown toward score.
	if (Age >= BowStart + .65 && Age >= NextFallAt && FallenCount < 2 && HitRandom.FRand() < (bFlowers ? .18f : .32f))
	{
		auto* Actor = HitPerformer->Actor.Get();
		if (auto* Physics = Actor->FindComponentByClass<UPhysicalMontageComponent>())
		{
			Actor->SetActorEnableCollision(true);
			Actor->GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			if (Physics->StayDown(FallMontage.Get(), -TowardAudience + Right * .27))
			{
				HitPerformer->bFallen = true;
				NextFallAt = Age + 3.2;
				++FallenCount;
				UE_LOG(LogTemp, Display, TEXT("CurtainCall: cosmetic fall after contact %d, falls=%d"), ContactCount, FallenCount);
			}
			else
			{
				Actor->SetActorEnableCollision(false);
				Actor->GetMesh()->PlayAnimation(Bow, false);
				Actor->GetMesh()->SetPosition(Bow->GetPlayLength(), false);
			}
		}
	}
	return true;
}

void AStageCurtainCall::UpdateThrows(double Age)
{
	for (int32 Index = 0; Index < Throws.Num(); ++Index)
	{
		FThrow& Item = Throws[Index];
		if (Item.Release < 0.0 || Age < Item.Release) continue;
		if (!Item.bReleased)
		{
			if (const auto* Audience = Spectators.Get()) Item.Origin = Audience->GetCurtainCallHand(Item.Viewer);
			else Item.Origin = Frame + TowardAudience * 305. + FVector(0, 0, 58.);
			Item.PreviousPosition = Item.Origin;
			if (Performers.IsValidIndex(Item.AimIndex))
			{
				const FPerformer& Performer = Performers[Item.AimIndex];
				if (const auto* Actor = Performer.Actor.Get(); Actor && !Performer.bFallen)
				{
					constexpr double ContactFraction = .78;
					const FVector Aim = Actor->GetMesh()->GetBoneLocation(TEXT("spine_02"));
					Item.Target = Item.Origin + (Aim - Item.Origin) / ContactFraction;
					Item.Target.Z = Frame.Z;
					Item.Target = FindFloor(Item.Target) + FVector(0., 0., (bFlowers ? 10. : 7.) * Item.Scale);
					const double LinearZ = FMath::Lerp(Item.Origin.Z, Item.Target.Z, ContactFraction);
					Item.Height = FMath::Max(30., (Aim.Z - LinearZ) / (4. * ContactFraction * (1. - ContactFraction)));
				}
			}
			Item.bReleased = true;
			++ThrownCount;
		}

		const double Elapsed = Age - Item.Release;
		const double GroundAge = Elapsed - Item.Duration;
		if (GroundAge > PropHold)
		{
			Item.Release = -1.0;
			PropPool[Index]->SetVisibility(false);
			continue;
		}
		const double T = FMath::Clamp(Elapsed / Item.Duration, 0., 1.);
		double Scale = Item.Scale;
		FVector Position = FMath::Lerp(Item.Origin, Item.Target, T) + FVector(0, 0, 4. * Item.Height * T * (1. - T));
		if (!Item.bRebounding && GroundAge <= 0.0 && ResolveImpact(Item, Position, Age))
			Position = Item.Origin;
		Item.PreviousPosition = Position;
		FRotator Rotation = Item.Rotation + Item.Spin * T;
		FVector Shape = FVector::OneVector;
		if (GroundAge > 0.0)
		{
			const double Settle = FMath::SmoothStep(0., .45, GroundAge);
			const double Bounce = FMath::Max(0., FMath::Sin(FMath::Clamp(GroundAge / .32, 0., 1.) * UE_DOUBLE_PI)) * (bFlowers ? 5. : 9.);
			Position += Item.Fall * Settle + FVector(0, 0, Bounce);
			Rotation.Pitch = FMath::Lerp(FRotator::NormalizeAxis(Rotation.Pitch), bFlowers ? 78. : 12., Settle);
			Scale *= 1. - FMath::SmoothStep(PropHold - .28, PropHold, GroundAge);
			if (!bFlowers) Shape = FVector(1. + .15 * Settle, 1. + .13 * Settle, 1. - .26 * Settle);
		}
		auto* Prop = PropPool[Index].Get();
		Prop->SetWorldTransform(FTransform(Rotation, Position, Shape * Scale), false, nullptr, ETeleportType::None);
		if (!Prop->IsVisible()) Prop->SetVisibility(true);
	}
}

void AStageCurtainCall::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Age = GetWorld()->GetTimeSeconds() - StartedAt;
	if (auto* Rail = Curtain.Get())
	{
		if (Age < RevealTime + DeltaSeconds) Rail->SetCurtainCallProgress(static_cast<float>(FMath::SmoothStep(0., RevealTime, Age)));
	}
	if (Age < BowStart) SetEntrance(Age);
	else
	{
		if (!Performers[0].bBowing) SetEntrance(BowStart);
		StartBow(Age);
	}
	if (Age < ResultsTime) SetShot(Age);
	if (Age >= NextWave) QueueWave(Age);
	UpdateThrows(Age);
	if (!bResultSent && Age >= ResultsTime)
	{
		bResultSent = true;
		ShowResults.ExecuteIfBound();
		ShowResults.Unbind();
	}
}

void AStageCurtainCall::ReleasePlayer()
{
	if (auto* Pawn = HiddenPawn.Get()) Pawn->SetActorHiddenInGame(bOriginalPawnHidden);
	if (auto* Controller = Player.Get())
	{
		if (bLockInput)
		{
			Controller->SetIgnoreMoveInput(false);
			Controller->SetIgnoreLookInput(false);
		}
		if (Camera && Controller->GetViewTarget() == Camera && OriginalView.IsValid()) Controller->SetViewTarget(OriginalView.Get());
	}
	bLockInput = false;
}

void AStageCurtainCall::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed)
	{
		ReleasePlayer();
		if (IsValid(Camera)) Camera->Destroy();
		for (const auto& Performer : Performers)
			if (auto* Actor = Performer.Actor.Get()) Actor->Destroy();
	}
	Super::EndPlay(Reason);
}
