# Gold Striker: one-time import (replaces the AK-9 Vermillion, slot 2)

Built in Blender from the Gemini "Gold Striker" concept, schematic and blockout script
(`Reference/`, `gemini_goldstriker_blockout.py`). `build_goldstriker.py` rebuilds the model
(`python build_goldstriker.py --render`, with Blender's Python / the `bpy` module).

Source files: `Content/Weapons/GoldStriker/Source/` — `SM_GoldStriker.glb` (31.6k triangles,
5 slots: Black, Carbon, Gold, NeonGold, NeonPurple) and two tiling detail maps.

1. Open the project in Unreal and let it compile.
2. Tools > Execute Python Script > `Tools/GoldStriker/import_goldstriker.py`.
3. Press Play. Key 2 is the GOLD STRIKER.

Until it is imported the game falls back to the Vermillion mesh (if imported), then the stand-in.
While the Gold Striker exists it uses its own fitted view model with gloves, not the generic
arms rifle. Fix orientation/size live with `zs.vm.Yaw / Pitch / Roll / Offset / Length`
(see Tools/Vermillion/README.md).
