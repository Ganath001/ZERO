"""Builds the Zero Strike effect materials and textures (runs by itself on editor start).

Content/Python/init_unreal.py runs this once (marker Saved/ZeroStrike/vfx_v1.done; delete it to
run again). By hand: Tools > Execute Python Script > Tools/VFX/build_vfx.py. Safe to re-run.

Everything goes under /Game/VFX. The game code (Source/ZeroStrike/ZSVfx.cpp) loads these by
path and simply skips an effect whose material is missing, so nothing breaks if a step fails.

  Textures/T_ZS_*        from Content/VFX/Source (made by Tools/VFX/gen_textures.py)
  Materials/M_ZSVfx_Add    additive sprite: flipbook with frame blending, soft (depth-faded)
                           edges, colour and opacity per particle (per-instance custom data)
  Materials/M_ZSVfx_Smoke  alpha-blended sprite for smoke and dust, same inputs
  Materials/M_ZSVfx_Lit    lit opaque debris (chips, splinters, shell casings): colour,
                           metallic, roughness and glow per instance
  Materials/M_ZSVfx_Decal  bullet-hole decal with normal map, fades out with the decal
  Materials/PP_ZSVfx_Screen post-process screen effects: flashbang white-out, body-swap warp
                           (lens pinch, ripple, colour split), hurt (red edges), inside smoke

Per-instance custom data layout for the sprite materials (ZSVfx.cpp writes it):
  0 frame (fraction blends to the next frame), 1-3 colour (HDR), 4 opacity
"""
import os
import unreal

DEST = "/Game/VFX"
TEX = DEST + "/Textures"
MATS = DEST + "/Materials"
SRC = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), "VFX", "Source")

assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("ZSVfx: " + msg)


# ------------------------------------------------------------------------------- textures
def import_textures():
    tasks = []
    for f in sorted(os.listdir(SRC)):
        if not f.lower().endswith(".png"):
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", os.path.join(SRC, f))
        t.set_editor_property("destination_path", TEX)
        t.set_editor_property("destination_name", os.path.splitext(f)[0])
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", False)
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    for f in os.listdir(SRC):
        name = os.path.splitext(f)[0]
        tex = assets.load_asset(TEX + "/" + name)
        if not tex:
            unreal.log_warning("ZSVfx: texture %s did not import" % name)
            continue
        if name.endswith("_N"):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        else:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
            tex.set_editor_property("srgb", True)
        # Effect textures are small on screen; keep the smoke sheet sharp at distance.
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
        assets.save_loaded_asset(tex)
    log("textures imported")


# ------------------------------------------------------------------------------- helpers
def fresh_material(name):
    path = MATS + "/" + name
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    return tools.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())


