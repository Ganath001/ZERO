# Stillpoint facility kit and baked architecture

Stillpoint stays underground, now as a premium research facility: warm concrete with layered
panels, graphite wainscot, brushed-titanium rails and flanges, subtle teal accents, curved coves
into a mid-grey coffered ceiling with round ventilation ducts, reinforced round columns, rounded
equipment cover, mechanical blast doors in both spawns, glass observation windows (a lab behind
site A, a reactor control room behind site B), a reactor ring over site B and a security gate at
A main. The visible map is **modelled meshes**, not cubes: every edge is bevelled or rounded and
shaded with area-weighted, angle-limited normals. Layout and collision are unchanged.

Two parts:
- **Materials** (the kit): procedural PBR textures and `M_ZSKit` + `MI_Kit_<Look>`.
- **Architecture**: `Tools/EnvKit/bake_stillpoint.py` builds the meshes from
  `ZSStillpointLayout.h` into `Content/Environment/Stillpoint/Source/SM_SP_<Look>.glb`
  (one per material, about 660k triangles total, Nanite). In game, `ZSBaked` places them and
  `ZSArena` spawns only invisible collision for walls, columns, cover and props. Without the
  imported meshes (or with `zs.kit.Baked 0`) the old code-built shapes come back.

## How it gets into the game (no manual steps)

1. Open the project in the Unreal editor. `Content/Python/init_unreal.py` notices the kit or
   the baked meshes are missing and runs `Tools/EnvKit/import_envkit.py` once (progress bars
   show). It imports the textures, builds `M_ZSKit`, `M_ZSKitGlass` and one instance per look,
   then imports the baked meshes as `/Game/Environment/Stillpoint/SM_SP_<Look>` with Nanite.
2. Press Play. The Output Log says `Stillpoint: N baked meshes placed.`
3. Commit the new `.uasset` files under `Content/Environment/` (Git LFS).

After changing the layout: `python Tools/EnvKit/bake_stillpoint.py`, then re-run the import
script in the editor. Props, doors and windows are placed by the same rules in
`bake_stillpoint.py` and `ZSArena.cpp` (`Dress`, the Keep list): change both together.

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
| `Tools/EnvKit/meshlib.py`, `bake_stillpoint.py` | Mesh toolkit (rounded boxes, lathes, extrusions, weighted normals, .glb writer) and the Stillpoint bake |
| `Source/ZeroStrike/ZSBaked.h/.cpp` | Places the baked meshes; lines them up from their anchor bounds whatever axes the importer used |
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

ConcreteWarm, ConcreteRaw (rock walls), ConcreteCeiling (mid grey), ConcreteFloor, FloorPlate,
Graphite, GraphiteDark, Titanium, TealAccent, Rust, Copper, Wood, Hazard (blast-door edges only),
Screen, LedTeal, LedWarm (emissive), Glass (translucent, `M_ZSKitGlass`). Change colours or tile sizes in `LOOKS` in `import_envkit.py`; add a new look
there and in `EZSKit` + the table in `ZSKit.cpp`.

## Tuning

- `zs.kit.PropCollision 0` makes the wall props non-blocking (takes effect on the next round
  build). Props are at most about 32 cm deep, inside the gap the bots' navigation keeps from
  walls, but if a bot ever snags on one, use this and tell Claude where.

## Status

Not compiled or played yet: written in the cloud without Unreal. First thing to check on the
PC: the editor log after the first start (`EnvKit:` lines), then the material compiles, then a
Play run.
