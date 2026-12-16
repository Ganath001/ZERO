"""Build the Azure mesh from the versioned FBX after the template skeleton is installed."""
import os
import unreal as u

folder = "/Game/ZSModels"
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
quinn = u.load_asset("/Game/Mannequins/Meshes/SKM_Quinn_Simple")
if not quinn:
    raise RuntimeError("Install Unreal's template characters before importing Veil.")

if not assets.does_asset_exist(folder + "/SK_Veil"):
    task = u.AssetImportTask()
    task.filename = os.path.join(os.path.dirname(__file__), "SK_Veil.fbx")
    task.destination_path = folder
    task.automated = True
    task.replace_existing = False
    task.save = True
    options = u.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.mesh_type_to_import = u.FBXImportType.FBXIT_SKELETAL_MESH
    options.import_as_skeletal = True
    options.import_mesh = True
    options.import_materials = False
    options.import_textures = False
    options.import_animations = False
    options.create_physics_asset = False
    options.skeleton = quinn.skeleton
    options.skeletal_mesh_import_data.vertex_color_import_option = u.VertexColorImportOption.REPLACE
    task.options = options
    task.set_editor_property("factory", u.FbxFactory())
    tools.import_asset_tasks([task])

mesh = u.load_asset(folder + "/SK_Veil")
if not mesh or mesh.skeleton != quinn.skeleton:
    raise RuntimeError("Veil requires the same skeleton as Quinn.")
if not assets.does_asset_exist(folder + "/M_Azure"):
    mat = tools.create_asset("M_Azure", folder, u.Material, u.MaterialFactoryNew())
    mat.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    vertex = u.MaterialEditingLibrary.create_material_expression(mat, u.MaterialExpressionVertexColor, -400, 0)
    if not u.MaterialEditingLibrary.connect_material_property(vertex, "", u.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Could not connect Veil's vertex colors.")
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError("Could not save M_Azure.")
u.log("Zero Strike: Azure ready on " + mesh.skeleton.get_path_name())

# Lit version: her painted vertex colours as albedo under the level's lights, so she is shaded
# like everything else instead of a flat, dark silhouette. A faint magenta Fresnel rim keeps her
# readable against dark walls.
if not assets.does_asset_exist(folder + "/M_VeilLit"):
    lib = u.MaterialEditingLibrary
    lit = tools.create_asset("M_VeilLit", folder, u.Material, u.MaterialFactoryNew())
    lit.set_editor_property("two_sided", True)
    lit.set_editor_property("used_with_skeletal_mesh", True)
    vertex = lib.create_material_expression(lit, u.MaterialExpressionVertexColor, -700, 0)
    gain = lib.create_material_expression(lit, u.MaterialExpressionConstant, -700, 160)
    gain.set_editor_property("r", 1.6)
    albedo = lib.create_material_expression(lit, u.MaterialExpressionMultiply, -450, 0)
    lib.connect_material_expressions(vertex, "", albedo, "A")
    lib.connect_material_expressions(gain, "", albedo, "B")
    clamp = lib.create_material_expression(lit, u.MaterialExpressionSaturate, -250, 0)
    lib.connect_material_expressions(albedo, "", clamp, "")
    lib.connect_material_property(clamp, "", u.MaterialProperty.MP_BASE_COLOR)
    rough = lib.create_material_expression(lit, u.MaterialExpressionConstant, -450, 220)
    rough.set_editor_property("r", 0.48)
    lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
    fres = lib.create_material_expression(lit, u.MaterialExpressionFresnel, -700, 380)
    fres.set_editor_property("exponent", 4.0)
    rim = lib.create_material_expression(lit, u.MaterialExpressionConstant3Vector, -700, 520)
    rim.set_editor_property("constant", u.LinearColor(0.9, 0.08, 0.45, 1.0))
    glow = lib.create_material_expression(lit, u.MaterialExpressionMultiply, -450, 420)
    lib.connect_material_expressions(fres, "", glow, "A")
    lib.connect_material_expressions(rim, "", glow, "B")
    lib.connect_material_property(glow, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    if not assets.save_loaded_asset(lit, False):
        raise RuntimeError("Could not save M_VeilLit.")
u.log("Zero Strike: Veil lit material ready")
