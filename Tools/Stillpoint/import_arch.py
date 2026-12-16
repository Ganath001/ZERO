"""Import the Blender-built Stillpoint kit without touching character assets."""
import os
import unreal as ue

folder = "/Game/Environment/Kit/Architecture"
tools = ue.AssetToolsHelpers.get_asset_tools()
assets = ue.EditorAssetLibrary
for name in ("SM_ShelterExhaust", "SM_ArcBrace", "SM_LinearFrame", "SM_FieldPost"):
    task = ue.AssetImportTask()
    task.filename = os.path.join(os.path.dirname(__file__), name + ".fbx")
    task.destination_path = folder
    task.automated = True
    task.replace_existing = True
    task.save = True
    options = ue.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    options.import_as_skeletal = False
    options.import_mesh = True
    options.import_materials = False
    options.import_textures = False
    data = options.static_mesh_import_data
    data.combine_meshes = True
    data.auto_generate_collision = False
    data.generate_lightmap_u_vs = False
    data.vertex_color_import_option = ue.VertexColorImportOption.REPLACE
    task.options = options
    task.set_editor_property("factory", ue.FbxFactory())
    tools.import_asset_tasks([task])
    mesh = ue.load_asset(folder + "/" + name)
    if not mesh:
        raise RuntimeError("Missing " + name)
    ue.log("STILLPOINT " + name + " " + str(mesh.get_bounds()))

if not assets.does_asset_exist(folder + "/M_Enamel"):
    mat = tools.create_asset("M_Enamel", folder, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    lib = ue.MaterialEditingLibrary
    color = lib.create_material_expression(mat, ue.MaterialExpressionVertexColor, -400, 0)
    lib.connect_material_property(color, "", ue.MaterialProperty.MP_BASE_COLOR)
    for prop, value, y in [(ue.MaterialProperty.MP_ROUGHNESS, 0.43, 180),
                           (ue.MaterialProperty.MP_METALLIC, 0.26, 340)]:
        scalar = lib.create_material_expression(mat, ue.MaterialExpressionConstant, -400, y)
        scalar.set_editor_property("r", value)
        lib.connect_material_property(scalar, "", prop)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError("Could not save enamel")

# A single translucent surface keeps the view clear from either side of spawn.
if not assets.does_asset_exist(folder + "/M_SpawnField"):
    field = tools.create_asset("M_SpawnField", folder, ue.Material, ue.MaterialFactoryNew())
    field.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    field.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    field.set_editor_property("two_sided", True)
    lib = ue.MaterialEditingLibrary
    tint = lib.create_material_expression(field, ue.MaterialExpressionConstant3Vector, -400, 0)
    tint.set_editor_property("constant", ue.LinearColor(0.05, 0.75, 1.35, 1.0))
    lib.connect_material_property(tint, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    alpha = lib.create_material_expression(field, ue.MaterialExpressionConstant, -400, 220)
    alpha.set_editor_property("r", 0.13)
    lib.connect_material_property(alpha, "", ue.MaterialProperty.MP_OPACITY)
    if not assets.save_loaded_asset(field, False):
        raise RuntimeError("Could not save translucent field")

