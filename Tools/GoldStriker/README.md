# Gold Striker: one-time import (replaces the AK-9 Vermillion, slot 2)

Built in Blender from the Gemini "Gold Striker" concept, schematic and blockout script
(`Reference/`, `gemini_goldstriker_blockout.py`). `build_goldstriker.py` rebuilds the model
(`python build_goldstriker.py --render`, with Blender's Python / the `bpy` module).

Source files: `Content/Weapons/GoldStriker/Source/` — `SM_GoldStriker.glb` (v2, 38.9k triangles,
6 slots: Black, Carbon, Gold, NeonGold, NeonPurple, Smoke) and two tiling detail maps.

1. Open the project in Unreal and let it compile.
2. Tools > Execute Python Script > `Tools/GoldStriker/import_goldstriker.py`.
3. Press Play. Key 2 is the GOLD STRIKER.

Until it is imported the game falls back to the Vermillion mesh (if imported), then the stand-in.
While the Gold Striker exists it uses its own fitted view model with gloves, not the generic
arms rifle. Fix orientation/size live with `zs.vm.Yaw / Pitch / Roll / Offset / Length`
(see Tools/Vermillion/README.md).

## Aiming down sights (red dot)

The optic window is open with a glowing dot at its centre (schematic u=689, v=29). ZSViewWeapon
puts that point on the screen centre while right mouse is held, with the eye `zs.vm.EyeRelief`
(12 cm) behind the optic; the HUD crosshair hides while aiming. If a rebuilt model moves the
optic, update `GoldStrikerSight` in ZSViewWeapon.cpp or try `zs.vm.Sight "fx fy fz"` live.
