"""Imports the Stillpoint shelter kit into the Zero Strike project.

Runs by itself the first time the editor opens (Content/Python/init_unreal.py calls it when
/Game/Environment/Kit/Materials/M_ZSKit is missing). To run it again by hand:
    Tools > Execute Python Script > Tools/EnvKit/import_envkit.py
Safe to re-run: it replaces what it made before.

What it makes, all under /Game/Environment/Kit:
  Textures/T_<Set>_{BC,N,ORM,M}   from Content/Environment/Kit/Source/Textures (Poly Haven CC0
                                  photo-scanned sets, see Tools/FreeAssets; Hazard is generated)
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
SRC = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()),
                   "Environment", "Kit", "Source", "Textures")

assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

# name: (texture set, paint tint sRGB hex, tile size in cm, emissive linear rgb)
LOOKS = {
    # Weathered photo scans (Poly Haven CC0). Tints stay light so each scan keeps its own grime.
    "WallPaint":    ("GrimeWall", 0xf2ead8, 340, None),     # stained, water-marked painted concrete
    "WallBand":     ("PaintBand", 0xc8ddd6, 260, None),     # chipped teal paint lower band
    "CinderBlock":  ("Brick", 0xf0e8d8, 260, None),         # painted, worn brick on the rock masses
    "Concrete":     ("GarageFloor", 0xe8e2d8, 420, None),   # oil-stained concrete floor
    "ConcreteDark": ("Ceiling", 0xb8b4ac, 420, None),       # ceiling slab
    "FloorTile":    ("FloorTile", 0xd8d4cc, 200, None),
    "SteelGrey":    ("PlateSteel", 0xc4c8cc, 160, None),
    "SteelBlue":    ("BluePlate", 0xffffff, 200, None),     # shelter-door blue
    "SteelYellow":  ("RivetSteel", 0xc8971c, 100, None),    # vault yellow
    "SteelMint":    ("GreenSteel", 0xd8e8dc, 180, None),    # lockers, terminals
    "Rust":         ("Rust", 0xffffff, 100, None),
    "Copper":       ("Rust", 0xd99a6a, 100, None),
    "Wood":         ("Wood", 0xffffff, 100, None),
    "Hazard":       ("Hazard", 0xffffff, 100, None),
    "Screen":       ("Concrete", 0x101410, 100, (0.15, 1.0, 0.35)),   # green CRT glow
    "LampAmber":    ("Concrete", 0x302010, 100, (1.0, 0.55, 0.15)),
}

# Weathering on top of every look: large-scale stains from a damaged-concrete scan (G), dirt
# creeping up walls from the floor, soot under the ceiling, worn paint on the chamfers of the
# bevel kit (vertex colour R, with G=0 marking kit meshes), and a second, larger sample of the
# base colour (BC2) blended by the stain map's brightness to break up tiling.
WEATHER_HLSL = """
float3 a = abs(VN);
float vert = 1 - saturate((a.z - 0.5) * 4);
float lum = dot(G, float3(0.3, 0.59, 0.11));
float stain = saturate((0.5 - lum) * 2.4) * GrimeAmt;
float macro = saturate((lum - 0.3) * 2.5);
float3 c = lerp(BC, BC2, macro * 0.55);
float floorD = vert * saturate(1 - (WP.z - FloorZ) / 80) * FloorDirt;
float soot = vert * saturate((WP.z - 400) / 200) * Soot;
float edge = VC.r * (1 - VC.g);
float wear = edge * saturate(lum * 2.2 - 0.35) * EdgeWear;
float lc = dot(c, float3(0.3, 0.59, 0.11));
c = lerp(c, float3(lc, lc, lc) * 1.25 + 0.1, wear);
c *= (1 - 0.6 * stain) * (1 - 0.5 * floorD) * (1 - 0.5 * soot);
float r = saturate(R * RoughMul + 0.22 * stain + 0.18 * floorD - 0.2 * wear);
return float4(c, r);
"""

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
        mat = assets.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset("M_ZSKit", MATS, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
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
    for t in (bc, nm, orm):
        mel.connect_material_expressions(uv, "", t, "UVs")

    # Photo sets use a uniform paint tint. No mask sampler is needed.
    tint = vector(mat, "Tint", (1, 1, 1, 1), -800, 900)
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, -200)
    mel.connect_material_expressions(bc, "RGB", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")

    # Anti-tiling: the same base colour again at about 3.4x the size, offset.
    uv2 = custom(mat, "return UV * 0.29 + float2(0.37, 0.61);", ["UV"],
                 unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1000, -600)
    mel.connect_material_expressions(uv, "", uv2, "UV")
    bc2 = tex_param(mat, "BaseColorTex", defaults["BC"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -800, -600)
    mel.connect_material_expressions(uv2, "", bc2, "UVs")
    mul2 = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, -500)
    mel.connect_material_expressions(bc2, "RGB", mul2, "A")
    mel.connect_material_expressions(tint, "", mul2, "B")

    # Grime map, world-projected at a large scale so stains don't repeat with the base texture.
    gscale = scalar(mat, "GrimeScale", 900.0, -1400, -800)
    guv = custom(mat, UV_HLSL, ["WP", "VN", "T"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1100, -800)
    mel.connect_material_expressions(wp, "", guv, "WP")
    mel.connect_material_expressions(vn, "", guv, "VN")
    mel.connect_material_expressions(gscale, "", guv, "T")
    grime = tex_param(mat, "GrimeTex", defaults["Grime"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -800, -900)
    mel.connect_material_expressions(guv, "", grime, "UVs")
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -800, -1100)

    weather = custom(mat, WEATHER_HLSL, ["BC", "BC2", "G", "R", "VC", "WP", "VN", "GrimeAmt", "FloorDirt",
                                         "Soot", "EdgeWear", "RoughMul", "FloorZ"],
                     unreal.CustomMaterialOutputType.CMOT_FLOAT4, 0, -400)
    mel.connect_material_expressions(mul, "", weather, "BC")
    mel.connect_material_expressions(mul2, "", weather, "BC2")
    mel.connect_material_expressions(grime, "RGB", weather, "G")
    mel.connect_material_expressions(orm, "G", weather, "R")
    mel.connect_material_expressions(vc, "", weather, "VC")
    mel.connect_material_expressions(wp, "", weather, "WP")
    mel.connect_material_expressions(vn, "", weather, "VN")
    for i, (pname, v) in enumerate([("GrimeAmount", 0.7), ("FloorDirt", 0.8), ("Soot", 0.6),
                                    ("EdgeWear", 1.0), ("RoughnessScale", 1.0), ("FloorZ", 0.0)]):
        p = scalar(mat, pname, v, -400, -1400 + 120 * i)
        mel.connect_material_expressions(p, "", weather, ["GrimeAmt", "FloorDirt", "Soot", "EdgeWear",
                                                         "RoughMul", "FloorZ"][i])
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 300, -400)
    rgb.set_editor_property("r", True); rgb.set_editor_property("g", True); rgb.set_editor_property("b", True)
    rgb.set_editor_property("a", False)
    mel.connect_material_expressions(weather, "", rgb, "")
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 300, -250)
    for ch in "rgb":
        rough.set_editor_property(ch, False)
    rough.set_editor_property("a", True)
    mel.connect_material_expressions(weather, "", rough, "")
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)

    strength = scalar(mat, "NormalStrength", 1.0, -800, 1100)
    nws = custom(mat, NORMAL_HLSL, ["Nt", "VN", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 0)
    mel.connect_material_expressions(nm, "RGB", nws, "Nt")
    mel.connect_material_expressions(vn, "", nws, "VN")
    mel.connect_material_expressions(strength, "", nws, "S")
    mel.connect_material_property(nws, "", unreal.MaterialProperty.MP_NORMAL)

    mel.connect_material_property(orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", unreal.MaterialProperty.MP_METALLIC)

    emis = vector(mat, "EmissiveColor", (0, 0, 0, 1), -400, 1100)
    mel.connect_material_property(emis, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    return mat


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
    with unreal.ScopedSlowTask(120, "Importing Stillpoint shelter kit") as task:
        task.make_dialog(False)
        for f in sorted(os.listdir(SRC)):
            if not f.lower().endswith((".png", ".jpg")):
                continue
            stem = os.path.splitext(f)[0]       # T_Set_KIND
            kind = stem.rsplit("_", 1)[1]
            sname = stem[2:].rsplit("_", 1)[0]
            task.enter_progress_frame(1, f)
            sets.setdefault(sname, {})[kind] = import_texture(os.path.join(SRC, f), kind)

        first = sets["Concrete"]
        master = build_master({"BC": first["BC"], "N": first["N"], "ORM": first["ORM"],
                               "Grime": sets["Grime"]["BC"]})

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
            mel.set_material_instance_vector_parameter_value(mi, "Tint", srgb_to_linear(tint))
            mel.set_material_instance_scalar_parameter_value(mi, "TileSize", float(tile))
            if emissive:
                mel.set_material_instance_vector_parameter_value(
                    mi, "EmissiveColor", unreal.LinearColor(emissive[0] * 4, emissive[1] * 4, emissive[2] * 4, 1))
            mel.update_material_instance(mi)
            assets.save_loaded_asset(mi)
    unreal.log("EnvKit: Stillpoint shelter kit imported (%d looks)." % len(LOOKS))


if __name__ == "__main__":
    run()
