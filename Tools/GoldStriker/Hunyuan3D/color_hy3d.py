"""Paint the Hunyuan3D Gold Striker mesh in the Gold Striker look (run in Blender, headless).

  Tools\\Blender\\run_blender.cmd Tools\\GoldStriker\\Hunyuan3D\\color_hy3d.py -- [--res 2048] [--render DIR]

Input: GoldStriker_hy3d_clean.glb (85 cm, from Tools/Hunyuan3D/clean_generated.py).
Output: SM_GoldStriker_HY.glb next to this script: muzzle +X, right side -Y, one material
MI_GoldStriker_HY with baked textures (base colour, metal/rough, emissive).

The generated mesh has no parts, so colour is painted by position (cm along X, height Z) and
facing: the design is the old Gold Striker's (black body, carbon suppressor and grip, gold trim,
gold stock plates, neon gold circuit traces with nodes, neon purple accents, smoked magazine,
ZERO STRIKE lettering). It is rasterised per texel, so lines stay sharp on the lumpy mesh.
Uses only numpy (bundled with Blender). Review only until the person approves.
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
RES = int(argv[argv.index("--res") + 1]) if "--res" in argv else 2048
RENDER = argv[argv.index("--render") + 1] if "--render" in argv else None

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "GoldStriker_hy3d_clean.glb"))
ob = [o for o in bpy.data.objects if o.type == "MESH"][0]
bpy.context.view_layer.objects.active = ob
ob.select_set(True)
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
ob.data.transform(Matrix.Rotation(math.pi, 4, "Z") @ ob.matrix_world)  # muzzle to +X
ob.matrix_world = Matrix.Identity(4)
ob.name = ob.data.name = "SM_GoldStriker_HY"

# ---- UVs -------------------------------------------------------------------------------
me = ob.data
while me.uv_layers:
    me.uv_layers.remove(me.uv_layers[0])
me.uv_layers.new(name="UVMap")
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.004)
bpy.ops.object.mode_set(mode="OBJECT")
me.calc_loop_triangles()

# ---- Palette (linear RGB, metallic, roughness, emission) -------------------------------
BLACK = ((0.016, 0.016, 0.019), 0.55, 0.36, (0, 0, 0))
CARBON = ((0.028, 0.028, 0.032), 0.15, 0.5, (0, 0, 0))
CARBON2 = ((0.012, 0.012, 0.014), 0.15, 0.5, (0, 0, 0))
GOLD = ((0.83, 0.60, 0.26), 1.0, 0.22, (0, 0, 0))
NGOLD = ((1.0, 0.62, 0.12), 0.0, 0.3, (1.0, 0.5, 0.06))
NPURP = ((0.45, 0.08, 0.9), 0.0, 0.3, (0.42, 0.05, 1.0))
SMOKE = ((0.022, 0.016, 0.034), 0.0, 0.16, (0, 0, 0))
EMIT_STRENGTH = 2.2

# 5x7 letters for the side lettering.
FONT = {
    "Z": ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "I": ["11111", "00100", "00100", "00100", "00100", "00100", "11111"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    " ": ["00000"] * 7,
}
TEXT = "ZERO STRIKE"
GLYPH = np.array([[[c == "1" for c in row] for row in FONT[ch]] for ch in TEXT])  # n,7,5


def lettering(u, v, x0, z0, h):
    """True where (u, v) in cm falls on a lit pixel of TEXT, bottom-left at (x0, z0)."""
    cell = h / 7.0
    gu = (u - x0) / cell
    gv = (z0 + h - v) / cell
    ch = np.floor(gu / 6.0).astype(int)
    col = np.floor(gu - ch * 6.0).astype(int)
    row = np.floor(gv).astype(int)
    ok = (gu >= 0) & (ch < len(TEXT)) & (col < 5) & (row >= 0) & (row < 7)
    out = np.zeros(u.shape, bool)
    out[ok] = GLYPH[ch[ok], row[ok], col[ok]]
    return out


def paint(P, N):
    """P, N: (k,3) positions in cm and unit normals. Returns base, metal, rough, emit arrays."""
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    ny = N[:, 1]
    side = np.abs(ny) > 0.5
    k = len(x)
    lab = np.full(k, 0)  # index into LOOKS
    LOOKS = [BLACK, CARBON, CARBON2, GOLD, NGOLD, NPURP, SMOKE]
    B, C, C2, G, NG, NP, SM = range(7)

    def put(mask, look):
        lab[mask] = look

    def band(a, lo, hi):
        return (a >= lo) & (a <= hi)

    # Weave for carbon parts (5 mm checker).
    weave = ((np.floor(x / 0.5) + np.floor((z + y) / 0.5)) % 2) == 0

    sup = x > 22.5
    mag = band(x, -6.5, 5.0) & (z < -4.5)
    grip = band(x, -23, -9.5) & (z < -3.0)
    guard = band(x, -9.5, -6.5) & (z < 1.0)
    sight = (z > 11.6) & band(x, -9, 5)
    stock = x < -22.5
    body = ~(sup | mag | grip | guard | sight | stock)

    # Body: black, carbon top rail, gold trim lines, neon circuit traces, lettering.
    put(body, B)
    put(body & (z > 10.0) & (N[:, 2] > 0.75), C)
    put(body & (np.abs(y) > 3.6) & band(x, 10, 15.5), G)  # charging knob
    s = body & side
    u = np.where(ny < 0, x, -x)  # reads left-to-right on both sides
    put(s & band(z, 9.0, 9.45) & band(x, -21, 21), G)
    put(s & band(z, 1.55, 2.0) & band(x, 3.5, 21.5), G)
    put(s & band(z, -2.6, -2.15) & band(x, -21, -7), G)
    trace = ((band(z, 4.95, 5.3) & band(x, -17, -1.6)) | (band(x, -1.95, -1.6) & band(z, 4.95, 6.6))
             | (band(z, 6.25, 6.6) & band(x, -1.95, 17)) | (band(z, 3.4, 3.75) & band(x, 4, 14))
             | (band(x, 3.65, 4.0) & band(z, 3.4, 6.6)))
    nodes = np.zeros(k, bool)
    for nx_, nz_ in ((-17, 5.12), (17, 6.42), (14, 3.57), (8.5, 6.42), (-9, 5.12)):
        nodes |= (x - nx_) ** 2 + (z - nz_) ** 2 < 0.45 ** 2
    put(s & (trace | nodes), NG)
    put(s & ((band(z, 7.45, 7.75) & band(x, 7, 19)) | (band(z, 7.45, 7.75) & band(x, -20, -11))
             | (band(z, 7.45, 8.6) & band(x, -11.3, -11))), NP)
    put(s & lettering(u, z, np.where(ny < 0, -16.0, 0.5), 2.35, 1.6) & band(x, -17, 1), NG)

    # Suppressor: carbon weave, gold caps, rings and diamonds.
    put(sup & weave, C)
    put(sup & ~weave, C2)
    dd = np.full(k, 9.0)
    for xc in (29.2, 35.8):
        dd = np.minimum(dd, np.abs(x - xc) / 2.2 + np.abs(z - 5.3) / 1.7)
    put(sup & ((x > 40.9) | (x < 24.2) | band(x, 26.0, 26.4) | band(x, 38.6, 39.0)), G)
    put(sup & side & (band(dd, 0.78, 1.0) | (dd < 0.28)), G)

    # Magazine: smoked, neon window, gold base plate and ribs.
    put(mag, SM)
    put(mag & side & band(x, -1.3, 0.6) & band(z, -11.6, -5.8), NP)
    put(mag & (z < -12.7), G)
    put(mag & side & band(z, -5.4, -5.0), G)

    put(grip & weave, C)
    put(grip & ~weave, C2)
    put(guard, G)

    put(sight, B)
    put(sight & (np.abs(N[:, 0]) > 0.75) & (z > 12.4), NP)

    put(stock, B)
    put(stock & side & (z < 3.6) & (z > -6.0), G)
    put(stock & (x < -41.6), C)  # butt pad

    looks = np.array([l[0] for l in LOOKS])[lab]
    metal = np.array([l[1] for l in LOOKS])[lab]
    rough = np.array([l[2] for l in LOOKS])[lab]
    emit = np.array([l[3] for l in LOOKS])[lab]
    return looks, metal, rough, emit


# ---- Rasterise every triangle into UV space -------------------------------------------
uv = np.array([d.uv[:] for d in me.uv_layers.active.data])
co = np.array([v.co[:] for v in me.vertices]) * 100.0
pix_idx, pos, nrm = [], [], []
for t in me.loop_triangles:
    L = t.loops
    T = uv[list(L)] * RES - 0.5
    V = co[list(t.vertices)]
    n = np.array(t.normal[:])
    x0, y0 = np.floor(T.min(0)).astype(int) - 1
    x1, y1 = np.ceil(T.max(0)).astype(int) + 1
    gx, gy = np.meshgrid(np.arange(max(x0, 0), min(x1, RES - 1) + 1),
                         np.arange(max(y0, 0), min(y1, RES - 1) + 1))
    p = np.stack([gx.ravel(), gy.ravel()], 1).astype(float)
    a, b, c = T
    den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
    if abs(den) < 1e-12:
        continue
    w0 = ((b[1] - c[1]) * (p[:, 0] - c[0]) + (c[0] - b[0]) * (p[:, 1] - c[1])) / den
    w1 = ((c[1] - a[1]) * (p[:, 0] - c[0]) + (a[0] - c[0]) * (p[:, 1] - c[1])) / den
    w2 = 1 - w0 - w1
    e = -0.6 / max(np.abs(T.max(0) - T.min(0)).max(), 1)  # tiny overdraw closes seams
    m = (w0 >= e) & (w1 >= e) & (w2 >= e)
    if not m.any():
        continue
    W = np.stack([w0[m], w1[m], w2[m]], 1).clip(0, 1)
    W /= W.sum(1, keepdims=True)
    pix_idx.append((p[m, 1] * RES + p[m, 0]).astype(int))
    pos.append(W @ V)
    nrm.append(np.repeat(n[None], m.sum(), 0))
pix_idx = np.concatenate(pix_idx)
looks, metal, rough, emit = paint(np.concatenate(pos), np.concatenate(nrm))

img_base = np.zeros((RES * RES, 4)); img_mr = np.zeros((RES * RES, 4)); img_em = np.zeros((RES * RES, 4))
filled = np.zeros(RES * RES, bool)
img_base[pix_idx, :3] = looks
img_mr[pix_idx, 1] = rough
img_mr[pix_idx, 2] = metal
img_em[pix_idx, :3] = emit
filled[pix_idx] = True

# Bleed colours 8 px into the gutters so mip-maps don't show seams.
for _ in range(8):
    f2 = filled.reshape(RES, RES)
    grow = np.zeros_like(f2)
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        sh = np.roll(np.roll(f2, dy, 0), dx, 1) & ~f2 & ~grow
        src = np.roll(np.roll(np.arange(RES * RES).reshape(RES, RES), dy, 0), dx, 1)
        tgt = np.flatnonzero(sh)
        s_ = src.ravel()[tgt]
        for im in (img_base, img_mr, img_em):
            im[tgt] = im[s_]
        grow |= sh
    filled |= grow.ravel()
for im in (img_base, img_mr, img_em):
    im[:, 3] = 1.0


def make_image(name, data, srgb):
    im = bpy.data.images.new(name, RES, RES, alpha=False, float_buffer=False)
    im.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
    px = data.copy()
    if srgb:  # linear -> sRGB for an 8-bit colour texture
        lin = px[:, :3]
        px[:, :3] = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(lin, 1 / 2.4) - 0.055)
    im.pixels.foreach_set(px.astype(np.float32).ravel())
    im.file_format = "PNG"
    im.pack()
    return im


I_BASE = make_image("T_GoldStriker_HY_BaseColor", img_base, True)
I_MR = make_image("T_GoldStriker_HY_MetalRough", img_mr, False)
I_EM = make_image("T_GoldStriker_HY_Emissive", img_em, True)

mat = bpy.data.materials.new("MI_GoldStriker_HY")
mat.use_nodes = True
nt = mat.node_tree
bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
tb = nt.nodes.new("ShaderNodeTexImage"); tb.image = I_BASE
tm = nt.nodes.new("ShaderNodeTexImage"); tm.image = I_MR
te = nt.nodes.new("ShaderNodeTexImage"); te.image = I_EM
sep = nt.nodes.new("ShaderNodeSeparateColor")
nt.links.new(tb.outputs["Color"], bsdf.inputs["Base Color"])
nt.links.new(tm.outputs["Color"], sep.inputs["Color"])
nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
nt.links.new(te.outputs["Color"], bsdf.inputs["Emission Color"])
bsdf.inputs["Emission Strength"].default_value = EMIT_STRENGTH
me.materials.clear()
me.materials.append(mat)
bpy.ops.object.shade_smooth()

out = os.path.join(HERE, "SM_GoldStriker_HY.glb")
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True)
print(f"[hy] wrote {out}: {len(me.loop_triangles)} tris, {RES}px textures")

if RENDER:
    from mathutils import Vector
    os.makedirs(RENDER, exist_ok=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 64
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = 1600, 900
    sc.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("Studio"); sc.world = w; w.use_nodes = True
    next(n for n in w.node_tree.nodes if n.type == "BACKGROUND").inputs[0].default_value = (0.03, 0.031, 0.036, 1)
    c = Vector((0, 0, 0))

    def look(o, loc):
        o.location = loc
        o.rotation_euler = (c - Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    for name, loc, power, size, col in (("Key", (0.3, -1.2, 0.9), 45, 0.9, (1, .95, .88)),
                                        ("Fill", (-0.9, -0.9, 0.2), 14, 1.2, (.8, .85, 1)),
                                        ("Rim", (0.2, 1.0, 0.8), 40, 0.8, (.85, .8, 1)),
                                        ("Top", (0.1, -0.1, 1.3), 14, 1.5, (1, 1, 1))):
        ld = bpy.data.lights.new(name, "AREA"); ld.energy = power; ld.size = size; ld.color = col
        lo = bpy.data.objects.new(name, ld); sc.collection.objects.link(lo); look(lo, loc)

    def cam(name, loc, ortho=None):
        cd = bpy.data.cameras.new(name)
        if ortho:
            cd.type = "ORTHO"; cd.ortho_scale = ortho
        co_ = bpy.data.objects.new(name, cd); sc.collection.objects.link(co_); look(co_, loc)
        return co_

    for nm, cm in (("hy_side.png", cam("Side", (0, -3.0, 0), ortho=0.95)),
                   ("hy_hero.png", cam("Hero", (0.68, -1.12, 0.3))),
                   ("hy_other_side.png", cam("Side2", (0, 3.0, 0), ortho=0.95))):
        sc.camera = cm
        sc.render.filepath = os.path.join(RENDER, nm)
        bpy.ops.render.render(write_still=True)
