#include "Stage/Core/StageManager.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/Customization/StageShiftCharacterPreset.h"
#include "Components/Interaction/InteractionComponent.h"
#include "Components/Physics/DollPhysicsComponent.h"
#include "Components/Physics/PhysicalMontageComponent.h"
#include "Components/Stage/StageMemberComponent.h"
#include "Core/StageShiftCharacter.h"
#include "Core/StageShiftCharacterMovementComponent.h"
#include "Engine/World.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "Physics/PhysicsManipulationComponent.h"
#include "Sound/SoundBase.h"
#include "Stage/Core/Data/StageDataAsset.h"
#include "Stage/Cues/StageCueComponent.h"
#include "Stage/Environment/StageCurtainRail.h"
#include "Stage/Environment/StageDoor.h"
#include "Stage/Environment/StageTurntable.h"
#include "Stage/Environment/StageTurntableControl.h"
#include "UObject/Package.h"

namespace
{
	const FName CurtainSignal(TEXT("Curtain"));
	const FName TurntableSignal(TEXT("Turntable"));
	constexpr float RehearsalSeconds = 30.f;
	constexpr float CastWalkTimeout = 8.f;
	constexpr double DressingTravelTimeout = 18.;
	constexpr double CastMoveRetryInterval = 0.35;
	constexpr double DressingApproachDistance = 140.;
	constexpr double DressingInteriorDistance = 74.;
	constexpr float DoorArrivalRadius = 24.f;
	constexpr float StoppedCastMarkRadius = 120.f;
	const FName DressingRoomTag(TEXT("StageDressingRoom"));
	const FName DressingDoorTag(TEXT("StageDressingDoor"));
	constexpr float MarkRadius = 55.f;
	constexpr double CastEntranceInterval = 0.8;
	constexpr double DressingEntranceInterval = 0.60;
	constexpr float DressingEntranceSpeedScale = 1.4f;
	constexpr double NameDelay = 0.32;
	constexpr double NameDuration = 2.15;
	constexpr double NameFade = 0.18;
	constexpr double CastSettleTime = 0.65;

	FVector CastLocation(const AActor& Mark, const AActor* Performer)
	{
		const auto* Character = Cast<ACharacter>(Performer);
		const double Height = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.;
		return Mark.GetActorLocation() + FVector(0, 0, Height);
	}

	FRotator CastRotation(const AActor& Mark, const AActor* Performer)
	{
		const FRotator Rotation = Mark.GetActorRotation();
		return Cast<ACharacter>(Performer) ? FRotator(0.0, Rotation.Yaw, 0.0) : Rotation;
	}
	AActor* FindDressingRoom(UWorld& World, const FVector& Nearby)
	{
		AActor* Room = nullptr;
		double Distance = TNumericLimits<double>::Max();
		for (TActorIterator<ATargetPoint> It(&World); It; ++It)
			if (It->ActorHasTag(DressingRoomTag))
			{
				const double Candidate = FVector::DistSquared2D(It->GetActorLocation(), Nearby);
				if (Candidate >= Distance) continue;
				Distance = Candidate;
				Room = *It;
			}
		return Room;
	}

	AStageDoor* FindDressingDoor(UWorld& World, const AActor& Room)
	{
		for (TActorIterator<AStageDoor> It(&World); It; ++It)
			if (It->ActorHasTag(DressingDoorTag) && FVector::DistSquared2D(It->GetActorLocation(), Room.GetActorLocation()) < FMath::Square(120.))
				return *It;
		return nullptr;
	}

