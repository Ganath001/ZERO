"""Turn on Nanite for detailed static meshes under /Game/Environment.

Run in the Unreal editor: Tools > Execute Python Script, or
  py "<project>/Tools/Render/enable_nanite.py"
Meshes under /Game/Environment/Stillpoint are skipped: the environment kit's import script
already sets Nanite on them. Meshes below MIN_TRIANGLES stay non-Nanite (tiny props are
cheaper as regular meshes). Translucent or masked-heavy assets should be checked by hand.
"""
import unreal

ROOT = "/Game/Environment"
SKIP = ("/Game/Environment/Stillpoint",)
MIN_TRIANGLES = 2000

registry = unreal.AssetRegistryHelpers.get_asset_registry()
assets = registry.get_assets_by_path(ROOT, recursive=True)
changed = 0
for data in assets:
    if str(data.asset_class_path.asset_name) != "StaticMesh":
        continue
    path = str(data.package_name)
    if path.startswith(SKIP):
        continue
    mesh = data.get_asset()
    try:
        tris = mesh.get_num_triangles(0)
    except Exception:
        tris = MIN_TRIANGLES  # unknown: assume detailed
    settings = mesh.get_editor_property("nanite_settings")
    want = tris >= MIN_TRIANGLES
    if settings.enabled == want:
        continue
    settings.enabled = want
    mesh.set_editor_property("nanite_settings", settings)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    changed += 1
    unreal.log(f"enable_nanite: {path} ({tris} tris) -> {'on' if want else 'off'}")
unreal.log(f"enable_nanite: changed {changed} meshes")
