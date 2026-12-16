import math
import bpy
import bmesh
from mathutils import Vector, Euler

# ==============================================================================
# GOLD STRIKER — ZERO STRIKE (UE5) BLENDER BLOCKOUT SCRIPT
# (Copied from the Gemini chat "UE5 Weapon Modeling"; indentation restored.)
# Target UE5 Path: Content/Weapons/GoldStriker/
# Units: Metric (1.0 Blender unit = 1 meter -> exports cleanly as 100 cm in UE5)
# ==============================================================================

COLLECTION_NAME = "GoldStriker_UE5"

# 1. Clean or create target collection
if COLLECTION_NAME in bpy.data.collections:
    col = bpy.data.collections[COLLECTION_NAME]
    for obj in list(col.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
else:
    col = bpy.data.collections.new(COLLECTION_NAME)
    bpy.context.scene.collection.children.link(col)


# 2. Helper: Create PBR Material Placeholders
def get_or_create_material(name, base_color, metallic=0.0, roughness=0.5, emission_color=None, emission_strength=0.0):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = base_color
        bsdf.inputs["Metallic"].default_value = metallic
        bsdf.inputs["Roughness"].default_value = roughness
        if emission_color and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = emission_color
            bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


mat_black = get_or_create_material("M_GoldStriker_MatteBlack", (0.04, 0.04, 0.05, 1.0), metallic=0.2, roughness=0.55)
mat_gold = get_or_create_material("M_GoldStriker_MetallicGold", (0.85, 0.65, 0.22, 1.0), metallic=1.0, roughness=0.25)
mat_neon_gold = get_or_create_material(
    "M_GoldStriker_NeonGold", (1.0, 0.78, 0.25, 1.0), metallic=0.0, roughness=0.2,
    emission_color=(1.0, 0.72, 0.18, 1.0), emission_strength=8.0
)
mat_neon_purple = get_or_create_material(
    "M_GoldStriker_NeonPurple", (0.62, 0.22, 1.0, 1.0), metallic=0.0, roughness=0.2,
    emission_color=(0.68, 0.2, 1.0, 1.0), emission_strength=10.0
)


def finalize_obj(obj, mat, bevel_width=0.002, bevel_segments=2):
    # Link exclusively to GoldStriker_UE5 collection
    for c in list(obj.users_collection):
        c.objects.unlink(obj)
    col.objects.link(obj)
    obj.data.materials.append(mat)
    # Apply scale/rotation
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    # Subtle hard-surface bevel for crisp UE5 edge highlights
    if bevel_width > 0:
        bev = obj.modifiers.new(name="Bevel", type='BEVEL')
        bev.width = bevel_width
        bev.segments = bevel_segments
        bev.limit_method = 'ANGLE'
    return obj


def add_box(name, size, loc, rot=(0, 0, 0), mat=mat_black, bevel=0.003):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    return finalize_obj(obj, mat, bevel_width=bevel)


def add_cyl(name, radius, depth, loc, rot=(0, math.pi/2, 0), verts=32, mat=mat_black, bevel=0.0015):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=radius, depth=depth, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    return finalize_obj(obj, mat, bevel_width=bevel)


# ==============================================================================
# 3. BUILD MODULAR GEOMETRY (Facing +X, Z-Up)
# ==============================================================================

# --- RECEIVER (Upper & Lower) ---
upper_rec = add_box("SM_Receiver_Upper", (0.34, 0.048, 0.068), (0.04, 0.0, 0.035), mat=mat_black, bevel=0.004)
lower_rec = add_box("SM_Receiver_Lower", (0.20, 0.042, 0.052), (-0.01, 0.0, -0.022), mat=mat_black, bevel=0.003)

# Raised Metallic Gold Trim Rails (Side accents protruding slightly)
add_box("SM_Receiver_GoldTrim_TopL", (0.31, 0.008, 0.012), (0.05, 0.026, 0.058), mat=mat_gold, bevel=0.002)
add_box("SM_Receiver_GoldTrim_TopR", (0.31, 0.008, 0.012), (0.05, -0.026, 0.058), mat=mat_gold, bevel=0.002)
add_box("SM_Receiver_GoldAccent_Lower", (0.12, 0.046, 0.014), (0.05, 0.0, -0.032), mat=mat_gold, bevel=0.002)

# Glowing Neon Energy Strips (Gold & Purple accents)
add_box("SM_NeonStrip_Gold_L", (0.18, 0.003, 0.005), (0.10, 0.0255, 0.035), mat=mat_neon_gold, bevel=0.0)
add_box("SM_NeonStrip_Gold_R", (0.18, 0.003, 0.005), (0.10, -0.0255, 0.035), mat=mat_neon_gold, bevel=0.0)
add_box("SM_NeonStrip_Purple_L", (0.14, 0.003, 0.005), (-0.05, 0.0255, 0.042), mat=mat_neon_purple, bevel=0.0)
add_box("SM_NeonStrip_Purple_R", (0.14, 0.003, 0.005), (-0.05, -0.0255, 0.042), mat=mat_neon_purple, bevel=0.0)

# --- HANDGUARD & BARREL ---
handguard = add_box("SM_Handguard", (0.24, 0.046, 0.058), (0.25, 0.0, 0.028), mat=mat_black, bevel=0.004)
add_box("SM_Handguard_GoldShroud", (0.20, 0.050, 0.016), (0.25, 0.0, 0.048), mat=mat_gold, bevel=0.002)
barrel = add_cyl("SM_Barrel", radius=0.010, depth=0.14, loc=(0.36, 0.0, 0.035), mat=mat_gold, bevel=0.001)

# --- SUPPRESSOR ---
suppressor = add_cyl("SM_Suppressor", radius=0.023, depth=0.22, loc=(0.48, 0.0, 0.035), mat=mat_black, bevel=0.002)
add_cyl("SM_Suppressor_GoldRing_Rear", radius=0.0245, depth=0.014, loc=(0.39, 0.0, 0.035), mat=mat_neon_gold, bevel=0.001)
add_cyl("SM_Suppressor_GoldRing_Front", radius=0.0245, depth=0.010, loc=(0.57, 0.0, 0.035), mat=mat_neon_gold, bevel=0.001)

# --- PICATINNY RAIL & HOLO OPTIC ---
rail_base = add_box("SM_Picatinny_Rail", (0.48, 0.024, 0.008), (0.10, 0.0, 0.072), mat=mat_black, bevel=0.001)
for i in range(18):
    add_box(f"SM_RailTooth_{i:02d}", (0.012, 0.025, 0.005), (-0.12 + i * 0.026, 0.0, 0.077), mat=mat_gold if i % 4 == 0 else mat_black, bevel=0.0005)

optic_mount = add_box("SM_Optic_Mount", (0.075, 0.034, 0.018), (0.02, 0.0, 0.088), mat=mat_black, bevel=0.002)
optic_hood = add_box("SM_Optic_Hood", (0.055, 0.038, 0.042), (0.02, 0.0, 0.115), mat=mat_gold, bevel=0.003)
optic_glass = add_box("SM_Optic_Lens", (0.004, 0.028, 0.028), (0.02, 0.0, 0.115), mat=mat_neon_purple, bevel=0.0)

# --- MAGAZINE (Detachable with pivot at top entry) ---
mag = add_box("SK_Magazine", (0.068, 0.028, 0.175), (0.055, 0.0, -0.115), rot=(0, math.radians(-12), 0), mat=mat_black, bevel=0.003)
add_box("SM_Mag_NeonCore", (0.018, 0.030, 0.12), (0.055, 0.0, -0.115), rot=(0, math.radians(-12), 0), mat=mat_neon_purple, bevel=0.001)
bpy.context.scene.cursor.location = Vector((0.045, 0.0, -0.035))
bpy.context.view_layer.objects.active = mag
bpy.ops.object.origin_set(type='ORIGIN_CURSOR')

# --- GRIP & TRIGGER ---
grip = add_box("SM_Grip", (0.042, 0.030, 0.125), (-0.095, 0.0, -0.085), rot=(0, math.radians(18), 0), mat=mat_black, bevel=0.004)
add_box("SM_Grip_GoldBack", (0.012, 0.032, 0.110), (-0.112, 0.0, -0.088), rot=(0, math.radians(18), 0), mat=mat_gold, bevel=0.002)

trigger = add_box("SK_Trigger", (0.010, 0.006, 0.028), (-0.032, 0.0, -0.048), rot=(0, math.radians(-15), 0), mat=mat_gold, bevel=0.001)
bpy.context.scene.cursor.location = Vector((-0.032, 0.0, -0.034))
bpy.context.view_layer.objects.active = trigger
bpy.ops.object.origin_set(type='ORIGIN_CURSOR')

# --- CHARGING HANDLE (Animated pivot) ---
ch_handle = add_box("SK_Charging_Handle", (0.045, 0.068, 0.012), (0.20, 0.0, 0.052), mat=mat_gold, bevel=0.002)
bpy.context.scene.cursor.location = Vector((0.20, 0.0, 0.052))
bpy.context.view_layer.objects.active = ch_handle
bpy.ops.object.origin_set(type='ORIGIN_CURSOR')

# --- STOCK ---
buffer_tube = add_cyl("SM_Stock_BufferTube", radius=0.016, depth=0.14, loc=(-0.19, 0.0, 0.032), mat=mat_gold, bevel=0.001)
stock_body = add_box("SM_Stock_Body", (0.16, 0.038, 0.055), (-0.26, 0.0, 0.025), mat=mat_black, bevel=0.004)
stock_butt = add_box("SM_Stock_Buttplate", (0.022, 0.042, 0.125), (-0.34, 0.0, -0.005), mat=mat_gold, bevel=0.003)
stock_strut = add_box("SM_Stock_LowerStrut", (0.14, 0.024, 0.018), (-0.26, 0.0, -0.032), rot=(0, math.radians(18), 0), mat=mat_gold, bevel=0.002)

# Reset 3D cursor to world origin
bpy.context.scene.cursor.location = Vector((0.0, 0.0, 0.0))

print(f"[Gold Striker] Blockout complete in collection '{COLLECTION_NAME}'. Ready for FBX export to UE5.")
