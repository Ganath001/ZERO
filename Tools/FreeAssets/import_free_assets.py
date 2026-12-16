"""Brings Zero Strike's free ready-made assets into the project. Runs in the Unreal editor.

Content/Python/init_unreal.py runs this by itself when the editor opens, once per version
(the marker is Saved/ZeroStrike/free_assets_v<N>.done; delete it to run again). By hand:
    Tools > Execute Python Script > Tools/FreeAssets/import_free_assets.py

1. Unreal's own template characters, arms, weapons and animations. Every Unreal install ships
   them under <Engine>/Templates (the content you get when you make a new First Person or Third
   Person project). They are copied, as they are, into this project's Content folder at the
   same /Game paths, so their internal references still work. Nothing is downloaded, and
   Epic's licence lets you use them in Unreal projects. Existing files are never overwritten.
   The game finds the meshes and animations by name at runtime (Source/ZeroStrike/ZSAssets.cpp).
2. The Poly Haven props (CC0) in Content/Environment/Props/Source/<id>/SM_<id>.gltf are
   imported to /Game/Environment/Props/<id>/ (ZSDress.cpp places them in the map).

A report of what was found goes to Saved/ZeroStrike/free_assets_report.txt.
"""
import os
import shutil
import unreal

VERSION = 1
PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
CONTENT = os.path.join(PROJECT, "Content")
ENGINE = unreal.Paths.convert_relative_path_to_full(unreal.Paths.engine_dir())
TEMPLATES = os.path.normpath(os.path.join(ENGINE, "..", "Templates"))
SAVED = os.path.join(PROJECT, "Saved", "ZeroStrike")
MARKER = os.path.join(SAVED, "free_assets_v%d.done" % VERSION)
PROPS_SRC = os.path.join(CONTENT, "Environment", "Props", "Source")
PROPS_DEST = "/Game/Environment/Props"

# Template content folders worth copying: names containing any of these words.
WANTED = ("character", "mannequin", "firstperson", "weapon", "shooter", "anim", "arms", "fpweapon")

report = []


def log(msg):
    report.append(msg)
    unreal.log("Zero Strike free assets: " + msg)


def template_content_roots():
    """Every <...>/Content folder under Templates that holds characters, arms or weapons."""
    roots = []
    if not os.path.isdir(TEMPLATES):
        log("no Templates folder at " + TEMPLATES)
        return roots
    for dirpath, dirnames, _ in os.walk(TEMPLATES):
        if os.path.basename(dirpath) != "Content":
            continue
        dirnames[:] = []  # don't descend into Content here; copy_tree walks it
        parent = os.path.relpath(os.path.dirname(dirpath), TEMPLATES).lower().replace("\\", "/")
        # Low-detail duplicates of the same resources live under TemplateResources/Low.
        if "/low/" in "/" + parent + "/":
            continue
        if any(w in parent for w in WANTED):
            roots.append(dirpath)
        else:
            # A template project (TP_FirstPersonBP...): take only its wanted top folders.
            for top in os.listdir(dirpath):
                if any(w in top.lower() for w in WANTED) and os.path.isdir(os.path.join(dirpath, top)):
                    roots.append(os.path.join(dirpath, top))
    return roots


def copy_tree(src_root):
    """Copies src_root into Content at the matching /Game path. Skips maps and existing files."""
    # src_root is either a Content folder or a folder inside one.
    content_dir = src_root
    while os.path.basename(content_dir) != "Content":
        content_dir = os.path.dirname(content_dir)
    copied = 0
    for dirpath, _, files in os.walk(src_root):
        for f in files:
            if f.lower().endswith(".umap"):
                continue
            src = os.path.join(dirpath, f)
            dst = os.path.join(CONTENT, os.path.relpath(src, content_dir))
            if os.path.exists(dst):
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            copied += 1
    log("copied %d files from %s" % (copied, os.path.relpath(src_root, TEMPLATES)))
    return copied


def import_props():
    if not os.path.isdir(PROPS_SRC):
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for pid in sorted(os.listdir(PROPS_SRC)):
        src = os.path.join(PROPS_SRC, pid, "SM_" + pid + ".gltf")
        dest = PROPS_DEST + "/" + pid
        if not os.path.isfile(src):
            continue
        if unreal.EditorAssetLibrary.does_directory_exist(dest) and unreal.EditorAssetLibrary.list_assets(dest):
            log("prop already imported: " + pid)
            continue
        task = unreal.AssetImportTask()
        task.filename = src
        task.destination_path = dest
        task.automated = True
        task.replace_existing = True
        task.save = True
        tools.import_asset_tasks([task])
        log("imported prop %s -> %s" % (pid, ", ".join(task.get_editor_property("imported_object_paths") or [])))


def list_found():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    for cls in ("SkeletalMesh", "StaticMesh", "AnimSequence"):
        try:
            assets = reg.get_assets_by_class(unreal.TopLevelAssetPath("/Script/Engine", cls))
        except Exception:
            continue
        names = sorted(str(a.package_name) for a in assets if str(a.package_name).startswith("/Game/")
                       and "/Environment/" not in str(a.package_name) and "/ZS/" not in str(a.package_name))
        log("%s (%d): %s" % (cls, len(names), ", ".join(names[:200])))


def run():
    os.makedirs(SAVED, exist_ok=True)
    roots = template_content_roots()
    copied = sum(copy_tree(r) for r in roots)
    if copied:
        unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
    import_props()
    list_found()
    with open(os.path.join(SAVED, "free_assets_report.txt"), "w") as f:
        f.write("\n".join(report) + "\n")
    with open(MARKER, "w") as f:
        f.write("ok\n")
    log("done. If characters or the rifle are missing in game, send Claude "
        "Saved/ZeroStrike/free_assets_report.txt")


if __name__ == "__main__":
    run()
