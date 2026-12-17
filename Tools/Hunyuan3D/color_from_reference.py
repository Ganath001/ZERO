"""Colour a generated mesh from an existing model's materials (run in Blender, headless).

  Tools\\Blender\\run_blender.cmd Tools\\Hunyuan3D\\color_from_reference.py -- gen.glb ref.glb out.glb
      [--render DIR] [--samples 64] [--smooth 2]

Both meshes should already be cleaned (clean_generated.py): longest axis on X, centred.
The script picks the flip of gen.glb that best fits ref.glb, stretches a copy of its points to
ref's bounding box, and gives every face the material of the closest ref face. A small majority
filter (--smooth passes) removes speckles on the large materials; thin emissive/gold lines are
left alone. Prints how much of the surface each material got and the fit error in cm.
"""
import argparse
import math
import os
import sys
from collections import Counter

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

ap = argparse.ArgumentParser()
ap.add_argument("gen"); ap.add_argument("ref"); ap.add_argument("out")
ap.add_argument("--render"); ap.add_argument("--samples", type=int, default=64)
ap.add_argument("--smooth", type=int, default=2)
a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])

bpy.ops.wm.read_factory_settings(use_empty=True)


def load(path, name):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    meshes = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for o in [o for o in bpy.data.objects if o not in before and o != ob]:
        bpy.data.objects.remove(o)
    ob.name = name
    return ob


def bbox(pts):
    lo = Vector((min(p[i] for p in pts) for i in range(3)))
    hi = Vector((max(p[i] for p in pts) for i in range(3)))
    return lo, hi


ref = load(a.ref, "Ref")
gen = load(a.gen, "Gen")
rv = [v.co.copy() for v in ref.data.vertices]
rlo, rhi = bbox(rv)
bvh = BVHTree.FromPolygons(rv, [tuple(p.vertices) for p in ref.data.polygons])
ref_mat = [p.material_index for p in ref.data.polygons]

centres = [p.center.copy() for p in gen.data.polygons]
cands = {"none": Matrix.Identity(3), "rotZ180": Matrix.Rotation(math.pi, 3, "Z"),
         "rotX180": Matrix.Rotation(math.pi, 3, "X"), "rotY180": Matrix.Rotation(math.pi, 3, "Y")}


def fit(rot):
    pts = [rot @ c for c in centres]
    lo, hi = bbox(pts)
    out = []
    for p in pts:
        q = Vector(((p[i] - lo[i]) / max(hi[i] - lo[i], 1e-6) * (rhi[i] - rlo[i]) + rlo[i] for i in range(3)))
        out.append(q)
    sample = out[:: max(1, len(out) // 4000)]
    err = sum((bvh.find_nearest(q)[3] or 0) for q in sample) / len(sample)
    return err, out


best = min(((fit(r)[0], k) for k, r in cands.items()))
err, pts = fit(cands[best[1]])
print(f"[color] orientation {best[1]}, mean fit error {err * 100:.2f} cm")

gen.data.materials.clear()
for m in ref.data.materials:
    gen.data.materials.append(m)
idx = []
for q in pts:
    loc, nrm, fi, d = bvh.find_nearest(q)
    idx.append(ref_mat[fi] if fi is not None else 0)

# Majority filter on the big flat materials only (keeps thin lines and neon).
names = [m.name for m in ref.data.materials]
keep = {i for i, n in enumerate(names) if any(k in n for k in ("Neon", "Gold"))}
nbr = [[] for _ in gen.data.polygons]
edge_faces = {}
for p in gen.data.polygons:
    for ek in p.edge_keys:
        edge_faces.setdefault(ek, []).append(p.index)
for fs in edge_faces.values():
    for f in fs:
        nbr[f].extend(x for x in fs if x != f)
for _ in range(a.smooth):
    new = idx[:]
    for f, ns in enumerate(nbr):
        if idx[f] in keep or not ns:
            continue
        c = Counter(idx[n] for n in ns).most_common(1)[0]
        if c[1] >= 2 and c[0] not in keep:
            new[f] = c[0]
    idx = new
for p, i in zip(gen.data.polygons, idx):
    p.material_index = i

area = Counter()
for p, i in zip(gen.data.polygons, idx):
    area[names[i]] += p.area
tot = sum(area.values())
print("[color] " + ", ".join(f"{n} {v / tot * 100:.0f}%" for n, v in area.most_common()))

bpy.data.objects.remove(ref)
bpy.ops.object.select_all(action="DESELECT")
gen.select_set(True)
gen.name = "SM_GoldStriker_HY"
os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
bpy.ops.export_scene.gltf(filepath=a.out, export_format="GLB", use_selection=True)
print(f"[color] wrote {a.out}")

if a.render:
    os.makedirs(a.render, exist_ok=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = a.samples
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = 1600, 900
    sc.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("Studio"); sc.world = w; w.use_nodes = True
    bg = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs[0].default_value = (0.03, 0.031, 0.036, 1)
    lo, hi = bbox([v.co for v in gen.data.vertices])
    c = (lo + hi) / 2
    L = hi.x - lo.x

    def look(o, loc, tgt):
        o.location = loc
        o.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    for name, off, power, size, col in (("Key", (0.3, 1.2, 0.9), 45, 0.9, (1, .95, .88)),
                                        ("Fill", (-0.9, 0.9, 0.2), 14, 1.2, (.8, .85, 1)),
                                        ("Rim", (0.2, -1.0, 0.8), 40, 0.8, (.85, .8, 1)),
                                        ("Top", (0.1, 0.1, 1.3), 14, 1.5, (1, 1, 1))):
        ld = bpy.data.lights.new(name, "AREA"); ld.energy = power; ld.size = size; ld.color = col
        lo_ = bpy.data.objects.new(name, ld); sc.collection.objects.link(lo_)
        look(lo_, c + Vector(off), c)

    def cam(name, loc, ortho=None):
        cd = bpy.data.cameras.new(name)
        if ortho:
            cd.type = "ORTHO"; cd.ortho_scale = ortho
        co = bpy.data.objects.new(name, cd); sc.collection.objects.link(co)
        look(co, loc, c)
        return co

    # The gun's right side faces -Y by convention; render from the side that shows most detail.
    for nm, co in (("render_side.png", cam("Side", c + Vector((0, 3.0, 0)), ortho=L * 1.12)),
                   ("render_side_other.png", cam("Side2", c + Vector((0, -3.0, 0)), ortho=L * 1.12)),
                   ("render_hero.png", cam("Hero", c + Vector((-0.68, 1.12, 0.3))))):
        sc.camera = co
        sc.render.filepath = os.path.join(a.render, nm)
        bpy.ops.render.render(write_still=True)
    print(f"[color] renders in {a.render}")
