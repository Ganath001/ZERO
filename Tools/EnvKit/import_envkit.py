"""Imports the Stillpoint facility kit into the Zero Strike project.

Runs by itself the first time the editor opens (Content/Python/init_unreal.py calls it when
/Game/Environment/Kit/Materials/M_ZSKit is missing). To run it again by hand:
    Tools > Execute Python Script > Tools/EnvKit/import_envkit.py
Safe to re-run: it replaces what it made before.

What it makes, all under /Game/Environment/Kit:
  Textures/T_<Set>_{BC,N,ORM,M}   from Content/Environment/Kit/Source/Textures
  Materials/M_ZSKit               one master material, world-aligned (no UVs needed, so it
                                  works on the code-built boxes and cylinders), with a paint
                                  tint that only colours the painted parts (mask texture)
  Materials/MI_Kit_<Look>         one instance per look; ZSKit.cpp loads these by name
"""
import os
import unreal

DEST = "/Game/Environment/Kit"
TEX = DEST + "/Textures"
MATS = DEST + "/Materials"
CONTENT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
SRC = os.path.join(CONTENT, "Environment", "Kit", "Source", "Textures")
BAKED_SRC = os.path.join(CONTENT, "Environment", "Stillpoint", "Source")
BAKED = "/Game/Environment/Stillpoint"

assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

# name: (texture set, paint tint sRGB hex, tile size in cm, emissive linear rgb)
LOOKS = {
    "ConcreteWarm":    ("Concrete", 0xffffff, 400, None),     # walls, floors in corridors
    "ConcreteRaw":     ("Concrete", 0xd9cdb6, 300, None),     # rock-mass walls (board-formed look)
    "ConcreteCeiling": ("Concrete", 0xb0aca5, 400, None),     # mid grey so bounce light shows
    "ConcreteFloor":   ("Concrete", 0x948d82, 400, None),     # corridors and mid
    "FloorPlate":      ("FloorPlate", 0x50545a, 200, None),   # sites and spawns
    "Graphite":        ("PanelClean", 0x464a50, 200, None),   # wainscot panels, equipment
    "GraphiteDark":    ("PanelClean", 0x2a2c30, 200, None),
    "Titanium":        ("BrushedMetal", 0xc6cacf, 100, None), # trims, flanges, rails
    "TealAccent":      ("PanelClean", 0x2a8c88, 200, None),
    # shelter paint and steel (the warm look ganath liked)
    "WallPaint":       ("ShelterWall", 0xd9cfb2, 300, None),  # cream upper walls
    "WallBand":        ("ShelterWall", 0x4e7d74, 300, None),  # teal lower band
    "CinderBlock":     ("CinderBlock", 0xcfc6ae, 200, None),  # rock-mass walls
    "FloorTile":       ("FloorTile", 0xffffff, 200, None),    # checker vinyl, sites and spawns
    "SteelGrey":       ("RivetSteel", 0x6c7177, 100, None),
    "SteelBlue":       ("RivetSteel", 0x34587a, 100, None),
    "SteelYellow":     ("RivetSteel", 0xc8971c, 100, None),
    "SteelMint":       ("RivetSteel", 0x7fa596, 100, None),
    "Rust":            ("Rust", 0xffffff, 100, None),
    "Copper":          ("Rust", 0xd99a6a, 100, None),
    "Wood":            ("Wood", 0xffffff, 100, None),
    "Hazard":          ("Hazard", 0xffffff, 100, None),       # bumpers and door edges
    "Screen":          ("Concrete", 0x0e1214, 100, (0.25, 0.85, 1.0)),
    "LedTeal":         ("Concrete", 0x0c1a1a, 100, (0.2, 1.0, 0.9)),
    "LedWarm":         ("Concrete", 0x1a140c, 100, (1.0, 0.8, 0.55)),
}
GLASS = "Glass"   # separate translucent master, M_ZSKitGlass

UV_HLSL = """
float3 a = abs(VN);
float2 uv;
if (a.z >= max(a.x, a.y)) uv = WP.xy;
else if (a.x >= a.y) uv = float2(WP.y * sign(VN.x), -WP.z);
else uv = float2(-WP.x * sign(VN.y), -WP.z);
return uv / max(T, 1.0);
"""

