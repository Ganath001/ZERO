"""Imports the Blender-built bevel kit (build_bevel.py) and structural kit (build_structure.py)
into /Game/Environment/Kit/Bevel. ZSArena swaps the engine cube and cylinder for these."""
import os
import unreal as ue

folder = "/Game/Environment/Kit/Bevel"
here = os.path.dirname(os.path.abspath(__file__))
tasks = []
for fbx in ("SM_Bevel.fbx", "SM_Structure.fbx"):
    task = ue.AssetImportTask()
    task.filename = os.path.join(here, fbx)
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
    data.combine_meshes = False
    data.auto_generate_collision = fbx != "SM_Bevel.fbx"   # the bevel file carries UCX_ hulls
    data.one_convex_hull_per_ucx = True
    data.generate_lightmap_u_vs = False
    data.build_nanite = True
    data.vertex_color_import_option = ue.VertexColorImportOption.REPLACE
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    task.options = options
    task.set_editor_property("factory", ue.FbxFactory())
    tasks.append(task)
ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
# The FBX importer prefixes each mesh with the file name (SM_Bevel_SM_BBox_000); drop it.
lib = ue.EditorAssetLibrary
for path in lib.list_assets(folder, recursive=False):
    name = path.rsplit("/", 1)[1].split(".")[0]
    for prefix in ("SM_Bevel_", "SM_Structure_"):
        if name.startswith(prefix):
            target = folder + "/" + name[len(prefix):]
            if lib.does_asset_exist(target):
                lib.delete_asset(target)
            lib.rename_asset(folder + "/" + name, target)
need = ["SM_BBox_000", "SM_BBox_333", "SM_BCyl_00", "SM_BCyl_33", "SM_IBeam", "SM_WallPanel", "SM_PipeClamp"]
missing = [n for n in need if not ue.EditorAssetLibrary.does_asset_exist(folder + "/" + n)]
if missing:
    raise RuntimeError("Bevel kit import missing " + ", ".join(missing))
b = ue.load_asset(folder + "/SM_BBox_222").get_bounding_box()
ue.log("Zero Strike: bevel kit imported, unit box %s .. %s" % (b.min, b.max))
