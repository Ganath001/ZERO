# Runs automatically when the Zero Strike editor starts (Python Editor Script plugin).
# 1. Imports the Stillpoint shelter kit (wall, floor and metal materials) when its textures
#    change version, so its materials exist without any manual step.
# 2. Copies Unreal's free template characters, arms, weapons and animations into the project
#    and imports the Poly Haven props (Tools/FreeAssets/import_free_assets.py).
# 3. Builds the effect textures and materials (Tools/VFX/build_vfx.py).
# Each step leaves a marker in Saved/ZeroStrike; delete it to run that step again.
import os
import runpy
import unreal

KIT_VERSION = 4        # weathered photo sets, grime / floor dirt / soot / edge wear, anti-tiling
FREE_VERSION = 2       # must match VERSION in import_free_assets.py (2: plant-room clutter and ducts)

_PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
_SAVED = os.path.join(_PROJECT, "Saved", "ZeroStrike")
_KIT = os.path.join(_PROJECT, "Tools", "EnvKit", "import_envkit.py")
_FREE = os.path.join(_PROJECT, "Tools", "FreeAssets", "import_free_assets.py")
_handle = None


def _step(name, script, marker):
    path = os.path.join(_SAVED, marker)
    if os.path.isfile(path) or not os.path.isfile(script):
        return
    try:
        unreal.log("Zero Strike: %s (first run, this can take a few minutes)..." % name)
        runpy.run_path(script, run_name="__main__")
        os.makedirs(_SAVED, exist_ok=True)
        with open(path, "w") as f:
            f.write("ok\n")
    except Exception as e:  # never block the editor
        unreal.log_error("Zero Strike: %s failed: %s" % (name, e))


def _first_tick(_dt):
    unreal.unregister_slate_post_tick_callback(_handle)
    _step("importing the shelter kit materials", _KIT, "envkit_v%d.done" % KIT_VERSION)
    architecture = os.path.join(_PROJECT, "Tools", "Stillpoint", "import_arch.py")
    _step("installing Stillpoint architecture", architecture, "stillpoint_arch_v2.done")
    _step("adding free characters, weapons and props", _FREE, "free_assets_v%d.done" % FREE_VERSION)
    veil = os.path.join(_PROJECT, "Art", "Veil", "import_veil.py")
    _step("building Veil from the rigged FBX", veil, "veil_azure_v2.done")
    bevel = os.path.join(_PROJECT, "Tools", "Bevel", "import_bevel.py")
    _step("importing the bevelled shape kit", bevel, "bevel_kit_v1.done")
    vfx = os.path.join(_PROJECT, "Tools", "VFX", "build_vfx.py")
    _step("building effect materials (impacts, smoke, muzzle flash, screen effects)", vfx, "vfx_v1.done")


# Wait for the first editor tick so the asset registry and Slate are up.
# Asset factories need an editor world. Never run imports during standalone play.
if '-game' not in unreal.SystemLibrary.get_command_line().lower().split():
    _handle = unreal.register_slate_post_tick_callback(_first_tick)
