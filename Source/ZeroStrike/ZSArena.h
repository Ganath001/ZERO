#pragma once
#include "CoreMinimal.h"

class UWorld;
class AZSSentinel;

// The Stillpoint map: an underground facility with two bomb sites (A and B), an attacker
// spawn (01) and a defender spawn (02). It is built at runtime from engine cubes.
// The layout is traced from docs/stillpoint-reference.png; see docs/STILLPOINT.md.
namespace ZSArena {
 // Where the player starts each round, in cm: the middle of attacker spawn (01), facing
 // the spawn barrier (+X is "up" on the reference image).
 inline const FVector PlayerStart(-1710,-3890,100);
 inline constexpr int32 SentinelCount=5;

 // Where sentinel Index (0..SentinelCount-1) starts each round, in cm.
 // Two hold defender spawn, two hold site A, one holds site B.
 FVector SentinelStart(int32 Index);

 // Builds walls, cover, lights and markings, and spawns the sentinels into OutSentinels.
 void Build(UWorld* World, TArray<TObjectPtr<AZSSentinel>>& OutSentinels);
}
