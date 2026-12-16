# Stillpoint shelter kit

Stillpoint stays an underground facility, dressed as an original retro fallout-shelter /
bunker: painted concrete with a teal lower band, cinder-block rock walls, riveted painted
steel, rusty pipes, worn two-tone vinyl floor tile in the spawn rooms and sites, hazard-striped
bumpers, round vault doors in both spawn rooms, and lockers, consoles with green screens,
barrels and supply shelves along the walls. Layout, collision of walls and cover, lanes,
sites and spawns are unchanged.

## How it gets into the game (no manual steps)

1. Open the project in the Unreal editor. `Content/Python/init_unreal.py` notices that
   `/Game/Environment/Kit/Materials/M_ZSKit` is missing and runs
   `Tools/EnvKit/import_envkit.py` once (a progress bar shows). It imports the textures,
   builds the master material `M_ZSKit` and one instance per look (`MI_Kit_WallPaint`, ...).
2. Press Play. `ZSArena.cpp` asks `ZSKit::Get` for each look and puts it on the level's
   shapes. The Output Log says `Stillpoint: N shelter prop spots, kit materials on`.
3. Commit the new `.uasset` files under `Content/Environment/Kit/` (Git LFS).

Before the import, or in a build without those assets, every piece falls back to a flat
colour close to its look, so nothing breaks. To re-import after changing textures or looks,
run `Tools/EnvKit/import_envkit.py` from Tools > Execute Python Script (it replaces what it
made), or delete `M_ZSKit` and restart the editor.

## Files

| Path | What |
|---|---|
| `Tools/EnvKit/gen_textures.py` | Generates every texture procedurally (numpy, scipy, Pillow). All original, no third-party assets. `python Tools/EnvKit/gen_textures.py [--only rust]` |
| `Content/Environment/Kit/Source/Textures/` | The generated 1024 px tileable maps: `_BC` base colour (sRGB), `_N` normal (DirectX), `_ORM` occlusion/roughness/metallic, `_M` paint mask (where the tint applies) |
| `Tools/EnvKit/import_envkit.py` | Editor import: textures, `M_ZSKit`, and the `LOOKS` table (texture set, paint colour, tile size, glow) |
| `Content/Python/init_unreal.py` | Runs the import on the first editor start |
| `Source/ZeroStrike/ZSKit.h/.cpp` | `EZSKit` looks, `ZSKit::Get` (loads `MI_Kit_<Look>`), flat fallbacks |
| `Source/ZeroStrike/ZSArena.cpp` | Uses the looks: walls, pillars, floor, ceiling, cover, pipes, vault doors, props (`Dress`) |

## The master material

`M_ZSKit` projects its textures in world space along the face's main axis, so it needs no
UVs and keeps the same texel density on every stretched box and cylinder the level is built
from. Parameters: `BaseColorTex`, `NormalTex`, `ORMTex`, `PaintMaskTex`, `Tint` (applied only
where the paint mask is white, so chipped spots stay bare concrete or steel), `TileSize` (cm
per texture repeat), `NormalStrength`, `EmissiveColor`. One shared instance per look keeps
the instancer's batches few.

## Looks

WallPaint (cream), WallBand (teal), CinderBlock, Concrete, ConcreteDark (ceiling), FloorTile,
SteelGrey, SteelBlue, SteelYellow, SteelMint, Rust, Copper, Wood, Hazard, Screen (green
glow), LampAmber. Change colours or tile sizes in `LOOKS` in `import_envkit.py`; add a new look
there and in `EZSKit` + the table in `ZSKit.cpp`.

## Tuning

- `zs.kit.PropCollision 0` makes the wall props non-blocking (takes effect on the next round
  build). Props are at most about 32 cm deep, inside the gap the bots' navigation keeps from
  walls, but if a bot ever snags on one, use this and tell Claude where.

## Status

Not compiled or played yet: written in the cloud without Unreal. First thing to check on the
PC: the editor log after the first start (`EnvKit:` lines), then the material compiles, then a
Play run.
