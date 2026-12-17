"""Blender cleanup for a raw Hunyuan3D mesh (run headless).

  Tools\\Blender\\run_blender.cmd Tools\\Hunyuan3D\\clean_generated.py -- in.glb out.glb
      --length-cm 85 --tris 30000 [--long-axis x|y|z] [--flip]

Joins parts, puts the longest axis on +X (gun convention: muzzle +X; use --flip if the
muzzle ends up at -X), scales so that length = --length-cm, centres the bounding box on the
origin, merges duplicate verts, decimates to --tris, smooths with weighted normals, exports glb.
Prints the final size and triangle count so the result can be checked in numbers.
"""
import sys

import bpy
from mathutils import Matrix, Vector

import argparse

ap = argparse.ArgumentParser()
ap.add_argument("src"); ap.add_argument("dst")
ap.add_argument("--length-cm", type=float, default=100)
ap.add_argument("--tris", type=int, default=30000)
ap.add_argument("--long-axis", choices=["x", "y", "z"])
ap.add_argument("--flip", action="store_true")
args = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
src, dst, length_cm, tris, long_axis = args.src, args.dst, args.length_cm, args.tris, args.long_axis

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
for o in bpy.context.scene.objects:
    o.select_set(o in meshes)
bpy.context.view_layer.objects.active = meshes[0]
if len(meshes) > 1:
    bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

def bbox():
    vs = [ob.matrix_world @ v.co for v in ob.data.vertices]
    lo = Vector((min(v[i] for v in vs) for i in range(3)))
    hi = Vector((max(v[i] for v in vs) for i in range(3)))
    return lo, hi

lo, hi = bbox()
size = hi - lo
axis = "xyz".index(long_axis) if long_axis else max(range(3), key=lambda i: size[i])
if axis == 1:
    ob.data.transform(Matrix.Rotation(-1.5708, 4, "Z"))
elif axis == 2:
    ob.data.transform(Matrix.Rotation(1.5708, 4, "Y"))
if args.flip:
    ob.data.transform(Matrix.Rotation(3.14159, 4, "Z"))
lo, hi = bbox()
ob.data.transform(Matrix.Translation(-(lo + hi) / 2))
lo, hi = bbox()
ob.data.transform(Matrix.Scale(length_cm / 100.0 / (hi.x - lo.x), 4))

bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.remove_doubles(threshold=0.0002)
bpy.ops.mesh.normals_make_consistent(inside=False)
bpy.ops.object.mode_set(mode="OBJECT")

def tri_count():
    return sum(len(p.vertices) - 2 for p in ob.data.polygons)

if tri_count() > tris:
    m = ob.modifiers.new("Decimate", "DECIMATE")
    m.ratio = tris / tri_count()
    bpy.ops.object.modifier_apply(modifier=m.name)
bpy.ops.object.shade_smooth()
wn = ob.modifiers.new("WeightedNormal", "WEIGHTED_NORMAL")
bpy.ops.object.modifier_apply(modifier=wn.name)

lo, hi = bbox()
s = (hi - lo) * 100
print(f"[clean] {dst}: {s.x:.1f} x {s.y:.1f} x {s.z:.1f} cm, {tri_count()} tris")
bpy.ops.export_scene.gltf(filepath=dst, export_format="GLB", use_selection=False)
