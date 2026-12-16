# Third-party assets

Everything here is free to use in this game. Sources and licences:

## Poly Haven (CC0, public domain, no credit required) — https://polyhaven.com/license
Downloaded by `Tools/FreeAssets/fetch_polyhaven.py`.

**Textures** (`Content/Environment/Kit/Source/Textures`, 2K):

| Kit set | Poly Haven asset |
|---|---|
| ShelterWall | [plastered_wall_04](https://polyhaven.com/a/plastered_wall_04) |
| CinderBlock | [concrete_wall_004](https://polyhaven.com/a/concrete_wall_004) |
| Concrete | [concrete_floor_worn_001](https://polyhaven.com/a/concrete_floor_worn_001) |
| FloorTile | [floor_tiles_06](https://polyhaven.com/a/floor_tiles_06) |
| RivetSteel | [metal_plate_02](https://polyhaven.com/a/metal_plate_02) |
| Rust | [rusty_metal_02](https://polyhaven.com/a/rusty_metal_02) |
| Wood | [plywood](https://polyhaven.com/a/plywood) |

(Hazard stripes are still Claude-generated.)

Weathered sets added in the visual overhaul (2026-12-16): GrimeWall
[dirty_concrete](https://polyhaven.com/a/dirty_concrete), PaintBand
[painted_concrete](https://polyhaven.com/a/painted_concrete), Brick
[painted_worn_brick](https://polyhaven.com/a/painted_worn_brick), GarageFloor
[garage_floor](https://polyhaven.com/a/garage_floor), Ceiling
[concrete_wall_008](https://polyhaven.com/a/concrete_wall_008), PlateSteel
[metal_plate](https://polyhaven.com/a/metal_plate), BluePlate
[blue_metal_plate](https://polyhaven.com/a/blue_metal_plate), GreenSteel
[green_metal_rust](https://polyhaven.com/a/green_metal_rust), Grime (stain map)
[concrete_floor_damaged_01](https://polyhaven.com/a/concrete_floor_damaged_01).

Overhaul props (2K, flattened with `Tools/FreeAssets/flatten_blender.py`): ducts, brace and vent
from [modular_airduct_rectangular_01](https://polyhaven.com/a/modular_airduct_rectangular_01),
pipe from [modular_pipes](https://polyhaven.com/a/modular_pipes), cable from
[modular_electric_cables](https://polyhaven.com/a/modular_electric_cables),
[cardboard_box_01](https://polyhaven.com/a/cardboard_box_01), [cement_bag](https://polyhaven.com/a/cement_bag),
[trashbag](https://polyhaven.com/a/trashbag), [plastic_crate_01](https://polyhaven.com/a/plastic_crate_01),
[industrial_pastic_container](https://polyhaven.com/a/industrial_pastic_container),
[propane_tank](https://polyhaven.com/a/propane_tank), [old_tyre](https://polyhaven.com/a/old_tyre),
[metal_tool_chest](https://polyhaven.com/a/metal_tool_chest), [can_rusted](https://polyhaven.com/a/can_rusted).

**Props** (`Content/Environment/Props/Source`, 1K textures):
[wooden_military_crate](https://polyhaven.com/a/wooden_military_crate),
[old_military_crate](https://polyhaven.com/a/old_military_crate),
[Barrel_01](https://polyhaven.com/a/Barrel_01),
[mounted_fluorescent_lights](https://polyhaven.com/a/mounted_fluorescent_lights),
[korean_fire_extinguisher_01](https://polyhaven.com/a/korean_fire_extinguisher_01),
[metal_jerrycan_green](https://polyhaven.com/a/metal_jerrycan_green),
[steel_frame_shelves_01](https://polyhaven.com/a/steel_frame_shelves_01).

## Unreal Engine template content (Epic Games)
The enemy soldier body (Manny/Quinn mannequin), first-person arms, rifle and their
animations come from the template content that ships with every Unreal Engine install
(`<Engine>/Templates`). `Tools/FreeAssets/import_free_assets.py` copies them into this project
on the first editor start; they are not stored in git. Epic's EULA allows using them in
Unreal Engine projects, including commercial ones.

## Claude-made
AK-9 Vermillion rifle, `Sentinel.zsm` fallback body, synthesized sounds, generated hazard
texture: made for this project.
