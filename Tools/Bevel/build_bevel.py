"""Bevelled replacements for /Engine/BasicShapes/Cube and Cylinder (Zero Strike).

ZSArena scales a 100 cm unit cube to every wall and crate, so a single bevelled cube would
stretch its chamfer. Instead we bake variants per size bucket: each variant is modelled at a
representative real size, chamfered at a constant real width, then scaled back to the unit
shape. ZSArena picks the variant whose buckets match the requested size, so edges come out
about the same width everywhere. Run: blender -b --factory-startup --python build_bevel.py -- <out.fbx>
"""
import bpy, bmesh, sys, math, itertools

out = sys.argv[sys.argv.index("--") + 1]
# Bucket edges in cm (must match ZSBevel in ZSArena.cpp) and the size each bucket is modelled at.
REPS = [10.0, 60.0, 300.0, 1500.0]
TARGET = 2.5  # chamfer width in cm

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'
sc.unit_settings.scale_length = 0.01  # 1 Blender unit = 1 cm, so the unit shapes are 100 units
col = sc.collection

def finish(obj, w):
    bm = bmesh.new(); bm.from_mesh(obj.data)
    bmesh.ops.bevel(bm, geom=list(bm.edges), offset=w, segments=3, profile=0.5,
                    affect='EDGES', clamp_overlap=True, harden_normals=False)
    bm.to_mesh(obj.data); bm.free()
    obj.data.shade_smooth()
    m = obj.modifiers.new("wn", 'WEIGHTED_NORMAL'); m.keep_sharp = True; m.weight = 100
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier="wn")

def box(name, dims):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); col.objects.link(o)
    o.data.transform(__import__('mathutils').Matrix.Diagonal((*dims, 1)))
    finish(o, min(TARGET, 0.15 * min(dims)))
    o.data.transform(__import__('mathutils').Matrix.Diagonal((100/dims[0], 100/dims[1], 100/dims[2], 1)))
    uv = o.data.uv_layers.new(name="UVMap")
    # collision: exact unit box
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=100.0)
    cm = bpy.data.meshes.new("UCX_" + name + "_00"); bm.to_mesh(cm); bm.free()
    c = bpy.data.objects.new("UCX_" + name + "_00", cm); col.objects.link(c)
    return o

def cyl(name, d, h):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=48, radius1=0.5, radius2=0.5, depth=1.0)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); col.objects.link(o)
    M = __import__('mathutils').Matrix
    o.data.transform(M.Diagonal((d, d, h, 1)))
    # only chamfer the cap rims, not the 48 side seams
    bm = bmesh.new(); bm.from_mesh(o.data)
    rims = [e for e in bm.edges if abs(e.verts[0].co.z - e.verts[1].co.z) < 1e-6]
    bmesh.ops.bevel(bm, geom=rims, offset=min(TARGET, 0.15 * min(d, h)), segments=3, profile=0.5,
                    affect='EDGES', clamp_overlap=True)
    bm.to_mesh(o.data); bm.free()
    o.data.shade_smooth()
    o.data.transform(M.Diagonal((100/d, 100/d, 100/h, 1)))
    o.data.uv_layers.new(name="UVMap")
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=16, radius1=50, radius2=50, depth=100)
    cm = bpy.data.meshes.new("UCX_" + name + "_00"); bm.to_mesh(cm); bm.free()
    c = bpy.data.objects.new("UCX_" + name + "_00", cm); col.objects.link(c)
    return o

def paint_edges(o, cyl):
    """Vertex colour R=1 on chamfer faces (G=0 marks kit meshes; engine shapes read white). M_ZSKit wears paint there."""
    me = o.data
    ca = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    for p in me.polygons:
        n = p.normal
        if cyl:
            edge = 0.05 < abs(n.z) < 0.999
        else:
            edge = max(abs(n.x), abs(n.y), abs(n.z)) < 0.999
        for li in p.loop_indices:
            ca.data[li].color = (1.0 if edge else 0.0, 0.0, 0.0, 1.0)

for a, b, c in itertools.product(range(4), repeat=3):
    paint_edges(box("SM_BBox_%d%d%d" % (a, b, c), (REPS[a], REPS[b], REPS[c])), False)
for a, b in itertools.product(range(4), repeat=2):
    paint_edges(cyl("SM_BCyl_%d%d" % (a, b), REPS[a], REPS[b]), True)

bpy.ops.export_scene.fbx(filepath=out, use_selection=False, apply_unit_scale=True,
                         apply_scale_options='FBX_SCALE_UNITS', mesh_smooth_type='OFF',
                         use_mesh_modifiers=True, colors_type="SRGB", add_leaf_bones=False, axis_forward='X', axis_up='Z',
                         bake_space_transform=True)
print("ZSBEVEL wrote", out, len([o for o in col.objects if o.name.startswith("SM_")]), "meshes")
