"""Bakes every node transform of a glTF into its vertices and merges all meshes into one mesh
on one root node, so Unreal imports the prop as a single static mesh with the right shape.

    python Tools/FreeAssets/flatten_gltf.py <in.gltf> <out.gltf> [root,node,names]

With a node list, only those top-level nodes are kept (packs that hold several variants).

Positions and normals are transformed; texture coordinates, tangents (dropped; Unreal rebuilds
them), indices and materials are kept. Writes one new .bin next to out.gltf.
"""
import json
import os
import sys

import numpy as np

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def node_matrix(n):
    if "matrix" in n:
        return np.array(n["matrix"], dtype=np.float64).reshape(4, 4).T
    t = np.array(n.get("translation", [0, 0, 0]), dtype=np.float64)
    x, y, z, w = n.get("rotation", [0, 0, 0, 1])
    s = np.array(n.get("scale", [1, 1, 1]), dtype=np.float64)
    r = np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ])
    m = np.eye(4)
    m[:3, :3] = r * s
    m[:3, 3] = t
    return m


def main(src, dst, only=None):
    g = json.load(open(src))
    base = os.path.dirname(os.path.abspath(src))
    bins = [open(os.path.join(base, b["uri"]), "rb").read() for b in g["buffers"]]

    def read(ai):
        a = g["accessors"][ai]
        bv = g["bufferViews"][a["bufferView"]]
        dt = np.dtype(CT[a["componentType"]])
        n = NC[a["type"]]
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = bv.get("byteStride", 0) or dt.itemsize * n
        raw = bins[bv["buffer"]]
        rows = [np.frombuffer(raw, dtype=dt, count=n, offset=off + i * stride) for i in range(a["count"])] \
            if stride != dt.itemsize * n else None
        if rows is None:
            arr = np.frombuffer(raw, dtype=dt, count=n * a["count"], offset=off).reshape(a["count"], n)
        else:
            arr = np.stack(rows)
        return arr.copy()

    out_bin = bytearray()
    pos_accs = []
    views, accs, prims = [], [], []

    def add(arr, ctype, atype, target):
        arr = np.ascontiguousarray(arr)
        while len(out_bin) % 4:
            out_bin.append(0)
        views.append({"buffer": 0, "byteOffset": len(out_bin), "byteLength": arr.nbytes, "target": target})
        out_bin.extend(arr.tobytes())
        acc = {"bufferView": len(views) - 1, "componentType": ctype, "count": int(arr.shape[0]), "type": atype}
        if atype == "VEC3" and ctype == 5126:
            acc["min"] = arr.min(axis=0).tolist()
            acc["max"] = arr.max(axis=0).tolist()
        accs.append(acc)
        return len(accs) - 1

    def walk(ni, parent):
        n = g["nodes"][ni]
        m = parent @ node_matrix(n)
        if "mesh" in n:
            nm = np.linalg.inv(m[:3, :3]).T
            for p in g["meshes"][n["mesh"]]["primitives"]:
                at = p["attributes"]
                pos = read(at["POSITION"]).astype(np.float64)
                pos = (np.c_[pos, np.ones(len(pos))] @ m.T)[:, :3].astype(np.float32)
                newat = {"POSITION": add(pos, 5126, "VEC3", 34962)}
                pos_accs.append(newat["POSITION"])
                if "NORMAL" in at:
                    nr = read(at["NORMAL"]).astype(np.float64) @ nm.T
                    nr /= np.maximum(np.linalg.norm(nr, axis=1, keepdims=True), 1e-9)
                    newat["NORMAL"] = add(nr.astype(np.float32), 5126, "VEC3", 34962)
                for k in ("TEXCOORD_0", "TEXCOORD_1"):
                    if k in at:
                        newat[k] = add(read(at[k]).astype(np.float32), 5126, "VEC2", 34962)
                np_ = {"attributes": newat, "mode": p.get("mode", 4)}
                if "indices" in p:
                    idx = read(p["indices"]).reshape(-1).astype(np.uint32)
                    det = np.linalg.det(m[:3, :3])
                    if det < 0:  # mirrored node: keep the faces pointing outwards
                        idx = idx.reshape(-1, 3)[:, ::-1].reshape(-1)
                    np_["indices"] = add(idx.reshape(-1, 1), 5125, "SCALAR", 34963)
                if "material" in p:
                    np_["material"] = p["material"]
                prims.append(np_)
        for c in n.get("children", []):
            walk(c, m)

    scene = g["scenes"][g.get("scene", 0)]
    for r in scene["nodes"]:
        if only and g["nodes"][r].get("name") not in only:
            continue
        walk(r, np.eye(4))

    name = os.path.splitext(os.path.basename(dst))[0]
    bin_name = name + ".bin"
    out = {
        "asset": {"version": "2.0", "generator": "ZeroStrike flatten_gltf"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": name, "mesh": 0}],
        "meshes": [{"name": name, "primitives": prims}],
        "accessors": accs,
        "bufferViews": views,
        "buffers": [{"uri": bin_name, "byteLength": len(out_bin)}],
    }
    for k in ("materials", "textures", "images", "samplers"):
        if k in g:
            out[k] = g[k]
    with open(os.path.join(os.path.dirname(os.path.abspath(dst)), bin_name), "wb") as f:
        f.write(out_bin)
    json.dump(out, open(dst, "w"), indent=1)
    lo = np.min([accs[i]["min"] for i in pos_accs], axis=0)
    hi = np.max([accs[i]["max"] for i in pos_accs], axis=0)
    print("%s: %d primitives, size %s m" % (name, len(prims), np.round(hi - lo, 3).tolist()))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3].split(",") if len(sys.argv) > 3 else None)