# Turns the sampled tangent-space normal into world space for the same box projection.
NORMAL_HLSL = """
float3 a = abs(VN);
float3 t = float3(Nt.xy * S, Nt.z);
float3 n;
if (a.z >= max(a.x, a.y)) n = float3(t.x, t.y * sign(VN.z), t.z * sign(VN.z));
else if (a.x >= a.y) n = float3(t.z * sign(VN.x), t.x * sign(VN.x), t.y);
else n = float3(-t.x * sign(VN.y), t.z * sign(VN.y), t.y);
return normalize(n);
"""


def import_texture(path, kind):
    name = os.path.splitext(os.path.basename(path))[0]
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = TEX
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    tex = assets.load_asset(TEX + "/" + name)
    if not tex:
        unreal.log_warning("EnvKit: could not import " + path)
        return None
    if kind == "N":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif kind in ("ORM", "M"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    assets.save_loaded_asset(tex)
    return tex


def custom(mat, code, inputs, out_type, x, y):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out_type)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def tex_param(mat, name, default, sampler, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("texture", default)
    e.set_editor_property("sampler_type", sampler)
    return e


def scalar(mat, name, v, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", v)
    return e


def vector(mat, name, v, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", unreal.LinearColor(*v))
    return e


def build_master(defaults):
    path = MATS + "/M_ZSKit"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mat = tools.create_asset("M_ZSKit", MATS, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("tangent_space_normal", False)

    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1400, 0)
    vn = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1400, 150)
    tile = scalar(mat, "TileSize", 200.0, -1400, 300)
    uv = custom(mat, UV_HLSL, ["WP", "VN", "T"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1100, 100)
    mel.connect_material_expressions(wp, "", uv, "WP")
    mel.connect_material_expressions(vn, "", uv, "VN")
    mel.connect_material_expressions(tile, "", uv, "T")

    bc = tex_param(mat, "BaseColorTex", defaults["BC"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -800, -300)
    nm = tex_param(mat, "NormalTex", defaults["N"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -800, 0)
    orm = tex_param(mat, "ORMTex", defaults["ORM"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, -800, 300)
    mask = tex_param(mat, "PaintMaskTex", defaults["M"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, -800, 600)
    for t in (bc, nm, orm, mask):
        mel.connect_material_expressions(uv, "", t, "UVs")

    # Base colour = texture * lerp(1, Tint, mask)
    tint = vector(mat, "Tint", (1, 1, 1, 1), -800, 900)
    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, 900)
    one.set_editor_property("constant", unreal.LinearColor(1, 1, 1, 1))
    lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -400, 700)
    mel.connect_material_expressions(one, "", lerp, "A")
    mel.connect_material_expressions(tint, "", lerp, "B")
    mel.connect_material_expressions(mask, "R", lerp, "Alpha")
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, -200)
    mel.connect_material_expressions(bc, "RGB", mul, "A")
    mel.connect_material_expressions(lerp, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

    strength = scalar(mat, "NormalStrength", 1.0, -800, 1100)
    nws = custom(mat, NORMAL_HLSL, ["Nt", "VN", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 0)
    mel.connect_material_expressions(nm, "RGB", nws, "Nt")
    mel.connect_material_expressions(vn, "", nws, "VN")
    mel.connect_material_expressions(strength, "", nws, "S")
    mel.connect_material_property(nws, "", unreal.MaterialProperty.MP_NORMAL)

    mel.connect_material_property(orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(orm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", unreal.MaterialProperty.MP_METALLIC)

    emis = vector(mat, "EmissiveColor", (0, 0, 0, 1), -400, 1100)
    mel.connect_material_property(emis, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    return mat


def build_glass():
    path = MATS + "/M_ZSKitGlass"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mat = tools.create_asset("M_ZSKitGlass", MATS, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try:
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_FORWARD_SHADING)
    except Exception:
        pass
    tint = vector(mat, "Tint", (0.55, 0.75, 0.78, 1), -400, 0)
    op = scalar(mat, "Opacity", 0.22, -400, 200)
    rough = scalar(mat, "Roughness", 0.04, -400, 300)
    mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    path = MATS + "/MI_Kit_" + GLASS
    mi = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        "MI_Kit_" + GLASS, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, mat)
    assets.save_loaded_asset(mi)


def srgb_to_linear(h):
    def c(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(c(h >> 16 & 255), c(h >> 8 & 255), c(h & 255), 1)


def run():
    if not os.path.isdir(SRC):
        unreal.log_error("EnvKit: source textures not found at " + SRC)
        return
    for d in (TEX, MATS):
        if not assets.does_directory_exist(d):
            assets.make_directory(d)

    sets = {}
    white = assets.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    with unreal.ScopedSlowTask(40, "Importing Stillpoint kit") as task:
        task.make_dialog(False)
        for f in sorted(os.listdir(SRC)):
            if not f.endswith(".png"):
                continue
            stem = f[:-4]                       # T_Set_KIND
            kind = stem.rsplit("_", 1)[1]
            sname = stem[2:].rsplit("_", 1)[0]
            task.enter_progress_frame(1, f)
            sets.setdefault(sname, {})[kind] = import_texture(os.path.join(SRC, f), kind)

        first = sets["Concrete"]
        master = build_master({"BC": first["BC"], "N": first["N"], "ORM": first["ORM"], "M": white})

        for look, (sname, tint, tile, emissive) in LOOKS.items():
            task.enter_progress_frame(1, look)
            s = sets.get(sname)
            if not s:
                unreal.log_warning("EnvKit: missing texture set " + sname)
                continue
            path = MATS + "/MI_Kit_" + look
            if assets.does_asset_exist(path):
                mi = assets.load_asset(path)
            else:
                mi = tools.create_asset("MI_Kit_" + look, MATS, unreal.MaterialInstanceConstant,
                                        unreal.MaterialInstanceConstantFactoryNew())
            mel.set_material_instance_parent(mi, master)
            mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", s["BC"])
            mel.set_material_instance_texture_parameter_value(mi, "NormalTex", s["N"])
            mel.set_material_instance_texture_parameter_value(mi, "ORMTex", s["ORM"])
            mel.set_material_instance_texture_parameter_value(mi, "PaintMaskTex", s.get("M") or white)
            mel.set_material_instance_vector_parameter_value(mi, "Tint", srgb_to_linear(tint))
            mel.set_material_instance_scalar_parameter_value(mi, "TileSize", float(tile))
            if emissive:
                mel.set_material_instance_vector_parameter_value(
                    mi, "EmissiveColor", unreal.LinearColor(emissive[0] * 4, emissive[1] * 4, emissive[2] * 4, 1))
            assets.save_loaded_asset(mi)
        build_glass()
    unreal.log("EnvKit: Stillpoint kit imported (%d looks + glass)." % len(LOOKS))


def import_baked():
    """Imports Stillpoint's baked meshes (bake_stillpoint.py) as SM_SP_<Look>, with Nanite on
    (except glass), the kit material on slot 0 and no collision (the game builds its own)."""
    if not os.path.isdir(BAKED_SRC):
        return 0
    if not assets.does_directory_exist(BAKED):
        assets.make_directory(BAKED)
    files = sorted(f for f in os.listdir(BAKED_SRC) if f.startswith("SM_SP_") and f.endswith(".glb"))
    done = 0
    with unreal.ScopedSlowTask(len(files), "Importing Stillpoint architecture") as task:
        task.make_dialog(False)
        for f in files:
            name = f[:-4]
            look = name[len("SM_SP_"):]
            task.enter_progress_frame(1, name)
            target = BAKED + "/" + name
            tmp = BAKED + "/_import_" + look
            if assets.does_directory_exist(tmp):
                assets.delete_directory(tmp)
            t = unreal.AssetImportTask()
            t.filename = os.path.join(BAKED_SRC, f)
            t.destination_path = tmp
            t.automated = True
            t.replace_existing = True
            t.save = False
            tools.import_asset_tasks([t])
            mesh = None
            for p in assets.list_assets(tmp, recursive=True, include_folder=False):
                a = assets.load_asset(p)
                if isinstance(a, unreal.StaticMesh):
                    mesh = a
            if not mesh:
                unreal.log_warning("EnvKit: no static mesh came out of " + f)
                continue
            if assets.does_asset_exist(target):
                assets.delete_asset(target)
            assets.rename_loaded_asset(mesh, target)
            mesh = assets.load_asset(target)
            mat = assets.load_asset(MATS + "/MI_Kit_" + look)
            if mat:
                mesh.set_material(0, mat)
            try:
                ns = mesh.get_editor_property("nanite_settings")
                ns.set_editor_property("enabled", look != GLASS)
                mesh.set_editor_property("nanite_settings", ns)
            except Exception as e:
                unreal.log_warning("EnvKit: could not set Nanite on %s: %s" % (name, e))
            assets.save_loaded_asset(mesh)
            assets.delete_directory(tmp)   # the importer's own materials and leftovers
            done += 1
    unreal.log("EnvKit: %d Stillpoint meshes imported." % done)
    return done


if __name__ == "__main__":
    run()
    import_baked()
