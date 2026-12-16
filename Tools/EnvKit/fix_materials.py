"""Repair the kit and prop materials so they render in -game and packaged builds.

Fixes two things the game log reports, each of which makes Unreal draw the
plain grey default material instead:
  1. M_ZSKit's ORMTex sampler is Masks but its default texture is a colour
     texture, so the whole kit master fails to compile.
  2. Parent materials lack the InstancedStaticMeshes / Nanite usage flags.
     The editor adds those on the fly, but -game and cooked builds can't.

Run headless:
  UnrealEditor-Cmd.exe ZeroStrike.uproject -run=pythonscript -script="<path>/fix_materials.py"
"""
import unreal

assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

KIT = "/Game/Environment/Kit"
ROOTS = ["/Game/Environment", "/Game/Weapons"]


def fix_kit_master():
    mat = assets.load_asset(KIT + "/Materials/M_ZSKit")
    if not mat:
        unreal.log_warning("FixMaterials: M_ZSKit not found")
        return
    orm_tex = assets.load_asset(KIT + "/Textures/T_Concrete_ORM")
    if orm_tex:
        if orm_tex.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_MASKS:
            orm_tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            orm_tex.set_editor_property("srgb", False)
            assets.save_loaded_asset(orm_tex)
            unreal.log("FixMaterials: T_Concrete_ORM set to Masks compression")
        # The ORM sampler is the node wired into Roughness.
        node = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_ROUGHNESS)
        if isinstance(node, unreal.MaterialExpressionTextureSampleParameter2D):
            node.set_editor_property("texture", orm_tex)
            unreal.log("FixMaterials: ORMTex default -> T_Concrete_ORM")
        else:
            unreal.log_warning("FixMaterials: ORM sampler not found on Roughness, got %s" % node)
    else:
        unreal.log_warning("FixMaterials: T_Concrete_ORM missing")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)


def fix_usage_flags():
    done = set()
    for root in ROOTS:
        if not assets.does_directory_exist(root):
            continue
        for path in assets.list_assets(root, recursive=True, include_folder=False):
            obj = assets.load_asset(path)
            if isinstance(obj, unreal.Material):
                base = obj
            elif isinstance(obj, unreal.MaterialInstance):
                base = obj.get_base_material()
            else:
                continue
            if not base:
                continue
            p = base.get_path_name()
            if p in done or not p.startswith("/Game/"):
                continue
            done.add(p)
            changed = False
            for flag in ("used_with_instanced_static_meshes", "used_with_nanite"):
                if not base.get_editor_property(flag):
                    base.set_editor_property(flag, True)
                    changed = True
            if changed:
                mel.recompile_material(base)
                assets.save_loaded_asset(base)
                unreal.log("FixMaterials: usage flags set on " + p)


def fix_engine_parented_meshes():
    """Imported props use material instances whose parent lives in engine or plugin
    content, which can't be saved with the Nanite flag. Those meshes are small, so
    turn Nanite off on them and they render with their real materials."""
    for root in ROOTS:
        if not assets.does_directory_exist(root):
            continue
        for path in assets.list_assets(root, recursive=True, include_folder=False):
            mesh = assets.load_asset(path)
            if not isinstance(mesh, unreal.StaticMesh):
                continue
            ns = mesh.get_editor_property("nanite_settings")
            if not ns.get_editor_property("enabled"):
                continue
            outside = []
            for sm in mesh.get_editor_property("static_materials"):
                mi = sm.get_editor_property("material_interface")
                base = mi.get_base_material() if mi else None
                if base and not base.get_path_name().startswith("/Game/") \
                        and not base.get_editor_property("used_with_nanite"):
                    outside.append(base.get_path_name())
            if outside:
                ns.set_editor_property("enabled", False)
                mesh.set_editor_property("nanite_settings", ns)
                assets.save_loaded_asset(mesh)
                unreal.log("FixMaterials: Nanite off on %s (parent %s)" % (mesh.get_path_name(), outside[0]))


fix_kit_master()
fix_usage_flags()
fix_engine_parented_meshes()
unreal.log("FixMaterials: done")
