"""Downloads the free (CC0) Poly Haven textures and props Zero Strike uses into the repo.

Run outside Unreal (plain Python 3, no packages):  python Tools/FreeAssets/fetch_polyhaven.py
Already-downloaded files are skipped. Everything here is CC0 (https://polyhaven.com/license):
free for any use, no credit required (we credit anyway in docs/CREDITS.md).

Textures go to Content/Environment/Kit/Source/Textures as T_<Set>_{BC,N,ORM}.jpg, the names the
shelter-kit importer (Tools/EnvKit/import_envkit.py) reads. Poly Haven's "arm" map is already
packed AO / Roughness / Metallic, which is exactly the kit's ORM. Normals are the DirectX
flavour Unreal expects.

Props go to Content/Environment/Props/Source/<id>/SM_<id>.gltf with their textures, flattened
to one mesh (flatten_gltf.py);
Tools/FreeAssets/import_free_assets.py imports them in the editor.
"""
import json
import os
import sys
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEX_DIR = os.path.join(ROOT, "Content", "Environment", "Kit", "Source", "Textures")
PROP_DIR = os.path.join(ROOT, "Content", "Environment", "Props", "Source")

# Kit texture set -> Poly Haven texture id
TEXTURES = {
    "ShelterWall": "plastered_wall_04",
    "CinderBlock": "concrete_wall_004",
    "Concrete": "concrete_floor_worn_001",
    "FloorTile": "floor_tiles_06",
    "RivetSteel": "metal_plate_02",
    "Rust": "rusty_metal_02",
    "Wood": "plywood",
}
TEX_RES = "2k"
MAPS = {"BC": "Diffuse", "N": "nor_dx", "ORM": "arm"}

# Props: Poly Haven model id (see ZSDress.cpp for where each one goes)
# Props: Poly Haven model id -> top-level nodes to keep (None = all). Some packs hold several
# variants side by side; we keep one. See ZSDress.cpp for where each prop goes.
PROPS = {
    "wooden_military_crate": None,
    "old_military_crate": ["old_military_crate_a", "old_military_crate_lid_a", "old_military_crate_loop_a",
                           "old_military_crate_latch_a", "old_military_crate_cloth_a"],
    "Barrel_01": None,
    "mounted_fluorescent_lights": ["mounted_fluorescent_lights_d"],
    "korean_fire_extinguisher_01": None,
    "metal_jerrycan_green": None,
    "steel_frame_shelves_01": None,
}
PROP_RES = "1k"

UA = {"User-Agent": "ZeroStrikeAssetFetch/1.0"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=120) as r:
        return r.read()


def save(url, path):
    if os.path.isfile(path) and os.path.getsize(path) > 0:
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = get(url)
    with open(path, "wb") as f:
        f.write(data)
    print("  %s (%d KB)" % (os.path.relpath(path, ROOT), len(data) // 1024))


def main():
    for kit_set, pid in TEXTURES.items():
        print("texture", kit_set, "<-", pid)
        files = json.loads(get("https://api.polyhaven.com/files/" + pid))
        for kind, key in MAPS.items():
            # Old generated PNG of the same slot would shadow the new one; remove it.
            old = os.path.join(TEX_DIR, "T_%s_%s.png" % (kit_set, kind))
            if os.path.isfile(old):
                os.remove(old)
            save(files[key][TEX_RES]["jpg"]["url"], os.path.join(TEX_DIR, "T_%s_%s.jpg" % (kit_set, kind)))
        # The generated paint masks belonged to the old textures.
        old_mask = os.path.join(TEX_DIR, "T_%s_M.png" % kit_set)
        if os.path.isfile(old_mask):
            os.remove(old_mask)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import flatten_gltf
    for pid, only in PROPS.items():
        print("prop", pid)
        base = os.path.join(PROP_DIR, pid)
        flat = os.path.join(base, "SM_" + pid + ".gltf")
        if os.path.isfile(flat):
            continue
        g = json.loads(get("https://api.polyhaven.com/files/" + pid))["gltf"][PROP_RES]["gltf"]
        src = os.path.join(base, pid + ".gltf")
        save(g["url"], src)
        for rel, inc in g.get("include", {}).items():
            save(inc["url"], os.path.join(base, rel))
        # One mesh, transforms baked, so the editor imports it as one static mesh. The original
        # multi-node file is removed afterwards; its textures are shared and kept.
        flatten_gltf.main(src, flat, only)
        src_bin = json.load(open(src))["buffers"][0]["uri"]
        os.remove(src)
        os.remove(os.path.join(base, src_bin))
    return 0


if __name__ == "__main__":
    sys.exit(main())
