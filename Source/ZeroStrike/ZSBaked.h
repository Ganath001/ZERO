#pragma once
#include "CoreMinimal.h"

class UWorld;

// Stillpoint's baked architecture: modelled, bevelled meshes made from the layout by
// Tools/EnvKit/bake_stillpoint.py (one mesh per kit look, /Game/Environment/Stillpoint/SM_SP_*).
// When they are imported, ZSArena builds only invisible collision for walls, cover, columns and
// props and these meshes provide everything you see. Console: zs.kit.Baked 0 falls back to the
// code-built shapes.
namespace ZSBaked {
 // Every baked mesh is padded with two tiny triangles to exactly these bounds (cm, world).
 // Spawn uses them to line the mesh up whatever axes and scale the importer chose.
 // Must match ANCHOR_MIN / ANCHOR_MAX in bake_stillpoint.py.
 inline const FVector AnchorMin(-6000,-9000,-800);
 inline const FVector AnchorMax(7000,8000,1600);

 // True when the baked meshes are imported and zs.kit.Baked is on.
 bool Available();
 // Spawns one actor per baked mesh (no collision, tagged ZS.Baked). Returns how many.
 int32 Spawn(UWorld* World);
}
