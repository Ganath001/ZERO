"""Structural kit for Stillpoint: steel I-beam, wall panel, pipe clamp. 1 unit = 1 cm.
Run: blender -b --factory-startup --python build_structure.py -- <out.fbx> [render.png]"""
import bpy, bmesh, sys, math
from mathutils import Matrix, Vector
args = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; sc.unit_settings.scale_length = 0.01
col = sc.collection

def obj(name, bm):
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); col.objects.link(o); return o

def cube(bm, c, s):
    r = bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.transform(bm, matrix=Matrix.Translation(c) @ Matrix.Diagonal((*s, 1)), verts=r["verts"])

def finish(o, w=0.6, seg=2):
    m = o.modifiers.new("b", 'BEVEL'); m.width = w; m.segments = seg; m.limit_method = 'ANGLE'; m.harden_normals = True
    o.data.shade_smooth()
    wn = o.modifiers.new("wn", 'WEIGHTED_NORMAL'); wn.keep_sharp = True
    bpy.context.view_layer.objects.active = o
    for n in ("b", "wn"): bpy.ops.object.modifier_apply(modifier=n)
    o.data.uv_layers.new(name="UVMap")

# I-beam: 100 long on X (scaled along X by the game), 30 tall, 16 wide flanges, centred.
bm = bmesh.new()
cube(bm, (0, 0, 13.6), (100, 16, 2.8)); cube(bm, (0, 0, -13.6), (100, 16, 2.8)); cube(bm, (0, 0, 0), (100, 1.4, 24.4))
for x in ():  # no end plates: the game butts beams into walls
    cube(bm, (x, 0, 0), (2, 18, 30))
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.01)
o = obj("SM_IBeam", bm); finish(o, 0.4)

# Wall panel: 200 wide (Y) x 300 tall (Z) x 6 deep (X faces +X), chamfered frame, inset plate,
# angled seam and bolt heads. Pivot at the back centre so it sits on a wall face.
bm = bmesh.new()
cube(bm, (3, 0, 0), (6, 200, 300))
o = obj("SM_WallPanel", bm)
bm = bmesh.new(); bm.from_mesh(o.data)
front = [f for f in bm.faces if f.normal.x > 0.9][0]
r = bmesh.ops.inset_region(bm, faces=[front], thickness=9, depth=-1.6)
inner = front
r = bmesh.ops.inset_region(bm, faces=[inner], thickness=1.2, depth=1.0)
bm.to_mesh(o.data); bm.free()
# seam cut: thin diagonal groove as a separate bevelled strip proud of the plate
sb = bmesh.new(); cube(sb, (6.6, 0, -40), (1.2, 176, 2.2)); cube(sb, (6.6, 0, 70), (1.2, 176, 2.2))

for y in (-88, 88):
    for z in (-138, 138):
        bmesh.ops.create_cone(sb, cap_ends=True, segments=10, radius1=2.2, radius2=1.6, depth=1.4,
                              matrix=Matrix.Translation((7, y, z)) @ Matrix.Rotation(math.radians(90), 4, 'Y'))
seam = obj("tmp", sb)
seam.data.transform(Matrix.Identity(4))
bpy.context.view_layer.objects.active = o
o.select_set(True); seam.select_set(True); bpy.ops.object.join()
finish(o, 0.5)

# Pipe clamp / bracket: U strap with base plate, 20 cm pipe, sits at origin.
bm = bmesh.new()
bmesh.ops.create_cone(bm, cap_ends=True, segments=24, radius1=12.5, radius2=12.5, depth=5, matrix=Matrix.Rotation(math.radians(90), 4, "Y"))
cube(bm, (0, 0, -16), (5, 34, 4))
o = obj("SM_PipeClamp", bm); finish(o, 0.4)

for o in list(col.objects): o.select_set(o.name.startswith("SM_"))
bpy.ops.export_scene.fbx(filepath=args[0], use_selection=False, apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS',
                         mesh_smooth_type='OFF', add_leaf_bones=False, axis_forward='X', axis_up='Z', bake_space_transform=True)
if len(args) > 1:
    # quick preview render
    import random
    sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
    mat = bpy.data.materials.new("m"); mat.diffuse_color = (0.6, 0.62, 0.65, 1)
    mat.use_nodes = True; mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.55, 0.57, 0.6, 1)
    mat.node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 0.6
    mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.35
    pos = {"SM_IBeam": (0, -150, 150), "SM_WallPanel": (0, 80, 150), "SM_PipeClamp": (0, -150, 60)}
    for o in col.objects:
        o.data.materials.append(mat); o.location = pos.get(o.name, (0,0,0))
        if o.name == "SM_IBeam": o.scale = (2.5, 1, 1)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); col.objects.link(cam); sc.camera = cam
    cam.location = (560, -120, 240); cam.rotation_euler = (math.radians(78), 0, math.radians(78)); cam.data.lens = 35
    cam.data.clip_end = 10000
    for loc, e in (((500, -300, 500), 3000000), ((400, 300, 100), 1200000)):
        l = bpy.data.objects.new("l", bpy.data.lights.new("l", 'AREA')); l.data.energy = e; l.data.size = 200
        l.location = loc; l.rotation_euler = (Vector((0, 0, 150)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); col.objects.link(l)
    sc.world = bpy.data.worlds.new("w"); sc.world.color = (0.05, 0.05, 0.06)
    sc.render.resolution_x, sc.render.resolution_y = 1200, 700
    sc.render.filepath = args[1]; bpy.ops.render.render(write_still=True)
print("ZSSTRUCT ok")
