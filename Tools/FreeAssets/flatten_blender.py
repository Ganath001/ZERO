# Run from Blender 5.3: blender -b --factory-startup --python Tools/FreeAssets/flatten_blender.py -- name=polyhaven_id[:node] ...
# Reads Poly Haven glTF downloads from D:/ZeroAssets/Models (fetched by D:/ZeroAssets/scripts/fetch.ps1) and writes
# Content/Environment/Props/Source/<name>/SM_<name>.gltf. Replaces flatten_gltf.py when numpy is not installed.
"""Poly Haven glTF -> one joined mesh, transforms applied, exported as SM_<name>.gltf for Unreal."""
import bpy, sys, os
args = sys.argv[sys.argv.index("--")+1:]
OUT = "D:/ZERO/Content/Environment/Props/Source"
JOBS = [a.split("=") for a in args]   # name=pid[:node]
for name, spec in JOBS:
    pid, _, node = spec.partition(":")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=f"D:/ZeroAssets/Models/{pid}/{pid}.gltf")
    keep = []
    for o in bpy.data.objects:
        if o.type != 'MESH': continue
        if node:
            p = o
            while p and p.name != node: p = p.parent
            if not p: continue
        keep.append(o)
    for o in list(bpy.data.objects):
        if o not in keep: bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.object.select_all(action='DESELECT')
    for o in keep: o.select_set(True)
    bpy.context.view_layer.objects.active = keep[0]
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    if len(keep) > 1: bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active; o.name = "SM_" + name
    bpy.ops.object.origin_set(type='ORIGIN_GEOMETRY', center='BOUNDS'); o.location = (0, 0, 0)
    d = os.path.join(OUT, name); os.makedirs(d, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(d, "SM_" + name + ".gltf"), export_format='GLTF_SEPARATE',
                              use_selection=True, export_apply=True, export_texture_dir="")
    dm = o.dimensions * 100
    print("ZSF", name, "%.0fx%.0fx%.0f" % (dm.x, dm.y, dm.z))
