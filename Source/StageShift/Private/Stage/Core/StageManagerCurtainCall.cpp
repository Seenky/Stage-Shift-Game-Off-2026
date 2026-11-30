#include "Stage/Core/StageManager.h"

#include "Core/StageShiftCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Stage/Core/Data/StageDataAsset.h"
#include "Stage/Environment/StageAudience.h"
#include "Stage/Environment/StageCurtainCall.h"
#include "Stage/Environment/StageCurtainRail.h"

bool AStageManager::TryStartCurtainCall()
{
	if (!bEnableCurtainCall || !ActiveProduction || !RuntimeCurtain.IsValid() || StarThresholds.Num() < 3) return false;
	AStageAudience* Audience = nullptr;
	for (TActorIterator<AStageAudience> It(GetWorld()); It; ++It)
	{
		Audience = *It;
		break;
	}
	if (!Audience) return false;

	if (CurtainCallCast.IsEmpty()) return false;

	FActorSpawnParameters Params;
	Params.Owner = this;
	auto* Director = GetWorld()->SpawnActor<AStageCurtainCall>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Director) return false;
	if (!Director->Start(*RuntimeCurtain.Get(), *Audience, CurtainCallCast, GetScore(), StarThresholds[2],
	        FSimpleDelegate::CreateUObject(this, &ThisClass::CompleteCurtainCall)))
	{
		Director->Destroy();
		return false;
	}
	CurtainCall = Director;
	CurtainPhase = ECurtainPhase::CurtainCall;
	ProductionSceneIndex = ActiveProduction->Scenes.Num() - 1;
	return true;
}

void AStageManager::CompleteCurtainCall()
{
	if (ActiveProduction && CurtainPhase == ECurtainPhase::CurtainCall) FinishProduction(true, FText::GetEmpty());
}

void AStageManager::CancelCurtainCall()
{
	if (auto* Director = CurtainCall.Get()) Director->Destroy();
	CurtainCall.Reset();
}


void AStageManager::RememberCurtainCallMember(FName RoleId, AActor* Participant)
{
	if (!bEnableCurtainCall || CurtainCallCast.ContainsByPredicate([RoleId](const FStageCurtainCallRole& Member) { return Member.Role == RoleId; })) return;
	if (const auto* Performer = Cast<AStageShiftCharacter>(Participant))
		CurtainCallCast.Add({RoleId, TSubclassOf<AStageShiftCharacter>(Performer->GetClass()), Performer->GetAppearance()});
}