#pragma once
#include "CoreMinimal.h"

class UWorld;

// The Range: a separate firing range built next to Stillpoint (well outside its walls) for
// the RANGE mode in the main menu. Five lanes with targets at 10, 15, 20, 30 and 40 m, a
// shooting counter, distance stripes and wall labels, and its own lights. The targets are the
// match's sentinels moved here by AZSMode; in this mode no round is live, so they stand still
// and never shoot, and they pop back up 1.5 s after going down.
namespace ZSRange {
 inline const FVector Origin(9000,0,0);                 // front wall of the range, floor level
 inline const FVector PlayerSpot(9150,0,100);           // behind the counter, facing +X
 inline constexpr float LaneDistanceM[5]={10,15,20,30,40};
 inline constexpr float LaneY[5]={-800,-400,0,400,800};

 // Where target Index stands, in cm (same height convention as ZSArena::SentinelStart).
 FVector TargetSpot(int32 Index);
 // Builds the range. Call once per session (AZSMode::BeginSession).
 void Build(UWorld* World);
}