def node(mat, cls, x, y, **props):
    e = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        unreal.log_warning("ZSVfx: could not connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def custom(mat, x, y, code, inputs, out_type):
    c = node(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out_type)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def cdata(mat, index, x, y, default=0.0):
    return node(mat, unreal.MaterialExpressionPerInstanceCustomData, x, y,
                data_index=index, const_default_value=default)


def finish(mat):
    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    log("built " + mat.get_name())


FLIP_CODE = """
float N = max(Cols*Rows, 1.0);
float F = fmod(max(Frame, 0.0), N);
float F0 = floor(F);
float F1 = fmod(F0 + 1.0, N);
float2 Cell = 1.0 / float2(Cols, Rows);
float2 A = (float2(fmod(F0, Cols), floor(F0 / Cols)) + UV) * Cell;
float2 B = (float2(fmod(F1, Cols), floor(F1 / Cols)) + UV) * Cell;
return float4(A, B);
"""


def sprite(name, additive):
    """Camera-facing sprite on an instanced plane: flipbook with frame blending + soft edges."""
    mat = fresh_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE if additive else unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    if not additive:
        # Smoke is lit by nothing here: its lighting is baked into the flipbook, and the game
        # tints each puff. Render it before the view model and keep fog on it.
        mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)

    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    frame = cdata(mat, 0, -1400, 120)
    cols = node(mat, unreal.MaterialExpressionScalarParameter, -1400, 220, parameter_name="Cols", default_value=1.0)
    rows = node(mat, unreal.MaterialExpressionScalarParameter, -1400, 300, parameter_name="Rows", default_value=1.0)
    flip = custom(mat, -1150, 100, FLIP_CODE, ["UV", "Frame", "Cols", "Rows"], unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    link(uv, "", flip, "UV"); link(frame, "", flip, "Frame"); link(cols, "", flip, "Cols"); link(rows, "", flip, "Rows")
    uva = node(mat, unreal.MaterialExpressionComponentMask, -900, 40, r=True, g=True, b=False, a=False)
    uvb = node(mat, unreal.MaterialExpressionComponentMask, -900, 160, r=False, g=False, b=True, a=True)
    link(flip, "", uva, ""); link(flip, "", uvb, "")
    texobj = node(mat, unreal.MaterialExpressionTextureObjectParameter, -900, 300, parameter_name="Tex",
                  texture=assets.load_asset(TEX + "/T_ZS_Glow"))
    sa = node(mat, unreal.MaterialExpressionTextureSample, -650, 0)
    sb = node(mat, unreal.MaterialExpressionTextureSample, -650, 250)
    link(uva, "", sa, "UVs"); link(texobj, "", sa, "Tex")
    link(uvb, "", sb, "UVs"); link(texobj, "", sb, "Tex")
    frac = node(mat, unreal.MaterialExpressionFrac, -650, 450)
    link(frame, "", frac, "")
    blend = node(mat, unreal.MaterialExpressionLinearInterpolate, -400, 100)
    link(sa, "RGBA", blend, "A"); link(sb, "RGBA", blend, "B"); link(frac, "", blend, "Alpha")
    rgb = node(mat, unreal.MaterialExpressionComponentMask, -200, 0, r=True, g=True, b=True, a=False)
    alpha = node(mat, unreal.MaterialExpressionComponentMask, -200, 200, r=False, g=False, b=False, a=True)
    link(blend, "", rgb, ""); link(blend, "", alpha, "")

    cr, cg, cb = cdata(mat, 1, -650, 600, 1.0), cdata(mat, 2, -650, 680, 1.0), cdata(mat, 3, -650, 760, 1.0)
    rg = node(mat, unreal.MaterialExpressionAppendVector, -450, 620)
    link(cr, "", rg, "A"); link(cg, "", rg, "B")
    color = node(mat, unreal.MaterialExpressionAppendVector, -300, 650)
    link(rg, "", color, "A"); link(cb, "", color, "B")
    opacity = cdata(mat, 4, -650, 860, 1.0)

    a_op = node(mat, unreal.MaterialExpressionMultiply, 0, 220)
    link(alpha, "", a_op, "A"); link(opacity, "", a_op, "B")
    soft = node(mat, unreal.MaterialExpressionDepthFade, 200, 220, fade_distance_default=40.0 if additive else 90.0)
    link(a_op, "", soft, "Opacity")
    tint = node(mat, unreal.MaterialExpressionMultiply, 200, 0)
    link(rgb, "", tint, "A"); link(color, "", tint, "B")
    if additive:
        glow = node(mat, unreal.MaterialExpressionMultiply, 420, 60)
        link(tint, "", glow, "A"); link(soft, "", glow, "B")
        mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mel.connect_material_property(soft, "", unreal.MaterialProperty.MP_OPACITY)
    finish(mat)


def lit():
    mat = fresh_material("M_ZSVfx_Lit")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    r, g, b = cdata(mat, 0, -800, 0, .5), cdata(mat, 1, -800, 80, .5), cdata(mat, 2, -800, 160, .5)
    rg = node(mat, unreal.MaterialExpressionAppendVector, -600, 40)
    link(r, "", rg, "A"); link(g, "", rg, "B")
    col = node(mat, unreal.MaterialExpressionAppendVector, -450, 80)
    link(rg, "", col, "A"); link(b, "", col, "B")
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(cdata(mat, 3, -450, 250, 0.0), "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(cdata(mat, 4, -450, 330, .5), "", unreal.MaterialProperty.MP_ROUGHNESS)
    glow = node(mat, unreal.MaterialExpressionMultiply, -300, 420)
    link(col, "", glow, "A"); link(cdata(mat, 5, -450, 450, 0.0), "", glow, "B")
    mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat)


def decal():
    mat = fresh_material("M_ZSVfx_Decal")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    col = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0, parameter_name="Tex",
               texture=assets.load_asset(TEX + "/T_ZS_BulletHole"))
    nrm = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, 300, parameter_name="Normal",
               texture=assets.load_asset(TEX + "/T_ZS_BulletHole_N"),
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    tint = node(mat, unreal.MaterialExpressionVectorParameter, -700, -200, parameter_name="Tint",
                default_value=unreal.LinearColor(1, 1, 1, 1))
    mul = node(mat, unreal.MaterialExpressionMultiply, -400, -50)
    link(col, "RGB", mul, "A"); link(tint, "RGB", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    life = node(mat, unreal.MaterialExpressionDecalLifetimeOpacity, -700, 550)
    op = node(mat, unreal.MaterialExpressionMultiply, -400, 200)
    link(col, "A", op, "A"); link(life, "", op, "B")
    mel.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    rough = node(mat, unreal.MaterialExpressionScalarParameter, -400, 400, parameter_name="Roughness", default_value=.85)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    finish(mat)


SCREEN_CODE = """
float2 C = UV - 0.5;
float R = length(C);
float2 D = R > 1e-4 ? C / R : float2(0, 0);
float Vig = smoothstep(0.25, 0.8, R);
// Body-swap warp: lens pinch toward the centre, a travelling ripple and a colour split.
float2 W = C * (1.0 - Warp * 0.10 * (1.0 - R)) + D * Warp * 0.006 * sin(R * 46.0 - T * 20.0);
float Split = (Warp * 0.014 + Hurt * 0.004) * R;
float2 P = W + 0.5;
float3 Col;
Col.r = SceneTextureLookup(ViewportUVToBufferUV(P + D * Split), 14, false).r;
Col.g = SceneTextureLookup(ViewportUVToBufferUV(P), 14, false).g;
Col.b = SceneTextureLookup(ViewportUVToBufferUV(P - D * Split), 14, false).b;
Col += Keep.rgb * 0.0;
float Lum = dot(Col, float3(0.3, 0.59, 0.11));
// Hurt: colour drains and the edges go red.
Col = lerp(Col, lerp(float3(Lum, Lum, Lum), Col, 0.45), Hurt * 0.55);
Col = lerp(Col, Col * float3(0.55, 0.06, 0.06) + float3(0.16, 0.0, 0.0), saturate(Hurt * Vig * 0.9));
// Warp: violet edges.
Col = lerp(Col, Col * float3(0.65, 0.4, 1.0) + float3(0.07, 0.02, 0.16), saturate(Warp * (0.25 + 0.75 * Vig)));
// Inside smoke: everything but the nearest few metres turns to grey.
float3 Haze = float3(0.56, 0.58, 0.61) * (0.9 + 0.1 * sin(R * 5.0 + T * 0.7));
Col = lerp(Col, Haze, saturate(Smoke));
// Flashbang: white-out, with a faint burnt-in afterimage of the scene as it fades.
Col = lerp(Col, float3(1, 1, 1) - (1 - Lum) * 0.08, saturate(Flash));
return Col;
"""


def screen():
    mat = fresh_material("PP_ZSVfx_Screen")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    loc = getattr(unreal.BlendableLocation, "BL_SCENE_COLOR_AFTER_TONEMAPPING", None) or \
        getattr(unreal.BlendableLocation, "BL_AFTER_TONEMAPPING")
    mat.set_editor_property("blendable_location", loc)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -900, -100)
    keep = node(mat, unreal.MaterialExpressionSceneTexture, -900, 0,
                scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    t = node(mat, unreal.MaterialExpressionTime, -900, 120)
    ins = ["UV", "Keep", "T", "Flash", "Warp", "Hurt", "Smoke"]
    c = custom(mat, -500, 0, SCREEN_CODE, ins, unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    link(uv, "", c, "UV"); link(keep, "Color", c, "Keep"); link(t, "", c, "T")
    for i, n in enumerate(["Flash", "Warp", "Hurt", "Smoke"]):
        p = node(mat, unreal.MaterialExpressionScalarParameter, -900, 220 + i * 80, parameter_name=n, default_value=0.0)
        link(p, "", c, n)
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat)


def run():
    if not os.path.isdir(SRC):
        unreal.log_warning("ZSVfx: no source textures at " + SRC)
        return
    import_textures()
    for step in (lambda: sprite("M_ZSVfx_Add", True), lambda: sprite("M_ZSVfx_Smoke", False), lit, decal, screen):
        try:
            step()
        except Exception as e:  # one broken material must not stop the others
            unreal.log_error("ZSVfx: material step failed: %s" % e)


run()
