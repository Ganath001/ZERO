#pragma once
#include "CoreMinimal.h"

class UWorld;

// Draw-call reduction for maps built at runtime from many small mesh actors.
//
// Consolidate() merges every plain AStaticMeshActor in the world into one static
// hierarchical-instanced actor per group of (mesh, material, collision profile, cast shadow,
// first tag). Collision, shadows and looks stay the same; the hundreds of separate actors
// that ZSArena/ZSRange spawn become a few dozen instanced draws.
//
// An actor is left alone when it is:
//  - a subclass of AStaticMeshActor (sentinels, anything with behaviour),
//  - attached to something or has something attached,
//  - hidden in game, or uses more than one material,
//  - tagged "ZS.NoInstance", any other "ZS." tag (markers gameplay looks up by location),
//    or "Floor" (ZSTactics reads its bounds).
// The group actor carries the group's first tag, so hiding every actor tagged
// "SpawnBarrier" still hides the barrier. Safe to call more than once.
namespace ZSInstancer {
 // Returns how many actors were merged. Groups smaller than MinGroup stay as they are.
 int32 Consolidate(UWorld* World, int32 MinGroup=2);
}
