#pragma once
#include "CoreMinimal.h"

class UWorld;
class AZSSentinel;

// The Stillpoint map: an underground facility with two sites (A and B), an attacker spawn
// (01) and a defender spawn (02). It is built at runtime from engine shapes. The layout data
// is in ZSStillpointLayout.h, traced from docs/stillpoint-reference.png; see docs/STILLPOINT.md.
namespace ZSArena {
 // Where the player starts each round, in cm: the middle of attacker spawn (01), facing
 // the spawn barrier (+X is "up" on the reference image).
 inline const FVector PlayerStart(-1710,-3890,100);
 inline constexpr int32 SentinelCount=5;

 // Where sentinel Index (0..SentinelCount-1) starts each round, in cm.
 // Two hold defender spawn, two hold site A, one holds site B.
 FVector SentinelStart(int32 Index);

 // Builds walls, cover, lights, the light rig and markings, and spawns the sentinels.
 // Also spawns floor markers tagged ZS.SiteA and ZS.SiteB at the two site centres.
 // OutAllies (optional): AllyCount teammate bots for the player, built the same way.
 void Build(UWorld* World, TArray<TObjectPtr<AZSSentinel>>& OutSentinels, TArray<TObjectPtr<AZSSentinel>>* OutAllies=nullptr);
 inline constexpr int32 AllyCount=4;

 // Walking route from From to To around walls and cover, as world points (Z kept from From).
 // The last point is To. Returns false if there is no route. Costs about a millisecond:
 // don't call it every frame.
 bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath);
 // True if a bot can walk straight from From to To without touching walls or cover.
 bool IsWalkableLine(const FVector& From, const FVector& To);
}
