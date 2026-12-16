"""Small mesh toolkit for baking Stillpoint: rounded boxes, lathes, extrusions, weighted
normals and a glTF (.glb) writer. Coordinates are Unreal world centimetres (X forward,
Y right, Z up) until export."""
import json
import math
import struct
import numpy as np


# ---------- transforms ----------
def rot_matrix(pitch=0.0, yaw=0.0, roll=0.0):
    """Unreal FRotator (degrees) as a 3x3 matrix acting on column vectors."""
    p, y, r = (math.radians(a) for a in (pitch, yaw, roll))
    R = np.array([[1, 0, 0], [0, math.cos(r), -math.sin(r)], [0, math.sin(r), math.cos(r)]])
    P = np.array([[math.cos(p), 0, -math.sin(p)], [0, 1, 0], [math.sin(p), 0, math.cos(p)]])
    Y = np.array([[math.cos(y), -math.sin(y), 0], [math.sin(y), math.cos(y), 0], [0, 0, 1]])
    return Y @ P @ R


def place(V, centre=(0, 0, 0), rot=(0, 0, 0)):
    return V @ rot_matrix(*rot).T + np.asarray(centre, float)


def signed_volume(V, F):
    a, b, c = V[F[:, 0]], V[F[:, 1]], V[F[:, 2]]
    return np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6


def outward(V, F):
    """Flip a closed mesh so its faces point outward (positive volume)."""
    return F[:, ::-1].copy() if signed_volume(V, F) < 0 else F


# ---------- primitives (local space, centred) ----------
def _axis(h, r, seg):
    if r < .05 or seg < 1:
        return [-h, h]
    t = np.linspace(math.pi / 2, 0, seg + 1)
    neg = list(-(h - r) - r * np.sin(t))   # -h ... -(h-r)
    return neg + [-v for v in reversed(neg)]


def rbox(sx, sy, sz, r=2.0, seg=2):
    """Box with all edges rounded with radius r (flat faces stay single quads)."""
    hx, hy, hz = sx / 2, sy / 2, sz / 2
    r = max(0.0, min(r, hx - .01, hy - .01, hz - .01))
    ax = [np.array(_axis(h, r, seg)) for h in (hx, hy, hz)]
    Vs, Fs, off = [], [], 0
    for axis in range(3):
        for sign in (-1, 1):
            u_ax, v_ax = [a for a in range(3) if a != axis]
            U, W = np.meshgrid(ax[u_ax], ax[v_ax], indexing="ij")
            P = np.zeros(U.shape + (3,))
            P[..., axis] = sign * (hx, hy, hz)[axis]
            P[..., u_ax] = U
            P[..., v_ax] = W
            P = P.reshape(-1, 3)
            nu, nv = U.shape
            idx = np.arange(nu * nv).reshape(nu, nv)
            a, b, c, d = idx[:-1, :-1].ravel(), idx[1:, :-1].ravel(), idx[1:, 1:].ravel(), idx[:-1, 1:].ravel()
            F = np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)])
            # orient each face's quads outward
            n = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
            if (n[:, axis] * sign).sum() < 0:
                F = F[:, ::-1]
            Vs.append(P); Fs.append(F + off); off += len(P)
    V = np.concatenate(Vs); F = np.concatenate(Fs)
    if r > 0:
        inner = np.clip(V, -np.array([hx - r, hy - r, hz - r]), np.array([hx - r, hy - r, hz - r]))
        d = V - inner
        L = np.linalg.norm(d, axis=1, keepdims=True)
        V = np.where(L > 1e-6, inner + d / np.maximum(L, 1e-9) * r, V)
    return V, F


