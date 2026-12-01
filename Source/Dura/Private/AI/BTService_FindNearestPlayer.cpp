// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "AI/BTService_FindNearestPlayer.h"

#include "AIController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "BehaviorTree/BTFunctionLibrary.h"
#include "Interaction/CombatInterface.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/CsvProfiler.h"

CSV_DEFINE_CATEGORY(DuraTargeting, true);

void UBTService_FindNearestPlayer::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

	// Pawn 已销毁但 Service 仍可能被 Tick，直接保持黑板旧值
	APawn* OwningPawn = AIOwner ? AIOwner->GetPawn() : nullptr;
	if(!OwningPawn) return;

	static const FName PlayerTag(TEXT("Player"));
	static const FName EnemyTag(TEXT("Enemy"));

	TArray<AActor*> ActorsWithTag;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(DuraTargeting_FindCandidates);
		CSV_SCOPED_TIMING_STAT(DuraTargeting, FindCandidates);
		if (OwningPawn->ActorHasTag(PlayerTag))
		{
			UGameplayStatics::GetAllActorsWithTag(OwningPawn, EnemyTag, ActorsWithTag);
		}
		else
		{
			// The playable characters are pawns. The class iterator skips unrelated level actors.
			UGameplayStatics::GetAllActorsOfClassWithTag(OwningPawn, APawn::StaticClass(), PlayerTag, ActorsWithTag);
		}
	}
	CSV_CUSTOM_STAT(DuraTargeting, Queries, 1, ECsvCustomStatOp::Accumulate);

	float ClosestDistance = TNumericLimits<float>::Max();
	AActor* ClosestActor = nullptr;
	for (AActor* Actor : ActorsWithTag)
	{
		if (IsValid(Actor) && IsValid(OwningPawn))
		{
            if(ICombatInterface* Combat = Cast<ICombatInterface>(Actor))
            {
                if(ICombatInterface::Execute_IsDead(Actor)) continue;
            }

			const float Distance = OwningPawn->GetDistanceTo(Actor);
			if (Distance < ClosestDistance)
			{
				ClosestDistance = Distance;
				ClosestActor = Actor;
			}
		}
	}

	UBTFunctionLibrary::SetBlackboardValueAsObject(this, TargetToFollowSelector, ClosestActor);
	UBTFunctionLibrary::SetBlackboardValueAsFloat(this, DistanceToTargetSelector, ClosestDistance);
}
