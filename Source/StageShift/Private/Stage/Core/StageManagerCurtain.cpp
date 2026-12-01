#include "Stage/Core/StageManager.h"

#include "StageCastTransition.h"

#include "Components/CapsuleComponent.h"
#include "Components/Customization/StageShiftCharacterPreset.h"
#include "Components/Physics/DollPhysicsComponent.h"
#include "Components/Stage/StageMemberComponent.h"
#include "Core/StageShiftCharacter.h"
#include "Engine/World.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Stage/Core/Data/StageDataAsset.h"
#include "Stage/Cues/StageCueComponent.h"
#include "Stage/Environment/StageCurtainRail.h"
#include "Stage/Environment/StageTurntable.h"
#include "Stage/Environment/StageTurntableControl.h"
#include "UObject/Package.h"

namespace
{
	const FName CurtainSignal(TEXT("Curtain"));
	const FName TurntableSignal(TEXT("Turntable"));
	constexpr float RehearsalSeconds = 30.f;
	const FName DressingRoomTag(TEXT("StageDressingRoom"));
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
			const FVector Position = FStageCastTransition::RoomWaypoint(*Room, true) + Room->GetActorRightVector() * Offset + FVector(0., 0., CapsuleHeight);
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

void AStageManager::MoveCurtainCast(const FStageProductionScene& Scene, bool bEntering)
{
	CurtainPhase = bEntering ? ECurtainPhase::Entering : ECurtainPhase::Exiting;
	TArray<FStageCastTransition::FRequest> Requests;
	const auto Actual = ResolveProductionBindings(Scene);
	const auto* Bindings = ProductionBindings.Find(Scene.SceneId);
	for (FName RoleId : Scene.Scenario->GetRoleOptions())
	{
		auto* Actor = Actual.Roles.FindRef(RoleId).Get();
		if (!IsValid(Actor)) continue;
		const auto* Placement = Bindings ? Bindings->Cast.Find(RoleId) : nullptr;
		auto* Mark = Placement ? ResolveLevelActor((bEntering ? Placement->StageMark : Placement->BackstageMark).ToSoftObjectPath()) : nullptr;
		FStageCastTransition::FRequest& Move = Requests.AddDefaulted_GetRef();
		Move.RoleId = RoleId;
		Move.Actor = Actor;
		if (Mark) Move.Destination = FTransform(CastRotation(*Mark, Actor), Mark->GetActorLocation());
		else if (bEntering)
		{
			if (const auto* AuthoredStart = PreplacedCastStarts.Find(RoleId)) Move.Destination = *AuthoredStart;
		}
		Move.DressingRoom = CastDressingRooms.FindRef(RoleId);
		if (bEntering)
			if (const FParkedCast* Parked = ParkedDressingCast.Find(RoleId))
			{
				Move.bParkedInDressingRoom = true;
				Move.bRestoreActorCollision = Parked->bActorCollision;
				Move.bRestoreDollPhysics = Parked->bDollPhysics;
			}
		if (bEntering)
			if (const FText* Name = Scene.Scenario->CastIntroductionNames.Find(RoleId)) Move.IntroductionName = *Name;
	}
	CastTransition->Begin(Requests, bEntering, GetWorld()->GetTimeSeconds());
}

void AStageManager::GetCastIntroductionLabels(TArray<FStageCastIntroductionLabel>& OutLabels) const
{
	if (CurtainPhase == ECurtainPhase::Entering && GetWorld())
	{
		CastTransition->AppendIntroductionLabels(GetWorld()->GetTimeSeconds(), OutLabels);
	}
}

void AStageManager::FinishCurtainCastMoves(bool bEntering)
{
	CastTransition->Finish();
	if (bEntering)
	{
		const UStageDataAsset* Scenario = ActiveProduction->Scenes[ProductionSceneIndex].Scenario;
		if (Scenario && !Scenario->CastIntroductionNames.IsEmpty())
		{
			CurtainPhase = ECurtainPhase::SettlingCast;
			CastSettledAt = GetWorld()->GetTimeSeconds() + CastSettleTime;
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
		if (Now >= CastSettledAt && IsStageNavigationReady())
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
		if (CastTransition->Tick(Now, ProductionSceneIndex))
		{
			FinishCurtainCastMoves(CurtainPhase == ECurtainPhase::Entering);
		}
		break;
	default:
		break;
	}
}