def lathe(profile, seg=32, a0=0.0, a1=2 * math.pi):
    """Revolve [(radius, z), ...] (bottom to top) around Z."""
    full = abs(a1 - a0 - 2 * math.pi) < 1e-6
    n = seg if full else seg + 1
    ang = np.linspace(a0, a1, seg + 1)[:n]
    rows = []
    for (rad, z) in profile:
        rows.append(np.stack([rad * np.cos(ang), rad * np.sin(ang), np.full(n, z)], 1))
    V = np.concatenate(rows)
    F = []
    for i in range(len(profile) - 1):
        for j in range(seg):
            a = i * n + j; b = i * n + (j + 1) % n; c = (i + 1) * n + (j + 1) % n; d = (i + 1) * n + j
            F += [(a, b, c), (a, c, d)]
    F = np.array(F)
    # drop triangles collapsed onto the axis
    A, B, C = V[F[:, 0]], V[F[:, 1]], V[F[:, 2]]
    keep = np.linalg.norm(np.cross(B - A, C - A), axis=1) > 1e-9
    F = F[keep]
    return V, outward(V, F) if full else F


def cyl(d, h, seg=32, bevel=0.0):
    r = d / 2
    b = min(bevel, r * .4, h * .4)
    prof = [(0, -h / 2), (r - b, -h / 2)]
    if b > 0:
        prof += [(r - b * .3, -h / 2 + b * .3), (r, -h / 2 + b)]
        prof += [(r, h / 2 - b), (r - b * .3, h / 2 - b * .3)]
    else:
        prof += [(r, -h / 2), (r, h / 2)]
    prof += [(r - b, h / 2), (0, h / 2)]
    return lathe(prof, seg)


def torus(R, r, seg=48, tube=12):
    t = np.linspace(-math.pi / 2, 1.5 * math.pi, tube + 1)
    prof = [(R + r * math.cos(a), r * math.sin(a)) for a in t]
    V, F = lathe(prof, seg)
    return V, outward(V, F)


def extrude(poly, L, pivot=0):
    """Extrude a closed 2D profile [(y, z), ...] along X from 0 to L. Caps are fanned from
    poly[pivot], so the profile must be star-shaped around that point."""
    P = np.array(poly, float); n = len(P)
    V = np.concatenate([np.c_[np.zeros(n), P], np.c_[np.full(n, L), P]])
    F = []
    for i in range(n):
        j = (i + 1) % n
        F += [(i, j, n + j), (i, n + j, n + i)]
    for i in range(n):
        j = (i + 1) % n
        if pivot in (i, j):
            continue
        F += [(pivot, j, i), (n + pivot, n + i, n + j)]
    F = np.array(F)
    return V, outward(V, F)


# ---------- weighted, angle-limited normals ----------
def smooth_normals(V, F, angle=40.0):
    """Per-corner normals averaged over neighbouring faces within `angle` degrees,
    weighted by face area (so big flat faces stay flat and bevels shade smoothly)."""
    A, B, C = V[F[:, 0]], V[F[:, 1]], V[F[:, 2]]
    fn = np.cross(B - A, C - A)
    area = np.linalg.norm(fn, axis=1)
    fnu = fn / np.maximum(area, 1e-12)[:, None]
    corners = F.ravel()
    cface = np.repeat(np.arange(len(F)), 3)
    key = np.round(V[corners] * 20).astype(np.int64)
    _, gid = np.unique(key, axis=0, return_inverse=True)
    gid = gid.ravel()
    order = np.argsort(gid, kind="stable")
    g_sorted = gid[order]
    starts = np.r_[0, np.flatnonzero(np.diff(g_sorted)) + 1]
    counts = np.diff(np.r_[starts, len(g_sorted)])
    G = counts.max()
    # neighbour table per corner: all corners in the same group (padded with -1)
    grp_of = np.repeat(np.arange(len(starts)), counts)
    pos_in = np.arange(len(order)) - starts[grp_of]
    table = -np.ones((len(starts), G), np.int64)
    table[grp_of, pos_in] = order
    neigh = table[gid]                         # (corners, G)
    valid = neigh >= 0
    nf = cface[np.where(valid, neigh, 0)]
    nfn = fnu[nf]; nar = area[nf]
    me = fnu[cface][:, None, :]
    ok = valid & (np.einsum("cgk,cgk->cg", nfn, np.broadcast_to(me, nfn.shape)) > math.cos(math.radians(angle)))
    acc = (nfn * (nar * ok)[..., None]).sum(1)
    L = np.linalg.norm(acc, axis=1, keepdims=True)
    N = np.where(L > 1e-12, acc / np.maximum(L, 1e-12), fnu[cface])
    return N   # one per corner, in F.ravel() order


