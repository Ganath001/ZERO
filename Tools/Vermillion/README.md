# AK-9 Vermillion: one-time import

The rifle's source files live in `Content/Weapons/Vermillion/Source/` (plain git; `.uasset` and `.umap` files you save use Git LFS):
`SM_AK9_Vermillion.glb` (about 114k triangles, five material slots) and two tileable
detail textures. The game looks for the imported mesh at
`/Game/Weapons/Vermillion/SM_AK9_Vermillion`. Until it exists you get the old sphere stand-in,
so nothing breaks.

1. `git lfs install` once (for the `.uasset` files the import creates).
2. Open the project in Unreal and let it compile.
3. Tools > Execute Python Script, and pick `Tools/Vermillion/import_vermillion.py`.
   (The project enables the Python Editor Script plugin; restart the editor if it asks.)
4. Press Play. The Vermillion is the default rifle (key 2).

## Controls
Right mouse aims down sights, R reloads, Y inspects (turns the dragon side toward you).

## If it looks wrong in your hands
The view model lines itself up from the mesh's bounds. If it still comes in turned, fix it
live in the console (backtick key) and then tell Claude the values so they can be made default:

| Command | Use |
|---|---|
| `zs.vm.Yaw 180` | muzzle points backwards |
| `zs.vm.Roll 180` | upside down |
| `zs.vm.Pitch 10` | tilt up or down |
| `zs.vm.Offset 0 2 -1` | move it forward, right, up (cm) |
| `zs.vm.Length 64` | overall size (cm) |
