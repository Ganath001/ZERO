#pragma once
#include "CoreMinimal.h"

class UWorld;
class AZSSentinel;

// The courtyard level, built at runtime from engine cubes.
namespace ZSArena {
 // Where the player starts each round, in cm.
 inline const FVector PlayerStart(-2500,0,100);
 inline constexpr int32 SentinelCount=5;

 // Builds walls, cover, lights and scenery, and spawns the sentinels into OutSentinels.
 void Build(UWorld* World, TArray<TObjectPtr<AZSSentinel>>& OutSentinels);
}
