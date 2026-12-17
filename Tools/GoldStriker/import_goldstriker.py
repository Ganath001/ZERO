"""One-time import of the Gold Striker rifle (replaces the AK-9 Vermillion in slot 2).

Run inside the Unreal Editor (Tools > Execute Python Script):
    py "<project>/Tools/GoldStriker/import_goldstriker.py"

Imports Content/Weapons/GoldStriker/Source/SM_GoldStriker.glb and two tiling detail textures
into /Game/Weapons/GoldStriker, builds a master material with a softly pulsing emissive (and a
ShotBoost flare the game drives on every shot), one instance per mesh slot, and saves.
Safe to run again.
"""
import os
import unreal

DEST = "/Game/Weapons/GoldStriker"
MESH_NAME = "SM_GoldStriker"
SRC = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()),
                   "Weapons", "GoldStriker", "Source")

assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def import_file(path, dest, name=None):
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = dest
    if name:
        task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    return list(task.imported_object_paths or [])


def load(path):
    return assets.load_asset(path) if assets.does_asset_exist(path) else None


# ---------- textures ----------
import_file(os.path.join(SRC, "T_GoldStriker_Detail_N.png"), DEST + "/Textures")
import_file(os.path.join(SRC, "T_GoldStriker_Detail_R.png"), DEST + "/Textures")
tex_n = load(DEST + "/Textures/T_GoldStriker_Detail_N")
tex_r = load(DEST + "/Textures/T_GoldStriker_Detail_R")
if tex_n:
    tex_n.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    tex_n.set_editor_property("srgb", False)
if tex_r:
    tex_r.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    tex_r.set_editor_property("srgb", False)

# ---------- mesh ----------
imported = import_file(os.path.join(SRC, MESH_NAME + ".glb"), DEST + "/Import")
mesh = None
for p in list(imported) + list(assets.list_assets(DEST + "/Import", recursive=True)):
    a = unreal.load_asset(p.split(".")[0]) if isinstance(p, str) else None
    if isinstance(a, unreal.StaticMesh):
        mesh = a
        break
if not mesh:
    raise RuntimeError("No static mesh came out of the glTF import. Is the Interchange glTF plugin enabled?")
target = DEST + "/" + MESH_NAME
if mesh.get_path_name().split(".")[0] != target:
    if assets.does_asset_exist(target):
        assets.delete_asset(target)
    assets.rename_asset(mesh.get_path_name().split(".")[0], target)
    mesh = load(target)

# ---------- master material ----------
MASTER = DEST + "/Materials/M_GoldStriker_Master"
if assets.does_asset_exist(MASTER):
    assets.delete_asset(MASTER)
master = tools.create_asset("M_GoldStriker_Master", DEST + "/Materials", unreal.Material, unreal.MaterialFactoryNew())