# ---------- accumulation and export ----------
class Bake:
    def __init__(self, angle=40.0):
        self.parts = {}
        self.angle = angle

    def add(self, look, VF, centre=(0, 0, 0), rot=(0, 0, 0), smooth=True):
        V, F = VF
        V = place(V, centre, rot)
        N = smooth_normals(V, F, self.angle if smooth else 0.01)
        self.parts.setdefault(look, []).append((V[F.ravel()], N))

    def tris(self, look):
        return sum(len(p[0]) for p in self.parts.get(look, [])) // 3

    def export(self, look, path, anchors):
        P = np.concatenate([p[0] for p in self.parts[look]])
        N = np.concatenate([p[1] for p in self.parts[look]])
        # tiny anchor triangles far outside the map fix the mesh bounds (see ZSBaked.h)
        for a in anchors:
            a = np.array(a, float)
            P = np.concatenate([P, [a, a + (1, 0, 0), a + (0, 1, 0)]])
            N = np.concatenate([N, [(0, 0, 1)] * 3])
        # world-projected UVs (1 unit = 1 m), by dominant normal axis
        ab = np.abs(N); dom = ab.argmax(1)
        U = np.where(dom == 2, P[:, 0], P[:, 1]) / 100
        Vv = np.where(dom == 2, P[:, 1], P[:, 2]) / 100
        # Unreal cm (X fwd, Y right, Z up, left-handed) -> glTF m (right-handed, Y up)
        G = np.stack([P[:, 1], P[:, 2], -P[:, 0]], 1) / 100
        GN = np.stack([N[:, 1], N[:, 2], -N[:, 0]], 1)
        UV = np.stack([U, -Vv], 1)
        # the axis change mirrors, so reverse each triangle's winding
        T = np.arange(len(G)).reshape(-1, 3)[:, [0, 2, 1]]
        # weld identical corners
        q = np.concatenate([np.round(G * 2000), np.round(GN * 200), np.round(UV * 2000)], 1).astype(np.int64)
        _, first, inv = np.unique(q, axis=0, return_index=True, return_inverse=True)
        G, GN, UV = G[first].astype(np.float32), GN[first].astype(np.float32), UV[first].astype(np.float32)
        idx = inv.ravel()[T].astype(np.uint32)
        write_glb(path, look, G, GN, UV, idx)
        return len(idx)


def write_glb(path, name, P, N, UV, I):
    bufs = [P.tobytes(), N.tobytes(), UV.tobytes(), I.tobytes()]
    offs, blob = [], b""
    for b in bufs:
        offs.append(len(blob)); blob += b + b"\0" * ((4 - len(b) % 4) % 4)
    gl = {
        "asset": {"version": "2.0", "generator": "Zero Strike bake_stillpoint.py"},
        "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": name}],
        "materials": [{"name": "MI_Kit_" + name, "pbrMetallicRoughness": {"baseColorFactor": [.7, .7, .7, 1], "metallicFactor": 0, "roughnessFactor": .6}}],
        "meshes": [{"name": name, "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": offs[0], "byteLength": len(bufs[0]), "target": 34962},
            {"buffer": 0, "byteOffset": offs[1], "byteLength": len(bufs[1]), "target": 34962},
            {"buffer": 0, "byteOffset": offs[2], "byteLength": len(bufs[2]), "target": 34962},
            {"buffer": 0, "byteOffset": offs[3], "byteLength": len(bufs[3]), "target": 34963}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": len(P), "type": "VEC3", "min": P.min(0).tolist(), "max": P.max(0).tolist()},
            {"bufferView": 1, "componentType": 5126, "count": len(N), "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": len(UV), "type": "VEC2"},
            {"bufferView": 3, "componentType": 5125, "count": len(I.ravel()), "type": "SCALAR"}],
    }
    js = json.dumps(gl).encode(); js += b" " * ((4 - len(js) % 4) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A)); f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942)); f.write(blob)