	FVector DressingWaypoint(const AActor& Room, bool bInside)
	{
		return Room.GetActorLocation() + Room.GetActorForwardVector() * (bInside ? -DressingInteriorDistance : DressingApproachDistance);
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

AActor* AStageManager::ResolveLevelActor(const FSoftObjectPath& Reference) const
{
	const UWorld* World = GetWorld();
	if (!World || Reference.IsNull()) return nullptr;
	FSoftObjectPath Path = Reference;
	if (World->WorldType == EWorldType::PIE) Path.FixupForPIE(World->GetPackage()->GetPIEInstanceID());
	auto* Actor = Cast<AActor>(Path.ResolveObject());
	return IsValid(Actor) && !Actor->IsActorBeingDestroyed() && Actor->GetWorld() == World ? Actor : nullptr;
}

bool AStageManager::IsCurtainOpeningOverdue() const
{
	return CurtainPhase == ECurtainPhase::Opening && NextOpeningPenaltyAt >= 0.0;
}

bool AStageManager::IsWaitingForCurtainToOpen() const
{
	return CurtainPhase == ECurtainPhase::Opening && RuntimeCurtain.IsValid() && !RuntimeCurtain->IsOpen();
}

bool AStageManager::IsIntroducingCast() const
{
	if (CurtainPhase == ECurtainPhase::SettlingCast) return true;
	const auto* Scenario = GetCurrentScenario();
	return CurtainPhase == ECurtainPhase::Entering && Scenario && !Scenario->CastIntroductionNames.IsEmpty();
}

bool AStageManager::CanMoveCurtain() const
{
	return ActiveProduction && (CurtainPhase == ECurtainPhase::Opening ||
	    (CurtainPhase == ECurtainPhase::Closing && State == EStageState::Idle));
}

bool AStageManager::CanUseTurntable() const
{
	if (!RuntimeCurtain.IsValid()) return true;
	const AStageTurntable* Platform = ResolveTurntable();
	return ActiveProduction && CurtainPhase == ECurtainPhase::Rotating && Platform && Platform->GetCurrentSector() != ExpectedSector;
}

void AStageManager::BeginCurtainOpening(bool bFirstScene)
{
	CurtainPhase = ECurtainPhase::Opening;
	OpeningDeadline = bFirstScene ? GetWorld()->GetTimeSeconds() + RehearsalSeconds : -1.;
	NextOpeningPenaltyAt = -1.;
	bOpeningSignalPending = true;
}

void AStageManager::SetCurtainSignal(bool bVisible)
{
	if (!bVisible) PlayerCues->DismissCue(CurtainSignal);
	else if (const auto* Curtain = RuntimeCurtain.Get())
		PlayerCues->ShowActorSignal(CurtainSignal, EStageCueKind::Mechanism, Curtain->GetLever(),
		    NSLOCTEXT("StageCues", "Curtain", "Занавес"),
		    CurtainPhase == ECurtainPhase::Opening ? NSLOCTEXT("StageCues", "OpenCurtainAction", "Открыть")
		        : NSLOCTEXT("StageCues", "CloseCurtainAction", "Закрыть"));
}

void AStageManager::SetTurntableSignal(bool bVisible)
{
	if (!bVisible)
	{
		PlayerCues->DismissCue(TurntableSignal);
		return;
	}
	const AStageTurntable* Platform = ResolveTurntable();
	if (!Platform) return;
	for (TActorIterator<AStageTurntableControl> Control(GetWorld()); Control; ++Control)
		if (Control->Turntable == Platform)
		{
			PlayerCues->ShowActorSignal(TurntableSignal, EStageCueKind::Mechanism, *Control,
			    NSLOCTEXT("StageCues", "TurnStage", "Поворот сцены"));
			break;
		}
}

void AStageManager::NotifyTurntableRotationStarted()
{
	if (CurtainPhase == ECurtainPhase::Rotating) SetTurntableSignal(false);
}

void AStageManager::HandleCurtainEnd(bool bOpen)
{
	if (!ActiveProduction || !ActiveProduction->Scenes.IsValidIndex(ProductionSceneIndex)) return;
	if (bOpen && CurtainPhase == ECurtainPhase::Opening)
	{
		OpeningDeadline = NextOpeningPenaltyAt = -1.;
		SetCurtainSignal(false);
	}
	else if (!bOpen && CurtainPhase == ECurtainPhase::Closing)
	{
		SetCurtainSignal(false);
		MoveCurtainCast(ActiveProduction->Scenes[ProductionSceneIndex], false);
	}
}

bool AStageManager::PrepareCurtainCast(const FStageProductionScene& Scene, FText& Error)
{
	PreplacedCastStarts.Reset();
	CastDressingRooms.Reset();
	ParkedDressingCast.Reset();
	const auto* Bindings = ProductionBindings.Find(Scene.SceneId);
	if (!Bindings) return true;
	const auto SceneBindings = ResolveProductionBindings(Scene);
	TMap<const AActor*, int32> RoomQueues;
	for (const auto& [RoleId, Placement] : Bindings->Cast)
	{
		AActor* Performer = Placement.ActorClass ? nullptr : SceneBindings.Roles.FindRef(RoleId).Get();
		const AActor* Backstage = ResolveLevelActor(Placement.BackstageMark.ToSoftObjectPath());
		if (!Backstage)
		{
			Error = FText::FromString(TEXT("Missing backstage mark for ") + RoleId.ToString());
			return false;
		}
		const AActor* Reference = Performer ? Performer : Placement.ActorClass ? Placement.ActorClass->GetDefaultObject<AActor>() : nullptr;
		if (!Reference) continue;
		AActor* Room = FindDressingRoom(*GetWorld(), Performer ? Performer->GetActorLocation() : Backstage->GetActorLocation());
		FTransform SpawnTransform(CastRotation(*Backstage, Reference), CastLocation(*Backstage, Reference));
		const auto* Character = Cast<ACharacter>(Reference);
		const double CapsuleHeight = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.;
		if (Room)
		{
			const int32 Slot = RoomQueues.FindOrAdd(Room)++;
			const double Offset = Slot == 0 ? 0. : ((Slot % 2) ? 1. : -1.) * ((Slot + 1) / 2) * 46.;
			const FVector Position = DressingWaypoint(*Room, true) + Room->GetActorRightVector() * Offset + FVector(0., 0., CapsuleHeight);
			SpawnTransform = FTransform(Room->GetActorQuat(), Position);
			CastDressingRooms.Add(RoleId, Room);
		}
		if (Performer)
		{
			// Scene 1 uses placed cast bindings instead of class/mark pairs. Preserve each actor's authored acting position.
			PreplacedCastStarts.Add(RoleId, FTransform(Performer->GetActorQuat(), Performer->GetActorLocation() - FVector(0., 0., CapsuleHeight)));
			if (Room)
			{
				ParkCastInDressingRoom(RoleId, *Performer);
				Performer->SetActorLocationAndRotation(SpawnTransform.GetLocation(), SpawnTransform.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
				if (auto* StageCharacter = Cast<AStageShiftCharacter>(Performer); StageCharacter && Placement.AppearancePreset)
					StageCharacter->SetAppearancePreset(Placement.AppearancePreset);
			}
			continue;
		}
		Performer = GetWorld()->SpawnActorDeferred<AActor>(Placement.ActorClass, SpawnTransform, nullptr, nullptr,
		    ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Performer)
		{
			if (auto* StageCharacter = Cast<AStageShiftCharacter>(Performer); StageCharacter && Placement.AppearancePreset)
				StageCharacter->SetAppearancePreset(Placement.AppearancePreset);
			if (Room) Performer->SetActorHiddenInGame(true);
			Performer->FinishSpawning(SpawnTransform);
		}
		if (!IsValid(Performer) || !Performer->FindComponentByClass<UStageMemberComponent>())
		{
			if (Performer) Performer->Destroy();
			Error = FText::FromString(TEXT("Could not spawn stage member ") + RoleId.ToString());
			return false;
		}
		if (auto* Pawn = Cast<APawn>(Performer); Pawn && !Pawn->GetController()) Pawn->SpawnDefaultController();
		if (Room)
		{
			// BeginPlay and possession can initialize movement independently of the deferred spawn.
			ParkCastInDressingRoom(RoleId, *Performer);
			if (const auto* SpawnedCharacter = Cast<ACharacter>(Performer))
				SpawnTransform.AddToTranslation(FVector(0., 0., SpawnedCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - CapsuleHeight));
			Performer->SetActorLocationAndRotation(SpawnTransform.GetLocation(), SpawnTransform.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		}
		RuntimeCast.Add(RoleId, Performer);
	}
	return true;
}

void AStageManager::ParkCastInDressingRoom(FName RoleId, AActor& Actor)
{
	Actor.SetActorHiddenInGame(true);
	FParkedCast& Parked = ParkedDressingCast.FindOrAdd(RoleId);
	Parked.bActorCollision = Actor.GetActorEnableCollision();
	Actor.SetActorEnableCollision(false);
	if (auto* Character = Cast<ACharacter>(&Actor)) Character->GetCharacterMovement()->DisableMovement();
	if (auto* Doll = Actor.FindComponentByClass<UDollPhysicsComponent>())
	{
		Parked.bDollPhysics = Doll->bEnabled;
		Doll->bEnabled = false;
	}
}

void AStageManager::ReleaseDressingRoomCast(FCastMove& Move, AActor& Actor)
{
	if (!Move.bParkedInDressingRoom) return;
	Move.bParkedInDressingRoom = false;
	Actor.SetActorEnableCollision(Move.bRestoreActorCollision);
	if (auto* Character = Cast<ACharacter>(&Actor)) Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Actor.SetActorHiddenInGame(false);
}

void AStageManager::MoveCurtainCast(const FStageProductionScene& Scene, bool bEntering)
{
	CurtainPhase = bEntering ? ECurtainPhase::Entering : ECurtainPhase::Exiting;
	CastMoveDeadline = GetWorld()->GetTimeSeconds() + CastWalkTimeout;
	ClearCurtainCastMoves();
	const double Now = GetWorld()->GetTimeSeconds();
	CastIntroductionEnd = Now;
	const auto Actual = ResolveProductionBindings(Scene);
	const auto* Bindings = ProductionBindings.Find(Scene.SceneId);
	for (FName RoleId : Scene.Scenario->GetRoleOptions())
	{
		auto* Actor = Actual.Roles.FindRef(RoleId).Get();
		if (!IsValid(Actor)) continue;
		const auto* Placement = Bindings ? Bindings->Cast.Find(RoleId) : nullptr;
		auto* Mark = Placement ? ResolveLevelActor((bEntering ? Placement->StageMark : Placement->BackstageMark).ToSoftObjectPath()) : nullptr;
		FCastMove& Move = CastMoves.AddDefaulted_GetRef();
		Move.RoleId = RoleId;
		Move.Actor = Actor;
		if (Mark) Move.Destination = FTransform(CastRotation(*Mark, Actor), Mark->GetActorLocation());
		else if (bEntering)
		{
			if (const auto* AuthoredStart = PreplacedCastStarts.Find(RoleId)) Move.Destination = *AuthoredStart;
		}
		if (AActor* Room = CastDressingRooms.FindRef(RoleId).Get())
		{
			Move.DressingRoom = Room;
			Move.DressingDoor = FindDressingDoor(*GetWorld(), *Room);
			CastMoveDeadline = Now + DressingTravelTimeout;
		}
		const double EntranceInterval = Move.DressingRoom.IsValid() ? DressingEntranceInterval : CastEntranceInterval;
		Move.StartAt = Now + (CastMoves.Num() - 1) * (bEntering ? EntranceInterval : .18);
		if (bEntering)
			if (const FParkedCast* Parked = ParkedDressingCast.Find(RoleId))
			{
				Move.bParkedInDressingRoom = true;
				Move.bRestoreActorCollision = Parked->bActorCollision;
				Move.bRestoreDollPhysics = Parked->bDollPhysics;
			}
		if (bEntering)
			if (const FText* Name = Scene.Scenario->CastIntroductionNames.Find(RoleId)) Move.IntroductionName = *Name;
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
		for (const FCastMove& Other : CastMoves)
		{
			AActor* OtherActor = Other.Actor.Get();
			if (!OtherActor || OtherActor == Character || Capsule->GetMoveIgnoreActors().Contains(OtherActor)) continue;
			Capsule->IgnoreActorWhenMoving(OtherActor, true);
			Move.AddedMoveIgnores.Add(OtherActor);
		}
		// Capsule ignores do not affect the simulated bodies that drive the doll mesh.
		if (auto* Doll = Character->FindComponentByClass<UDollPhysicsComponent>(); Doll && Doll->bEnabled)
		{
			Move.bRestoreDollPhysics = true;
			Doll->bEnabled = false;
		}
	}
}

void AStageManager::ClearCurtainCastMoves()
{
	TSet<AStageDoor*> Doors;
	for (FCastMove& Move : CastMoves)
	{
		if (AStageDoor* Door = Move.DressingDoor.Get()) Doors.Add(Door);
		auto* Character = Cast<ACharacter>(Move.Actor.Get());
		if (Character) ReleaseDressingRoomCast(Move, *Character);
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

void AStageManager::GetCastIntroductionLabels(TArray<FStageCastIntroductionLabel>& OutLabels) const
{
	if (CurtainPhase != ECurtainPhase::Entering || !GetWorld()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	for (const FCastMove& Move : CastMoves)
	{
		if (Move.IntroductionAt < 0.) continue;
		const double Age = Now - Move.IntroductionAt - NameDelay;
		if (Move.IntroductionName.IsEmpty() || Age < 0.0 || Age >= NameDuration || !Move.Actor.IsValid()) continue;
		const float Opacity = FMath::Clamp(static_cast<float>(FMath::Min(Age, NameDuration - Age) / NameFade), 0.f, 1.f);
		OutLabels.Add({Move.Actor.Get(), Move.IntroductionName, Opacity});
	}
}

void AStageManager::FinishCurtainCastMoves(bool bEntering)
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
	ClearCurtainCastMoves();
	if (bEntering)
	{
		const UStageDataAsset* Scenario = ActiveProduction->Scenes[ProductionSceneIndex].Scenario;
		if (Scenario && !Scenario->CastIntroductionNames.IsEmpty())
		{
			CurtainPhase = ECurtainPhase::SettlingCast;
			CastIntroductionEnd = GetWorld()->GetTimeSeconds() + CastSettleTime;
		}
		else if (Scenario && !Scenario->SceneBriefing.IsEmpty())
		{
			CurtainPhase = ECurtainPhase::Briefing;
			FText Error;
			if (!QueueSceneBriefing(Scenario->SceneBriefing, Error, Scenario)) FinishProduction(false, Error);
		}
		else BeginCurtainOpening(false);
		return;
	}

	RuntimeCast.Reset();
	++ProductionSceneIndex;
	if (!ActiveProduction->Scenes.IsValidIndex(ProductionSceneIndex))
	{
		if (!TryStartCurtainCall()) FinishProduction(true, FText::GetEmpty());
		return;
	}
	const auto* Platform = ResolveTurntable();
	if (!Platform)
	{
		FinishProduction(false, NSLOCTEXT("StageProduction", "MissingTurntable", "Для смены сцены нужна поворотная платформа."));
		return;
	}
	ExpectedSector = (Platform->GetCurrentSector() + 1) % FMath::Max(2, Platform->SectorCount);
	CurtainPhase = ECurtainPhase::Rotating;
	AdvanceProduction();
	if (CanUseTurntable()) SetTurntableSignal(true);
}

void AStageManager::TickCurtainProduction()
{
	auto* Curtain = RuntimeCurtain.Get();
	const double Now = GetWorld()->GetTimeSeconds();
	switch (CurtainPhase)
	{
	case ECurtainPhase::Opening:
		if (Curtain->IsOpen())
		{
			if (GetPreparationErrors().IsEmpty())
			{
				FText Error;
				ConfirmProductionPreparation(Error);
			}
			break;
		}
		if (bOpeningSignalPending && IsValid(Curtain->GetLever()))
		{
			bOpeningSignalPending = false;
			SetCurtainSignal(true);
		}
		if (OpeningDeadline >= 0. && Now >= OpeningDeadline)
		{
			if (NextOpeningPenaltyAt < 0.)
			{
				NextOpeningPenaltyAt = OpeningDeadline;
				if (OpeningOverdueSound) UGameplayStatics::PlaySound2D(this, OpeningOverdueSound);
				OnOpeningOverdue.Broadcast();
			}
			if (Now >= NextOpeningPenaltyAt)
			{
				const int32 Seconds = FMath::FloorToInt(Now - NextOpeningPenaltyAt) + 1;
				NextOpeningPenaltyAt += Seconds;
				AddScore(-Seconds);
			}
		}
		break;
	case ECurtainPhase::SettlingCast:
		if (Now >= CastIntroductionEnd && IsStageNavigationReady())
		{
			FText Error;
			if (!StartProductionScene(Error)) FinishProduction(false, Error);
		}
		break;
	case ECurtainPhase::Rotating:
		if (const auto* Platform = ResolveTurntable(); Platform && Platform->GetCurrentSector() == ExpectedSector && Platform->IsNavigationReady())
		{
			const auto& Scene = ActiveProduction->Scenes[ProductionSceneIndex];
			if (Scene.Scenario->CastIntroductionNames.IsEmpty()) MoveCurtainCast(Scene, true);
			else BeginCurtainOpening(false);
		}
		break;
	case ECurtainPhase::Exiting:
	case ECurtainPhase::Entering:
		TickCurtainCastMoves(CurtainPhase == ECurtainPhase::Entering, Now);
		break;
	default:
		break;
	}
}

void AStageManager::TickCurtainCastMoves(bool bEntering, double Now)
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
					    ProductionSceneIndex, *Move.RoleId.ToString(), static_cast<int32>(Move.Travel), *GetNameSafe(Room),
					    *Location.ToCompactString());
				}
				Move.MoveRetryAt = Now + CastMoveRetryInterval;
				return false;
			}
			Move.MoveRetryAt = 0.;
			UE_LOG(LogStageShiftStage, Verbose,
			    TEXT("Cast move accepted: scene %d, role %s, phase %d, goal %s, already at goal %d."),
			    ProductionSceneIndex, *Move.RoleId.ToString(), static_cast<int32>(Move.Travel), *Location.ToCompactString(),
			    Result == EPathFollowingRequestResult::AlreadyAtGoal);
			return true;
		};
		const auto Introduce = [&]()
		{
			if (Move.IntroductionName.IsEmpty() || Move.IntroductionAt >= 0.) return;
			Move.IntroductionAt = Now;
			CastIntroductionEnd = FMath::Max(CastIntroductionEnd, Now + NameDelay + NameDuration);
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
				if (TryWalkTo(DressingWaypoint(*Room, false), DoorArrivalRadius))
				{
					Move.Travel = ECastTravel::Approach;
				}
			}
			break;
		case ECastTravel::Approach:
			if (Room && IsAtCastWaypoint(*Pawn, DressingWaypoint(*Room, false), DoorArrivalRadius * 1.5f))
			{
				if (auto* Door = Move.DressingDoor.Get()) SetDressingDoor(*Door, true);
				Move.Travel = ECastTravel::OpenDoor;
			}
			break;
		case ECastTravel::OpenDoor:
			if (Room && (!Move.DressingDoor.IsValid() || Move.DressingDoor->IsFullyOpen()))
			{
				if (bEntering) ReleaseDressingRoomCast(Move, *Pawn);
				if (TryWalkTo(DressingWaypoint(*Room, !bEntering), DoorArrivalRadius, false))
				{
					Move.Travel = ECastTravel::CrossDoor;
				}
			}
			break;
		case ECastTravel::CrossDoor:
			if (Room && IsAtCastWaypoint(*Pawn, DressingWaypoint(*Room, !bEntering), DoorArrivalRadius * 1.5f))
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
	if (bEveryoneArrived && Now >= CastIntroductionEnd)
		FinishCurtainCastMoves(bEntering);
	else if (Now >= CastMoveDeadline)
	{
		if (bEntering)
			for (FCastMove& Move : CastMoves)
				if (Move.Actor.IsValid() && Move.Travel != ECastTravel::Arrived) Move.Actor->SetActorHiddenInGame(false);
		for (const FCastMove& Move : CastMoves)
			if (AActor* Actor = Move.Actor.Get(); Actor && Move.Travel != ECastTravel::Arrived)
				UE_LOG(LogStageShiftStage, Warning, TEXT("Stalled cast %s (%s), travel phase %d, at %s, destination %s."), *GetNameSafe(Actor), *GetNameSafe(Actor->GetClass()), static_cast<int32>(Move.Travel), *Actor->GetActorLocation().ToCompactString(), *Move.Destination.Get(FTransform::Identity).GetLocation().ToCompactString());
		UE_LOG(LogStageShiftStage, Warning, TEXT("Cast transition exceeded its dressing-room walk budget (scene %d, entering %d)."), ProductionSceneIndex, bEntering);
		FinishCurtainCastMoves(bEntering);
	}
}