def node(cls, x, y, **props):
    n = mel.create_material_expression(master, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


P = unreal.MaterialProperty
base = node(unreal.MaterialExpressionVectorParameter, -900, -300, parameter_name="BaseColor",
            default_value=unreal.LinearColor(.8, .78, .75, 1))
metal = node(unreal.MaterialExpressionScalarParameter, -900, -150, parameter_name="Metallic", default_value=0)
rough = node(unreal.MaterialExpressionScalarParameter, -900, -80, parameter_name="Roughness", default_value=.35)
mel.connect_material_property(base, "", P.MP_BASE_COLOR)
mel.connect_material_property(metal, "", P.MP_METALLIC)

# Fine engraved detail: tiled normal + roughness variation.
uv = node(unreal.MaterialExpressionTextureCoordinate, -1300, 100, u_tiling=6, v_tiling=6)
if tex_n:
    n_tex = node(unreal.MaterialExpressionTextureSampleParameter2D, -1000, 100, parameter_name="DetailNormal",
                 texture=tex_n, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_expressions(uv, "", n_tex, "UVs")
    mel.connect_material_property(n_tex, "RGB", P.MP_NORMAL)
if tex_r:
    r_tex = node(unreal.MaterialExpressionTextureSampleParameter2D, -1000, 350, parameter_name="DetailRoughness",
                 texture=tex_r, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    mel.connect_material_expressions(uv, "", r_tex, "UVs")
    r_amt = node(unreal.MaterialExpressionScalarParameter, -1000, 600, parameter_name="DetailAmount", default_value=.25)
    lerp = node(unreal.MaterialExpressionLinearInterpolate, -600, 0)
    mel.connect_material_expressions(rough, "", lerp, "A")
    mel.connect_material_expressions(r_tex, "R", lerp, "B")
    mel.connect_material_expressions(r_amt, "", lerp, "Alpha")
    mel.connect_material_property(lerp, "", P.MP_ROUGHNESS)
else:
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)

# Emissive = Color * Strength * (1 + PulseAmount * sin(Time * PulseSpeed)) * (1 + 2 * ShotBoost)
e_col = node(unreal.MaterialExpressionVectorParameter, -1300, 800, parameter_name="EmissiveColor",
             default_value=unreal.LinearColor(1, .7, .2, 1))
e_str = node(unreal.MaterialExpressionScalarParameter, -1300, 950, parameter_name="EmissiveStrength", default_value=0)
p_speed = node(unreal.MaterialExpressionScalarParameter, -1500, 1100, parameter_name="PulseSpeed", default_value=2.4)
p_amt = node(unreal.MaterialExpressionScalarParameter, -1100, 1250, parameter_name="PulseAmount", default_value=.35)
boost = node(unreal.MaterialExpressionScalarParameter, -1100, 1400, parameter_name="ShotBoost", default_value=0)
time = node(unreal.MaterialExpressionTime, -1500, 1250)
t_mul = node(unreal.MaterialExpressionMultiply, -1300, 1150)
mel.connect_material_expressions(time, "", t_mul, "A")
mel.connect_material_expressions(p_speed, "", t_mul, "B")
sine = node(unreal.MaterialExpressionSine, -1150, 1150, period=6.2831853)
mel.connect_material_expressions(t_mul, "", sine, "")
pulse = node(unreal.MaterialExpressionMultiply, -950, 1150)
mel.connect_material_expressions(sine, "", pulse, "A")
mel.connect_material_expressions(p_amt, "", pulse, "B")
one_p = node(unreal.MaterialExpressionAdd, -800, 1150, const_a=1)
mel.connect_material_expressions(pulse, "", one_p, "B")
b2 = node(unreal.MaterialExpressionMultiply, -900, 1400, const_b=2)
mel.connect_material_expressions(boost, "", b2, "A")
one_b = node(unreal.MaterialExpressionAdd, -750, 1400, const_a=1)
mel.connect_material_expressions(b2, "", one_b, "B")
m1 = node(unreal.MaterialExpressionMultiply, -1000, 850)
mel.connect_material_expressions(e_col, "", m1, "A")
mel.connect_material_expressions(e_str, "", m1, "B")
m2 = node(unreal.MaterialExpressionMultiply, -600, 900)
mel.connect_material_expressions(m1, "", m2, "A")
mel.connect_material_expressions(one_p, "", m2, "B")
m3 = node(unreal.MaterialExpressionMultiply, -400, 900)
mel.connect_material_expressions(m2, "", m3, "A")
mel.connect_material_expressions(one_b, "", m3, "B")
mel.connect_material_property(m3, "", P.MP_EMISSIVE_COLOR)
mel.recompile_material(master)

# ---------- one instance per mesh slot ----------
LOOK = {
    # slot: (base colour, metallic, roughness, emissive colour, emissive strength, pulse amount)
    # Realistic pass (2026-12-17): anodized aluminium, polished gold, clear-coated carbon,
    # smoked polymer magazine. Matches Tools/GoldStriker/Realistic/realistic_look.py renders.
    "MI_GoldStriker_Black":      ((.012, .012, .014), .8, .34, None, 0, 0),
    "MI_GoldStriker_Carbon":     ((.02, .02, .023), .1, .28, None, 0, 0),
    "MI_GoldStriker_Gold":       ((1.0, .7, .28), 1.0, .18, (1, .7, .25), .1, 0),
    "MI_GoldStriker_NeonGold":   ((1, .75, .3), 0.0, .3, (1, .62, .15), 22, .3),
    "MI_GoldStriker_NeonPurple": ((.7, .25, 1), 0.0, .2, (.62, .16, 1), 26, .4),
    "MI_GoldStriker_Smoke":      ((.03, .022, .045), 0.0, .08, None, 0, 0),
}
slots = mesh.get_editor_property("static_materials")
for i, slot in enumerate(slots):
    name = str(slot.get_editor_property("material_slot_name"))
    key = next((k for k in LOOK if k.lower() in name.lower() or name.lower() in k.lower()), None)
    if not key:
        unreal.log_warning("Gold Striker: no look for slot '%s', left as imported" % name)
        continue
    path = DEST + "/Materials/" + key
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mi = tools.create_asset(key, DEST + "/Materials", unreal.MaterialInstanceConstant,
                            unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    col, met, rgh, ec, es, pa = LOOK[key]
    if ec:
        mel.set_material_instance_vector_parameter_value(mi, "EmissiveColor", unreal.LinearColor(ec[0], ec[1], ec[2], 1))
    mel.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(col[0], col[1], col[2], 1))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", met)
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rgh)
    mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", es)
    mel.set_material_instance_scalar_parameter_value(mi, "PulseAmount", pa)
    mesh.set_material(i, mi)

assets.save_directory(DEST, only_if_is_dirty=False, recursive=True)
unreal.log("Gold Striker imported to %s. Press Play: it is the default rifle (key 2)." % target)
