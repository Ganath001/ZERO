#pragma once
#include "CoreMinimal.h"

class UMaterialInterface;

// The Stillpoint kit: one shared material per look (shelter paint, cinder block, riveted steel,
// checker tile, warm concrete, brushed titanium, LED strips, glass...). The materials are made in the
// editor by Tools/EnvKit/import_envkit.py, which Content/Python/init_unreal.py runs by itself
// the first time the editor opens. They are world-aligned, so they work on any box or
// cylinder without UVs. Until they exist, Get returns nullptr and the level keeps its flat
// fallback colours, so nothing breaks.
enum class EZSKit : uint8 {
 ConcreteWarm, ConcreteRaw, ConcreteCeiling, ConcreteFloor, FloorPlate, Graphite, GraphiteDark, Titanium, TealAccent,
 WallPaint, WallBand, CinderBlock, FloorTile, SteelGrey, SteelBlue, SteelYellow, SteelMint,
 Rust, Copper, Wood, Hazard, Screen, LedTeal, LedWarm, Glass,
 Count
};

namespace ZSKit {
 // The material for Look (/Game/Environment/Kit/Materials/MI_Kit_<Look>), or nullptr.
 UMaterialInterface* Get(EZSKit Look);
 // The look's name, e.g. TEXT("Titanium").
 const TCHAR* Name(EZSKit Look);
 // A flat sRGB colour (0xRRGGBB) close to Look, used when the kit isn't imported.
 uint32 Fallback(EZSKit Look);
 // Forget looks that weren't found, so the next Get looks again (call before each build).
 void Rescan();
 // True once the kit's materials are found.
 bool Available();
}
