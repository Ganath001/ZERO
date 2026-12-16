# Runs automatically when the Zero Strike editor starts (Python Editor Script plugin).
# Imports the Stillpoint kit and baked architecture the first time, so its materials exist without any manual
# step. Delete /Game/Environment/Kit/Materials/M_ZSKit to make it run again on the next start.
import os
import runpy
import unreal

# Re-import when any of these is missing (the kit, its newest look, the baked architecture).
_CHECK = ["/Game/Environment/Kit/Materials/M_ZSKit",
          "/Game/Environment/Kit/Materials/MI_Kit_ConcreteFloor",
          "/Game/Environment/Stillpoint/SM_SP_ConcreteWarm"]
_SCRIPT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()),
                       "Tools", "EnvKit", "import_envkit.py")
_handle = None


def _import_kit_once(_dt):
    global _handle
    unreal.unregister_slate_post_tick_callback(_handle)
    try:
        missing = [p for p in _CHECK if not unreal.EditorAssetLibrary.does_asset_exist(p)]
        if missing and os.path.isfile(_SCRIPT):
            unreal.log("Zero Strike: importing the Stillpoint kit and architecture (missing %s)..." % missing[0])
            runpy.run_path(_SCRIPT, run_name="__main__")
    except Exception as e:  # never block the editor
        unreal.log_error("Zero Strike: shelter kit import failed: %s" % e)


# Wait for the first editor tick so the asset registry and Slate are up.
_handle = unreal.register_slate_post_tick_callback(_import_kit_once)
