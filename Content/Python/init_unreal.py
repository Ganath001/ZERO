# Runs automatically when the Zero Strike editor starts (Python Editor Script plugin).
# Imports the Stillpoint shelter kit the first time, so its materials exist without any manual
# step. Delete /Game/Environment/Kit/Materials/M_ZSKit to make it run again on the next start.
import os
import runpy
import unreal

_KIT_MASTER = "/Game/Environment/Kit/Materials/M_ZSKit"
_SCRIPT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()),
                       "Tools", "EnvKit", "import_envkit.py")
_handle = None


def _import_kit_once(_dt):
    global _handle
    unreal.unregister_slate_post_tick_callback(_handle)
    try:
        if not unreal.EditorAssetLibrary.does_asset_exist(_KIT_MASTER) and os.path.isfile(_SCRIPT):
            unreal.log("Zero Strike: importing the Stillpoint shelter kit (first run)...")
            runpy.run_path(_SCRIPT, run_name="__main__")
    except Exception as e:  # never block the editor
        unreal.log_error("Zero Strike: shelter kit import failed: %s" % e)


# Wait for the first editor tick so the asset registry and Slate are up.
_handle = unreal.register_slate_post_tick_callback(_import_kit_once)
