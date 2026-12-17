"""
GOLD STRIKER -- Zero Strike (UE5) hero rifle, procedural hard-surface build.

Run headless:  python build_goldstriker.py [--out DIR] [--render] [--compare]
  (with Blender-as-a-module bpy; also works via  blender -b -P build_goldstriker.py -- --render)

Conventions (same as the Gemini blockout): metres, muzzle points +X, up is +Z,
origin near the grip / trigger area, bore axis on Z = 0.
All side-profile coordinates are written in PIXELS of the reference image
3a-schematic-side.png (u = px from left, v = px from top) and converted with P().
"""
import bpy, bmesh, math, os, sys
from mathutils import Vector, Matrix

# ----------------------------------------------------------------------------- args
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = os.path.dirname(os.path.abspath(__file__))
if "--out" in argv:
    OUT = argv[argv.index("--out") + 1]
DO_RENDER = "--render" in argv
DO_COMPARE = "--compare" in argv
SAMPLES = 96
if "--samples" in argv:
    SAMPLES = int(argv[argv.index("--samples") + 1])

# ----------------------------------------------------------------------------- scale
U_MUZZLE, U_BUTT = 55.0, 1298.0          # px extents in the side schematic
S = 0.95 / (U_BUTT - U_MUZZLE)           # metres per px  (overall length 0.95 m)
UC, VC = 870.0, 122.0                    # px of model origin (grip top / bore axis)


def P(u, v):
    return ((UC - u) * S, (VC - v) * S)


def X(u):
    return (UC - u) * S


def Z(v):
    return (VC - v) * S


# ----------------------------------------------------------------------------- scene
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
COL = bpy.data.collections.new("GoldStriker_UE5")
scene.collection.children.link(COL)


# ----------------------------------------------------------------------------- materials
def make_mat(name, base, metallic, rough, emit=None, strength=0.0):
    m = bpy.data.materials.new(name)
    try:
        m.use_nodes = True
    except Exception:
        pass
    nt = m.node_tree
    b = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
    if b is None:
        b = nt.nodes.new("ShaderNodeBsdfPrincipled")
        out = next((n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'), None) or nt.nodes.new("ShaderNodeOutputMaterial")
        nt.links.new(b.outputs[0], out.inputs[0])
    b.inputs["Base Color"].default_value = (*base, 1.0)
    b.inputs["Metallic"].default_value = metallic
    b.inputs["Roughness"].default_value = rough
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1.0)
        b.inputs["Emission Strength"].default_value = strength
    m.diffuse_color = (*base, 1.0)
    return m


M_BLACK = make_mat("MI_GoldStriker_Black", (0.02, 0.02, 0.022), 0.3, 0.5)
M_CARBON = make_mat("MI_GoldStriker_Carbon", (0.035, 0.035, 0.038), 0.2, 0.4)
M_GOLD = make_mat("MI_GoldStriker_Gold", (0.83, 0.62, 0.28), 1.0, 0.25)
M_NGOLD = make_mat("MI_GoldStriker_NeonGold", (0.6, 0.38, 0.08), 0.0, 0.3, (1.0, 0.7, 0.2), 1.6)
M_NPURP = make_mat("MI_GoldStriker_NeonPurple", (0.3, 0.05, 0.55), 0.0, 0.3, (0.7, 0.2, 1.0), 1.5)
M_SMOKE = make_mat("MI_GoldStriker_Smoke", (0.10, 0.10, 0.12), 0.0, 0.12)
_bs = next(n for n in M_SMOKE.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
_bs.inputs["Transmission Weight"].default_value = 1.0
_bs.inputs["IOR"].default_value = 1.2
M_SMOKE.diffuse_color = (0.1, 0.1, 0.12, 0.35)
MAT_ORDER = [M_BLACK, M_CARBON, M_GOLD, M_NGOLD, M_NPURP, M_SMOKE]

PARTS = []      # every finished object
CUTTERS = []


# ----------------------------------------------------------------------------- mesh helpers
def bevel_bm(bm, width, segs=1, angle_deg=25.0, profile=0.5):
    if width <= 0:
        return
    bm.normal_update()
    thr = math.radians(angle_deg)
    edges = [e for e in bm.edges if e.is_manifold and e.calc_face_angle(0.0) > thr]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, offset_type='OFFSET', segments=segs,
                        profile=profile, affect='EDGES', clamp_overlap=True,
                        miter_outer='ARC' if segs > 1 else 'SHARP')


def bm_to_obj(bm, name, mat, bevel=0.0, segs=1, bevel2=0.0, angle=25.0):
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bevel_bm(bm, bevel, segs, angle)
    if bevel2 > 0:
        bevel_bm(bm, bevel2, 1, 20.0)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    COL.objects.link(ob)
    PARTS.append(ob)
    ob["gs_mat"] = mat.name
    return ob


def signed_area(pts):
    a = 0.0
    for i in range(len(pts)):
        x1, y1 = pts[i]
        x2, y2 = pts[(i + 1) % len(pts)]
        a += x1 * y2 - x2 * y1
    return a * 0.5


def prism(name, poly, d0, d1, mat, mapping, bevel=0.0, segs=1, bevel2=0.0, angle=25.0):
    """Extrude a 2D polygon (metres) between depths d0..d1. mapping(a,b,d)->(x,y,z)."""
    pts = list(poly)
    if signed_area(pts) < 0:
        pts.reverse()
    bm = bmesh.new()
    lo = [bm.verts.new(mapping(a, b, d0)) for a, b in pts]
    hi = [bm.verts.new(mapping(a, b, d1)) for a, b in pts]
    bm.faces.new(lo[::-1])
    bm.faces.new(hi)
    n = len(pts)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    return bm_to_obj(bm, name, mat, bevel, segs, bevel2, angle)


MAP_XZ = lambda a, b, d: (a, d, b)          # side profile, extrude along Y
MAP_YZ = lambda a, b, d: (d, a, b)          # cross section, extrude along X


def side(name, pts_px, half, mat, bevel=0.0, segs=1, bevel2=0.0, y0=None, angle=25.0):
    """Side-profile prism from pixel outline, symmetric (-half..half) or (y0..half)."""
    poly = [P(u, v) for u, v in pts_px]
    a = -half if y0 is None else y0
    return prism(name, poly, a, half, mat, MAP_XZ, bevel, segs, bevel2, angle)


def plate(name, pts_px, y_in, y_out, mat, bevel=0.0004, both=True, segs=1):
    """Thin plate on the +Y side (and mirrored -Y) between y_in..y_out."""
    poly = [P(u, v) for u, v in pts_px]
    obs = [prism(name + "_L", poly, y_in, y_out, mat, MAP_XZ, bevel, segs)]
    if both:
        obs.append(prism(name + "_R", poly, -y_out, -y_in, mat, MAP_XZ, bevel, segs))
    return obs


def offset_line(pts, width, closed=False):
    """Return left/right offset point lists for a 2D polyline (miter joins)."""
    n = len(pts)
    L, R = [], []
    hw = width * 0.5
    for i in range(n):
        p = Vector(pts[i])
        if closed:
            pp, pn = Vector(pts[i - 1]), Vector(pts[(i + 1) % n])
        else:
            pp = Vector(pts[i - 1]) if i > 0 else None
            pn = Vector(pts[i + 1]) if i < n - 1 else None
        dirs = []
        if pp is not None:
            dirs.append((p - pp).normalized())
        if pn is not None:
            dirs.append((pn - p).normalized())
        t = sum(dirs, Vector((0, 0)))
        if t.length < 1e-9:
            t = dirs[0]
        t.normalize()
        nrm = Vector((-t.y, t.x))
        # miter length
        d0 = dirs[0]
        cosh = max(0.35, abs(nrm.dot(Vector((-d0.y, d0.x)))))
        k = hw / cosh
        L.append(p + nrm * k)
        R.append(p - nrm * k)
    return L, R


def strip(name, pts, width, h0, h1, mat, mapping, closed=False, bevel=0.0):
    """Solid ribbon following a 2D polyline; mapping(a,b,h)->xyz."""
    L, R = offset_line(pts, width, closed)
    n = len(pts)
    bm = bmesh.new()
    Lb = [bm.verts.new(mapping(p.x, p.y, h0)) for p in L]
    Rb = [bm.verts.new(mapping(p.x, p.y, h0)) for p in R]
    Lt = [bm.verts.new(mapping(p.x, p.y, h1)) for p in L]
    Rt = [bm.verts.new(mapping(p.x, p.y, h1)) for p in R]
    segs = n if closed else n - 1
    for i in range(segs):
        j = (i + 1) % n
        bm.faces.new((Lt[i], Rt[i], Rt[j], Lt[j]))
        bm.faces.new((Lb[j], Rb[j], Rb[i], Lb[i]))
        bm.faces.new((Lb[i], Lt[i], Lt[j], Lb[j]))
        bm.faces.new((Rb[j], Rt[j], Rt[i], Rb[i]))
    if not closed:
        bm.faces.new((Lb[0], Rb[0], Rt[0], Lt[0]))
        bm.faces.new((Lt[-1], Rt[-1], Rb[-1], Lb[-1]))
    return bm_to_obj(bm, name, mat, bevel)


def line(name, pts_px, w_px, y_in, y_out, mat, closed=False, both=True, bevel=0.0):
    """Ribbon on the side panels (neon lines, levers). y_in..y_out on +Y and mirrored."""
    pts = [P(u, v) for u, v in pts_px]
    w = w_px * S
    obs = [strip(name + "_L", pts, w, y_in, y_out, mat, MAP_XZ, closed, bevel)]
    if both:
        obs.append(strip(name + "_R", pts, w, -y_in, -y_out, mat, MAP_XZ, closed, bevel))
    return obs


def bar(name, pts_px, w_px, half, mat, bevel=0.0, segs=1):
    """Thick ribbon through the whole width (struts, trigger guard, back strap)."""
    pts = [P(u, v) for u, v in pts_px]
    L, R = offset_line(pts, w_px * S)
    poly = [tuple(p) for p in L] + [tuple(p) for p in reversed(R)]
    return prism(name, poly, -half, half, mat, MAP_XZ, bevel, segs)


def lathe(name, prof, segs, mat, closed=False, zc=0.0, yc=0.0, bevel=0.0):
    """Surface of revolution around the X axis. prof: [(x, r)]; r==0 -> pole."""
    bm = bmesh.new()
    rings = []
    for x, r in prof:
        if r <= 1e-7:
            rings.append([bm.verts.new((x, yc, zc))])
        else:
            rings.append([bm.verts.new((x, yc + r * math.cos(2 * math.pi * k / segs),
                                         zc + r * math.sin(2 * math.pi * k / segs)))
                          for k in range(segs)])
    nr = len(rings) if closed else len(rings) - 1
    for i in range(nr):
        a, b = rings[i], rings[(i + 1) % len(rings)]
        if len(a) == 1 and len(b) == 1:
            continue
        for k in range(segs):
            k2 = (k + 1) % segs
            if len(a) == 1:
                bm.faces.new((a[0], b[k], b[k2]))
            elif len(b) == 1:
                bm.faces.new((a[k], b[0], a[k2]))
            else:
                bm.faces.new((a[k], b[k], b[k2], a[k2]))
    if not closed:
        if len(rings[0]) > 1:
            bm.faces.new(rings[0])
        if len(rings[-1]) > 1:
            bm.faces.new(rings[-1])
    return bm_to_obj(bm, name, mat, bevel)


def cyl_y(name, u, v, r, y0, y1, mat, segs=24, bevel=0.0004):
    """Cylinder with its axis along Y (screws, pins, knobs)."""
    cx, cz = P(u, v)
    poly = [(cx + r * math.cos(2 * math.pi * k / segs), cz + r * math.sin(2 * math.pi * k / segs)) for k in range(segs)]
    return prism(name, poly, y0, y1, mat, MAP_XZ, bevel)


def screw(name, u, v, r_px, y_face, mat=None, both=True):
    r = r_px * S
    obs = [cyl_y(name + "_L", u, v, r, y_face - 0.001, y_face + 0.0009, mat or M_GOLD, 20)]
    if both:
        obs.append(cyl_y(name + "_R", u, v, r, -y_face - 0.0009, -y_face + 0.001, mat or M_GOLD, 20))
    return obs


def cutter_box(name, poly_px, y0, y1):
    poly = [P(u, v) for u, v in poly_px]
    ob = prism(name, poly, y0, y1, M_BLACK, MAP_XZ)
    PARTS.remove(ob)
    CUTTERS.append(ob)
    return ob


def stadium(u0, u1, vc, h, n=8):
    """Rounded slot outline in px."""
    r = h / 2
    pts = []
    for k in range(n + 1):
        a = math.pi / 2 + math.pi * k / n
        pts.append((u0 + r + r * math.cos(a), vc - r * math.sin(a)))
    for k in range(n + 1):
        a = -math.pi / 2 + math.pi * k / n
        pts.append((u1 - r + r * math.cos(a), vc - r * math.sin(a)))
    return pts


def boolean(target, cutters, op='DIFFERENCE'):
    for c in cutters:
        md = target.modifiers.new("B_" + c.name, 'BOOLEAN')
        md.operation = op
        md.solver = 'EXACT'
        md.object = c
        c.hide_render = True
        c.hide_viewport = True
    dg = bpy.context.evaluated_depsgraph_get()
    ev = target.evaluated_get(dg)
    me = bpy.data.meshes.new_from_object(ev)
    old = target.data
    target.modifiers.clear()
    target.data = me
    bpy.data.meshes.remove(old)
    for c in cutters:
        if c in CUTTERS:
            CUTTERS.remove(c)
        bpy.data.objects.remove(c, do_unlink=True)
    return target


def resample(pts, step):
    out = [Vector(pts[0])]
    for i in range(1, len(pts)):
        a, b = Vector(pts[i - 1]), Vector(pts[i])
        n = max(1, int((b - a).length / step))
        for k in range(1, n + 1):
            out.append(a.lerp(b, k / n))
    return out


# ============================================================================= BUILD
W_UP = 0.026        # upper receiver / handguard half width
W_LO = 0.022        # lower receiver half width
L1, L2, L3, L4 = W_UP + 0.0016, W_UP + 0.0023, W_UP + 0.0030, W_UP + 0.0037   # layer heights

z_top = Z(63)
# ---------------------------------------------------------------- SUPPRESSOR (lathe)
SR = 0.0218
x_m, x_r = X(55), X(322)
SEG = 48
sup = lathe("SM_Suppressor_Sleeve", [
    (x_m - 0.012, 0.0), (x_m - 0.012, 0.0052), (x_m, 0.0052), (x_m, 0.0150),
    (x_m - 0.0006, 0.0172), (x_m - 0.0030, 0.0196), (x_m - 0.0040, SR),
    (x_r + 0.0015, SR), (x_r, SR - 0.0015), (x_r, 0.0)], SEG, M_CARBON)
# front face ring + muzzle crown
lathe("SM_Suppressor_Crown", [(x_m + 0.0006, 0.0150), (x_m + 0.0006, 0.0162), (x_m - 0.001, 0.0185),
                              (x_m - 0.002, 0.0185), (x_m - 0.002, 0.0150)], SEG, M_GOLD, closed=True)
# gold bands
for nm, xc, wd in (("Front", X(74), 0.0022), ("Mid", X(266), 0.0018), ("Inlay", X(212), 0.0012)):
    lathe("SM_Suppressor_Band" + nm, [(xc + wd, SR - 0.0005), (xc + wd, SR + 0.0003), (xc + wd - 0.0003, SR + 0.0007),
                                       (xc - wd + 0.0003, SR + 0.0007), (xc - wd, SR + 0.0003), (xc - wd, SR - 0.0005)],
          SEG, M_GOLD, closed=True)
# slotted gold cuff
x0c, x1c = X(282), X(318)
cuff = lathe("SM_Suppressor_Cuff", [(x0c, 0.0205), (x0c, 0.0226), (x0c - 0.0012, 0.0234), (x1c + 0.0012, 0.0234),
                                    (x1c, 0.0226), (x1c, 0.0205)], SEG, M_GOLD, closed=True)
slots = []
NS = 12
for k in range(NS):
    th = 2 * math.pi * k / NS
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for vt in bm.verts:
        vt.co = Vector((vt.co.x * 0.0175, vt.co.y * 0.0042, vt.co.z * 0.012))
    rot = Matrix.Rotation(th, 4, 'X') @ Matrix.Translation((0, 0, 0.0232)) @ Matrix.Rotation(math.radians(28), 4, 'Z')
    bmesh.ops.transform(bm, matrix=Matrix.Translation(((x0c + x1c) / 2, 0, 0)) @ rot, verts=bm.verts)
    me = bpy.data.meshes.new("cut")
    bm.to_mesh(me)
    bm.free()
    c = bpy.data.objects.new("cut_slot%d" % k, me)
    COL.objects.link(c)
    slots.append(c)
boolean(cuff, slots)
# dark inner sleeve under the cuff slots
lathe("SM_Suppressor_CuffCore", [(x0c + 0.0005, 0.0), (x0c + 0.0005, 0.0206), (x1c - 0.0005, 0.0206), (x1c - 0.0005, 0.0)],
      SEG, M_BLACK)
# rear mount collar
lathe("SM_Suppressor_Mount", [(X(320), 0.0), (X(320), 0.0150), (X(324), 0.0150), (X(326), 0.0135), (X(341), 0.0135),
                              (X(341), 0.0)], 32, M_BLACK)
lathe("SM_Suppressor_MountRing", [(X(328), 0.0130), (X(328), 0.0142), (X(331), 0.0142), (X(331), 0.0130)], 32, M_GOLD,
      closed=True)

# wrapped inlays: nested diamonds + chevron rings (unrolled x/s space -> cylinder)
C = 2 * math.pi * SR
NP = 4
PER = C / NP


def wrap_map(a, s, h):
    th = s / SR
    r = SR + h
    return (a, r * math.cos(th), r * math.sin(th))


def inlay(name, pts, closed, mat=M_GOLD, w=0.0017, ring=False):
    """ring=True: polyline wraps once around the circumference (closes at s + C)."""
    first = (pts[0][0], pts[0][1] + C) if ring else pts[0]
    pts2 = list(pts) + ([first] if closed else [])
    rs = resample(pts2, 0.0016)
    if closed:
        rs = rs[:-1]
    return strip(name, [tuple(p) for p in rs], w, -0.0004, 0.00065, mat, wrap_map, closed)


xd = X(104)
for k in range(NP):
    s0 = k * PER
    for i, (hx, hs) in enumerate(((0.0235, 0.0165), (0.0150, 0.0105), (0.0068, 0.0047))):
        inlay("SM_Inlay_Diamond%d_%d" % (k, i), [(xd + hx, s0), (xd, s0 + hs), (xd - hx, s0), (xd, s0 - hs)], True)
# two phase-shifted helical rings -> one big crossing "X" per side, plus nested inner X
for j, (xa, xb, w) in enumerate(((X(140), X(214), 0.0017), (X(214), X(140), 0.0017),
                                 (X(160), X(196), 0.0013), (X(196), X(160), 0.0013))):
    inlay("SM_Inlay_Cross%d" % j, [(xa, C / 4), (xb, 3 * C / 4)], True, w=w, ring=True)

# ---------------------------------------------------------------- UPPER: HANDGUARD + RECEIVER
hg = side("SM_Handguard", [(339, 80), (351, 63), (632, 63), (632, 170), (352, 170), (341, 160)], W_UP, M_BLACK,
          0.0035, 1, 0.0007)
rc = side("SM_Receiver_Upper", [(625, 63), (878, 63), (988, 91), (993, 100), (993, 149), (625, 149)], W_UP, M_BLACK,
          0.0035, 1, 0.0007)
# lower handguard carbon section with M-LOK slots
hgl = side("SM_Handguard_Lower", [(376, 127), (582, 127), (588, 135), (588, 165), (580, 168), (382, 168), (376, 160)],
           W_UP + 0.0016, M_CARBON, 0.0018, 1)
cuts = []
for i in range(5):
    u0 = 392 + i * 38
    cuts.append(cutter_box("cut_mlok%d" % i, stadium(u0, u0 + 26, 148, 8), -0.05, 0.05))
boolean(hgl, cuts)
# bottom teeth on lower handguard
for i in range(16):
    u0 = 388 + i * 12
    side("SM_HG_Tooth%02d" % i, [(u0, 166), (u0 + 7, 166), (u0 + 6, 171), (u0 + 1, 171)], 0.016, M_BLACK, 0.0005)

# gold armour (front handguard) and black insets
plate("SM_Armour_HG_Gold", [(341, 77), (353, 66), (632, 66), (632, 98), (556, 98), (546, 110), (374, 110), (360, 124),
                            (344, 128)], W_UP - 0.0005, L1, M_GOLD)
plate("SM_Armour_HG_Inset", [(350, 82), (358, 74), (624, 74), (624, 91), (552, 91), (542, 103), (371, 103), (357, 116),
                             (350, 118)], L1 - 0.0003, L2, M_BLACK)
plate("SM_Armour_HG_Gold2", [(342, 136), (360, 118), (380, 114), (560, 114), (575, 104), (632, 104), (632, 118),
                             (584, 118), (572, 127), (378, 127), (358, 146), (358, 166), (346, 166)], W_UP - 0.0005, L1,
      M_GOLD)
plate("SM_HG_Vent1", [(356, 80), (385, 80), (387, 88), (358, 88)], L2 - 0.0003, L3, M_CARBON)
plate("SM_HG_Vent2", [(393, 78), (420, 78), (420, 86), (395, 86)], L2 - 0.0003, L3, M_CARBON)
plate("SM_HG_ChargeTrack", [(430, 79), (600, 79), (600, 84), (430, 84)], L2 - 0.0003, L2 + 0.0004, M_CARBON)
line("SM_Neon_HG_Purple", [(470, 109), (520, 109)], 2.5, L1 - 0.0003, L1 + 0.0005, M_NPURP)
line("SM_Neon_HG_Gold", [(560, 101), (575, 92), (624, 92)], 2.0, L2 - 0.0003, L2 + 0.0005, M_NGOLD)
line("SM_Neon_HG_Gold3", [(358, 77), (620, 77)], 1.6, L2 - 0.0003, L2 + 0.0005, M_NGOLD)
line("SM_Neon_HG_Purple2", [(380, 100), (450, 100), (458, 95), (530, 95)], 1.8, L2 - 0.0003, L2 + 0.0005, M_NPURP)
MAP_XY = lambda a, b, d: (a, b, d)
for sg in (1, -1):
    for nm, (ua, ub) in (("HG", (356, 628)), ("RC", (630, 872))):
        prism("SM_TopTrim_%s_%s" % (nm, "L" if sg > 0 else "R"),
              [(X(ua), sg * 0.0150), (X(ub), sg * 0.0150), (X(ub), sg * 0.0205), (X(ua), sg * 0.0205)],
              z_top - 0.0005, z_top + 0.0009, M_GOLD, MAP_XY, 0.0003)
for u in (376, 587):
    screw("SM_HG_Screw%d" % u, u, 121, 4.5, L1, M_BLACK)

# gold charging handle (+Y side only, protruding)
side("SM_ChargingHandle", [(424, 77), (429, 73), (474, 73), (477, 81), (474, 89), (430, 90), (424, 85)], 0.036,
     M_GOLD, 0.0012, 2, y0=L2 - 0.001)
side("SM_ChargingHandle_Grip", [(431, 74), (446, 74), (446, 89), (431, 89)], 0.0385, M_GOLD, 0.0008, 1, y0=0.034)

# receiver armour
plate("SM_Armour_RC_Gold", [(626, 98), (648, 84), (870, 70), (880, 68), (975, 95), (985, 105), (985, 142), (900, 142),
                            (885, 128), (660, 128), (640, 140), (626, 140)], W_UP - 0.0005, L1, M_GOLD)
plate("SM_Armour_RC_Inset", [(636, 100), (652, 90), (872, 77), (968, 102), (976, 110), (976, 134), (904, 134),
                             (890, 120), (656, 120), (642, 132), (636, 132)], L1 - 0.0003, L2, M_BLACK)
plate("SM_Armour_RC_Carbon", [(780, 96), (900, 92), (960, 108), (960, 116), (790, 116)], L2 - 0.0003, L2 + 0.0004,
      M_CARBON)
for k in range(3):
    a = 872 + k * 22
    line("SM_RC_Lattice%d" % k, [(a, 112), (a + 11, 92), (a + 22, 112)], 2.6, L2, L2 + 0.0009, M_GOLD, bevel=0.0003)
# name plate (text optional - skipped)
plate("SM_NamePlate_Gold", [(645, 106), (752, 106), (759, 117), (752, 127), (645, 127)], L2 - 0.0003, L3, M_GOLD)
plate("SM_NamePlate_Black", [(650, 110), (748, 110), (753, 117), (748, 123), (650, 123)], L3 - 0.0003, L4, M_BLACK)
# neon lines on receiver
line("SM_Neon_RC_Gold", [(640, 104), (655, 94), (770, 92), (782, 84), (872, 80)], 2.6, L2 - 0.0003, L2 + 0.0006,
     M_NGOLD)
line("SM_Neon_RC_Gold2", [(626, 141), (660, 129), (885, 129), (900, 141), (984, 141)], 1.6, L1 - 0.0003, L1 + 0.0004,
     M_NGOLD)
line("SM_Neon_RC_Purple", [(762, 112), (800, 112), (812, 103), (895, 99), (930, 104)], 2.6, L2 - 0.0003, L2 + 0.0006,
     M_NPURP)
line("SM_Neon_RC_Purple2", [(905, 133), (975, 133)], 2.0, L2 - 0.0003, L2 + 0.0006, M_NPURP)
for i in range(3):
    b = 900 + i * 22
    line("SM_Neon_Chevron%d" % i, [(b - 4, 129), (b + 12, 109), (b + 21, 109), (b + 5, 129)], 2.0, L2 - 0.0003,
         L2 + 0.0006, M_NPURP if i < 2 else M_NGOLD, closed=True)
for (u, v) in ((910, 140), (978, 138), (652, 136)):
    screw("SM_RC_Screw%d" % u, u, v, 3.5, L1, M_BLACK)
# rear receiver end cap / castle nut
lathe("SM_Receiver_EndCap", [(X(986), 0.0), (X(986), 0.0175), (X(990), 0.0205), (X(1003), 0.0205), (X(1004), 0.0185),
                             (X(1004), 0.0)], 40, M_GOLD, zc=Z(118))
lathe("SM_BufferTube", [(X(1000), 0.0), (X(1000), 0.0148), (X(1030), 0.0148), (X(1030), 0.0)], 40, M_BLACK, zc=Z(117))

# ---------------------------------------------------------------- TOP RAIL
z_body = Z(63)
z1 = Z(57.5)
z2 = Z(52.5)
side_rail = [(-0.0080, z_body - 0.001), (0.0080, z_body - 0.001), (0.0106, z_body + 0.0015), (0.0106, z1 - 0.0012),
             (0.0088, z1), (-0.0088, z1), (-0.0106, z1 - 0.0012), (-0.0106, z_body + 0.0015)]
prism("SM_Rail_Base", side_rail, X(900), X(346), M_BLACK, MAP_YZ, 0.0005)
lug = [(-0.0106, z1 - 0.0004), (0.0106, z1 - 0.0004), (0.0106, z1 + 0.0022), (0.0090, z2), (-0.0090, z2),
       (-0.0106, z1 + 0.0022)]
u = 396.0
i = 0
pitch = 0.010 / S
while u < 895:
    if not (690 < u < 790 or 838 < u < 900):
        x0 = X(u)
        prism("SM_Rail_Lug%02d" % i, lug, x0 - 0.0052, x0, M_BLACK, MAP_YZ, 0.0004)
        i += 1
    u += pitch
# front sight block / rear sight
side("SM_FrontBlock", [(350, 63), (352, 49), (358, 45), (384, 46), (390, 52), (392, 63)], 0.012, M_BLACK, 0.0012, 1)
side("SM_FrontBlock_Gold", [(356, 49), (382, 50), (382, 53), (356, 53)], 0.0125, M_GOLD, 0.0004)
side("SM_RearSight", [(845, 60), (848, 49), (866, 47), (872, 42), (888, 42), (895, 50), (895, 60)], 0.012, M_BLACK,
     0.0012, 1)
cyl_y("SM_RearSight_Knob", 877, 52, 4.5 * S, -0.0155, 0.0155, M_BLACK, 20)
cyl_y("SM_RearSight_KnobCap", 877, 52, 2.6 * S, 0.0154, 0.0165, M_GOLD, 16)

# ---------------------------------------------------------------- OPTIC (red-dot)
# The body behind the hood stays below the window (v>=45), so aiming down sights sees through it.
side("SM_Optic_Base", [(694, 60), (698, 52), (782, 52), (786, 60)], 0.0128, M_BLACK, 0.0008, 1)
side("SM_Optic_Body", [(702, 52), (706, 47), (720, 45), (772, 45), (778, 48), (778, 52)], 0.0165, M_BLACK, 0.0014, 1,
     0.0004)
hood = side("SM_Optic_Hood", [(670, 52), (670, 22), (675, 9), (688, 4), (702, 7), (708, 22), (708, 52)], 0.0175,
            M_BLACK, 0.0014, 1, 0.0004)
win = cutter_box("cut_optic_win", [(660, 14), (720, 14), (720, 44), (660, 44)], -0.0128, 0.0128)
boolean(hood, [win])
# Open window (no solid lens, so aiming looks through it) with a glowing reticle dot at the
# window centre on the bore line: u=689, v=29. ZSViewWeapon aims through this point.
_bm = bmesh.new()
bmesh.ops.create_uvsphere(_bm, u_segments=12, v_segments=8, radius=0.0007)
bmesh.ops.translate(_bm, verts=_bm.verts, vec=Vector((X(689), 0.0, Z(29))))
bm_to_obj(_bm, "SM_Optic_Dot", M_NPURP)
# Thin lens rim inside the hood (frames the window, leaves the centre clear).
_rim = side("SM_Optic_LensRim", [(686, 13), (692, 13), (692, 45), (686, 45)], 0.0132, M_NPURP)
boolean(_rim, [cutter_box("cut_optic_rim", [(680, 16), (700, 16), (700, 42), (680, 42)], -0.0115, 0.0115)])
side("SM_Optic_Emblem", [(676, 14), (697, 19), (676, 26), (681, 19)], 0.0185, M_GOLD, y0=0.0165)
side("SM_Optic_TrimGold", [(710, 47.6), (772, 47.2), (775, 49.4), (710, 49.8)], 0.0172, M_GOLD, 0.0003)
cyl_y("SM_Optic_Knob", 740, 47, 5.5 * S, -0.0205, 0.0205, M_BLACK, 24)
cyl_y("SM_Optic_KnobGold", 740, 47, 3.0 * S, 0.0200, 0.0213, M_GOLD, 16)
cyl_y("SM_Optic_Clamp", 760, 57, 3.5 * S, -0.0165, 0.0165, M_GOLD, 16)

# ---------------------------------------------------------------- LOWER RECEIVER
lo = side("SM_Receiver_Lower", [(618, 147), (990, 147), (990, 166), (935, 172), (870, 186), (752, 190), (752, 182),
                                (640, 172), (626, 166), (618, 158)], W_LO, M_BLACK, 0.0025, 1, 0.0006)
side("SM_Magwell", [(632, 160), (754, 176), (754, 236), (744, 238), (640, 226), (634, 222)], 0.0235, M_BLACK, 0.003,
     1, 0.0006)
side("SM_Magwell_Lip", [(636, 214), (756, 226), (756, 238), (744, 241), (636, 229)], 0.0250, M_GOLD, 0.0012, 1)
bar("SM_TriggerGuard", [(752, 196), (752, 236), (764, 241), (846, 237), (860, 224), (864, 198)], 7, 0.0085, M_BLACK,
    0.0016, 2)
bar("SM_Trigger", [(814, 186), (819, 199), (820, 213), (816, 225), (809, 232)], 5, 0.0038, M_GOLD, 0.001, 2)
# levers & pins (gold)
line("SM_BoltCatch", [(763, 128), (763, 162)], 12, W_LO, W_UP + 0.003, M_GOLD, both=False, bevel=0.0007)
for k in range(4):
    line("SM_BoltCatch_Rib%d" % k, [(758, 134 + k * 7), (768, 134 + k * 7)], 2.2, W_UP + 0.0028, W_UP + 0.0040,
         M_BLACK, both=False)
line("SM_MagRelease", [(712, 173), (764, 173)], 8, W_LO - 0.0005, W_LO + 0.003, M_GOLD, bevel=0.0008)
line("SM_Lever", [(785, 165), (818, 178)], 4, W_LO - 0.0005, W_LO + 0.0025, M_GOLD, bevel=0.0005)
line("SM_Selector", [(852, 168), (892, 168)], 6, W_LO - 0.0005, W_LO + 0.0025, M_GOLD, bevel=0.0006)
cyl_y("SM_Selector_Hub", 866, 168, 6 * S, W_LO - 0.0005, W_LO + 0.0035, M_GOLD, 24)
cyl_y("SM_Selector_HubR", 866, 168, 6 * S, -W_LO - 0.0035, -W_LO + 0.0005, M_GOLD, 24)
for (u, v) in ((785, 165), (920, 160), (700, 158), (643, 166)):
    screw("SM_LO_Pin%d" % u, u, v, 3.2, W_LO, M_GOLD if u == 785 else M_BLACK)

# ---------------------------------------------------------------- PISTOL GRIP
side("SM_Grip", [(853, 178), (930, 174), (942, 200), (974, 310), (970, 320), (902, 344), (892, 338), (884, 310),
                 (866, 262), (855, 228), (850, 205)], 0.0158, M_CARBON, 0.0048, 3)
bar("SM_Grip_BackStrap", [(930, 175), (943, 202), (975, 312)], 9, 0.0166, M_GOLD, 0.0022, 2)
side("SM_Grip_BaseGold", [(892, 330), (962, 305), (977, 311), (973, 323), (904, 347), (893, 341)], 0.0166, M_GOLD,
     0.002, 2)
line("SM_Grip_SideGold", [(910, 236), (922, 266), (931, 300), (912, 322)], 3, 0.0150, 0.0172, M_GOLD, bevel=0.0004)
plate("SM_Grip_Panel", [(866, 236), (906, 236), (926, 298), (902, 318), (888, 312)], 0.0150, 0.0166, M_BLACK, 0.0006)

# ---------------------------------------------------------------- MAGAZINE
MAG = [(644, 214), (748, 228), (742, 280), (733, 330), (726, 372), (620, 352), (626, 310), (634, 265)]
# smoked see-through side panels, carbon spines front and back, live rounds visible inside
plate("SM_Mag_Glass", MAG, 0.0102, 0.0125, M_SMOKE, 0.0012, segs=2)
side("SM_Mag_SpineFront", [(644, 214), (658, 216), (647, 268), (639, 312), (633, 355), (620, 352), (626, 310),
                           (634, 265)], 0.0128, M_CARBON, 0.0018, 2)
side("SM_Mag_SpineRear", [(734, 226), (748, 228), (742, 280), (733, 330), (726, 372), (713, 369), (720, 330),
                          (728, 280)], 0.0128, M_CARBON, 0.0018, 2)
for k in range(8):
    v = 238 + k * 14
    du = -(v - 214) * 0.17                         # follow the mag rake
    xf, xr = X(652 + du), X(716 + du)              # front (bullet tip) / rear (case head)
    L_ = xf - xr
    yc = 0.0050 if k % 2 == 0 else 0.0044
    r = 0.0047
    prof = [(xr, 0.0), (xr, r * 0.92), (xr + 0.0012, r * 0.92), (xr + 0.0016, r), (xr + L_ * 0.62, r),
            (xr + L_ * 0.70, r * 0.62), (xr + L_ * 0.74, r * 0.55)]
    lathe("SM_Mag_Case%d" % k, prof + [(xr + L_ * 0.74, 0.0)], 10, M_GOLD, zc=Z(v), yc=yc)
    lathe("SM_Mag_Tip%d" % k, [(xr + L_ * 0.74, 0.0), (xr + L_ * 0.74, r * 0.55), (xr + L_ * 0.86, r * 0.48),
                               (xf - 0.0012, r * 0.18), (xf, 0.0)], 10, M_NGOLD, zc=Z(v), yc=yc)
    lathe("SM_Mag_CaseR%d" % k, prof + [(xr + L_ * 0.74, 0.0)], 10, M_GOLD, zc=Z(v), yc=-yc)
    lathe("SM_Mag_TipR%d" % k, [(xr + L_ * 0.74, 0.0), (xr + L_ * 0.74, r * 0.55), (xr + L_ * 0.86, r * 0.48),
                                (xf - 0.0012, r * 0.18), (xf, 0.0)], 10, M_NGOLD, zc=Z(v), yc=-yc)
side("SM_Mag_BasePlate", [(618, 346), (728, 368), (726, 384), (720, 389), (616, 368), (613, 356)], 0.0145, M_GOLD,
     0.002, 2)
line("SM_Mag_NeonStrip", [(716, 248), (706, 332)], 6.5, 0.0118, 0.0132, M_NPURP)
for k in range(4):
    v = 340 + k * 6
    line("SM_Mag_Rib%d" % k, [(630 - (v - 300) * 0.12, v), (726 - (v - 300) * 0.12 - 6, v + 18)], 2.0, 0.0118,
         0.0133, M_BLACK)
line("SM_Mag_FeedRound", [(652, 222), (738, 232)], 6, -0.006, 0.006, M_GOLD, both=False, bevel=0.002)


# ---------------------------------------------------------------- CIRCUIT TRACES (blueprint)
def trace(name, pts, w, face, mat, dots=True):
    line(name, pts, w, face - 0.0003, face + 0.0006, mat)
    if dots:
        for i, (u, v) in enumerate((pts[0], pts[-1])):
            for sg in (1, -1):
                y0, y1 = (face - 0.0003, face + 0.0009) if sg > 0 else (-face - 0.0009, -face + 0.0003)
                cyl_y("%s_Dot%d%s" % (name, i, "L" if sg > 0 else "R"), u, v, w * 1.5 * S, y0, y1, mat, 16, 0.0002)


trace("SM_Trace_HG1", [(362, 96), (372, 86), (414, 86)], 1.6, L2, M_NGOLD)
trace("SM_Trace_HG2", [(540, 101), (552, 89), (590, 89), (600, 84)], 1.6, L2, M_NPURP)
trace("SM_Trace_RC1", [(660, 116), (700, 103), (742, 103)], 1.6, L2, M_NPURP)
trace("SM_Trace_RC2", [(786, 88), (840, 86), (852, 92)], 1.6, L2, M_NGOLD)
trace("SM_Trace_LO1", [(770, 152), (836, 152), (846, 159), (902, 159), (912, 152), (970, 152)], 1.8, W_LO, M_NGOLD)
trace("SM_Trace_LO2", [(926, 164), (960, 164), (972, 156)], 1.6, W_LO, M_NPURP)
trace("SM_Trace_MW", [(648, 186), (690, 192), (700, 200), (738, 204)], 1.8, 0.0235, M_NPURP)

# ---------------------------------------------------------------- ZERO STRIKE text on the name plate
def text_mesh(name, body, u0, u1, vc, h_px, face, sign):
    cu = bpy.data.curves.new(name, 'FONT')
    cu.body = body
    cu.extrude = 0.00025
    cu.resolution_u = 2
    cu.bevel_depth = 0.0
    cu.align_x, cu.align_y = 'CENTER', 'CENTER'
    try:
        cu.font = bpy.data.fonts.load("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf")
    except Exception:
        pass
    ob = bpy.data.objects.new(name, cu)
    COL.objects.link(ob)
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
    bpy.data.objects.remove(ob, do_unlink=True)
    xs = [v.co.x for v in me.vertices]
    ys = [v.co.y for v in me.vertices]
    w, h = max(xs) - min(xs), max(ys) - min(ys)
    sc = min((u1 - u0) * S / w, h_px * S / h)
    cx, cz = P((u0 + u1) / 2, vc)
    for v in me.vertices:
        x, y, z = v.co.x * sc, v.co.y * sc, v.co.z
        v.co = (cx - sign * x, sign * (face + 0.00025 + z), cz + y)
    me.materials.append(M_NGOLD)
    o = bpy.data.objects.new(name, me)
    COL.objects.link(o)
    PARTS.append(o)
    o["gs_mat"] = M_NGOLD.name
    return o


text_mesh("SM_Text_ZeroStrike_L", "ZERO STRIKE", 656, 744, 116.5, 8.0, L4, 1)
text_mesh("SM_Text_ZeroStrike_R", "ZERO STRIKE", 656, 744, 116.5, 8.0, L4, -1)

# ---------------------------------------------------------------- STOCK
stock = side("SM_Stock_Body", [(1024, 96), (1036, 88), (1262, 88), (1268, 94), (1268, 162), (1030, 162), (1024, 155)],
             0.0200, M_BLACK, 0.0025, 1, 0.0005)
sp = side("SM_Stock_GoldPlates", [(1024, 104), (1040, 94), (1240, 94), (1266, 98), (1266, 160), (1032, 160),
                                  (1024, 150)], 0.0224, M_GOLD, 0.0012, 1)
slot_polys = [stadium(1060, 1100, 129, 9), stadium(1112, 1188, 129, 9), stadium(1196, 1240, 129, 9)]
boolean(sp, [cutter_box("cut_ss%d" % i, p, -0.05, 0.05) for i, p in enumerate(slot_polys)])
boolean(stock, [cutter_box("cut_sb%d" % i, p, -0.05, 0.05) for i, p in enumerate(slot_polys)])
# inner dark slot walls (so the slot reads as a recess, not a see-through)
side("SM_Stock_SlotCore", [(1058, 120), (1242, 120), (1242, 138), (1058, 138)], 0.006, M_CARBON)
side("SM_Stock_CheekPad", [(1040, 88), (1046, 84), (1232, 84), (1227, 107), (1066, 120)], 0.0236, M_CARBON, 0.0035,
     2)
side("SM_Stock_FrontBlock", [(1024, 148), (1062, 148), (1058, 176), (1026, 178)], 0.0175, M_BLACK, 0.002, 1)
frame = side("SM_Stock_Frame", [(1026, 150), (1266, 150), (1266, 270), (1240, 271), (1026, 171)], 0.0115, M_GOLD,
             0.0025, 2)
holes = [cutter_box("cut_h1", [(1048, 172), (1080, 160), (1236, 249), (1231, 257)], -0.05, 0.05),
         cutter_box("cut_h2", [(1100, 166), (1252, 166), (1252, 240)], -0.05, 0.05),
         cutter_box("cut_h3", stadium(1250, 1262, 205, 9), -0.05, 0.05)]
boolean(frame, holes)
line("SM_Stock_Lever", [(1102, 151), (1150, 156), (1196, 167)], 6, 0.0110, 0.0145, M_GOLD, bevel=0.0008)
for (u, v) in ((1040, 158), (1255, 160), (1144, 156)):
    screw("SM_Stock_Screw%d" % u, u, v, 4.0, 0.0115, M_BLACK)
side("SM_Stock_ButtPlate", [(1262, 86), (1277, 86), (1277, 273), (1262, 273)], 0.0236, M_GOLD, 0.0015, 1)
side("SM_Stock_ButtPad", [(1274, 90), (1290, 88), (1298, 97), (1298, 262), (1290, 272), (1274, 270)], 0.0245,
     M_CARBON, 0.004, 3)
for k in range(9):
    v = 108 + k * 18
    side("SM_ButtPad_Rib%d" % k, [(1296, v), (1300, v + 2), (1300, v + 8), (1296, v + 10)], 0.021, M_CARBON, 0.0006)

# ============================================================================= FINALISE
for c in list(CUTTERS):
    bpy.data.objects.remove(c, do_unlink=True)

# force exactly one material per part (booleans may add/clear slots)
for ob in PARTS:
    m = bpy.data.materials[ob["gs_mat"]]
    ob.data.materials.clear()
    ob.data.materials.append(m)
    ob.data.polygons.foreach_set("material_index", [0] * len(ob.data.polygons))

# join everything
for ob in COL.objects:
    ob.select_set(ob in PARTS)
bpy.context.view_layer.objects.active = PARTS[0]
with bpy.context.temp_override(active_object=PARTS[0], selected_editable_objects=PARTS, object=PARTS[0]):
    bpy.ops.object.join()
gun = bpy.context.view_layer.objects.active
gun.name = "SM_GoldStriker"
gun.data.name = "SM_GoldStriker"

# canonical material slot order
me = gun.data
old = [m for m in me.materials]
idx_map = {i: MAT_ORDER.index(m) for i, m in enumerate(old)}
remap = [idx_map[p.material_index] for p in me.polygons]
me.materials.clear()
for m in MAT_ORDER:
    me.materials.append(m)
me.polygons.foreach_set("material_index", remap)

# cleanup + sharp edges by angle + smooth shading
bm = bmesh.new()
bm.from_mesh(me)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-6)
bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-7)
bm.normal_update()
for f in bm.faces:
    f.smooth = True
thr = math.radians(32)
for e in bm.edges:
    e.smooth = not (not e.is_manifold or e.calc_face_angle(0.0) > thr)
bm.to_mesh(me)
bm.free()
me.update()

# UVs: Smart UV Project (uniform texel density, non-overlapping) with box-projection fallback
uv_ok = False
try:
    bpy.context.view_layer.objects.active = gun
    gun.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.002, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode='OBJECT')
    uv_ok = len(me.uv_layers) > 0
except Exception as ex:
    print("smart_project failed:", ex)
    try:
        bpy.ops.object.mode_set(mode='OBJECT')
    except Exception:
        pass
if not uv_ok:
    uvl = me.uv_layers.new(name="UVMap")
    for p in me.polygons:
        n = p.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for li in p.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if ax == 0:
                uv = (co.y + 0.5, co.z + 0.5)
            elif ax == 1:
                uv = (co.x + 0.35, co.z + 0.5)
            else:
                uv = (co.x + 0.35, co.y + 0.5)
            uvl.data[li].uv = uv
me.uv_layers[0].name = "UVMap"

me.calc_loop_triangles()
TRIS = len(me.loop_triangles)
bb = [gun.matrix_world @ Vector(c) for c in gun.bound_box]
size = [max(v[i] for v in bb) - min(v[i] for v in bb) for i in range(3)]
print("GOLDSTRIKER tris=%d size=%.4f x %.4f x %.4f uv_smart=%s" % (TRIS, size[0], size[1], size[2], uv_ok))

# ----------------------------------------------------------------------------- export
os.makedirs(OUT, exist_ok=True)
bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "SM_GoldStriker.glb"), export_format='GLB',
                          use_selection=False, export_apply=True, export_materials='EXPORT')


# ----------------------------------------------------------------------------- render setup
def setup_render():
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = 'OPENIMAGEDENOISE'
    except Exception:
        pass
    sc.render.resolution_x, sc.render.resolution_y = 1600, 900
    sc.render.resolution_percentage = 100
    sc.view_settings.view_transform = 'Standard'
    sc.view_settings.look = 'None'
    w = bpy.data.worlds.new("Studio")
    sc.world = w
    try:
        w.use_nodes = True
    except Exception:
        pass
    bg = next(n for n in w.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (0.03, 0.031, 0.036, 1)
    bg.inputs[1].default_value = 1.0

    def area(name, loc, target, power, size, color=(1, 1, 1)):
        ld = bpy.data.lights.new(name, 'AREA')
        ld.energy = power
        ld.size = size
        ld.color = color
        lo = bpy.data.objects.new(name, ld)
        sc.collection.objects.link(lo)
        lo.location = loc
        d = Vector(target) - Vector(loc)
        lo.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        return lo
    tgt = (0.12, 0, -0.04)
    area("Key", (0.3, 1.2, 0.9), tgt, 45, 0.9, (1.0, 0.95, 0.88))
    area("Fill", (-0.9, 0.9, 0.2), tgt, 14, 1.2, (0.8, 0.85, 1.0))
    area("Rim", (0.2, -1.0, 0.8), tgt, 40, 0.8, (0.85, 0.8, 1.0))
    area("Top", (0.1, 0.1, 1.3), tgt, 14, 1.5)


def camera(name, loc, target, ortho=None, lens=50):
    cd = bpy.data.cameras.new(name)
    if ortho:
        cd.type = 'ORTHO'
        cd.ortho_scale = ortho
    else:
        cd.lens = lens
    cd.clip_end = 50
    co = bpy.data.objects.new(name, cd)
    bpy.context.scene.collection.objects.link(co)
    co.location = loc
    d = Vector(target) - Vector(loc)
    co.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    return co


def render(cam, path):
    bpy.context.scene.camera = cam
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


if DO_RENDER or DO_COMPARE:
    setup_render()
    cxs, czs = X(677.5), Z(196)
if DO_COMPARE:
    sc = bpy.context.scene
    sc.render.resolution_x, sc.render.resolution_y = 1355, 392
    sc.render.film_transparent = True
    sc.cycles.samples = 24
    c = camera("CamCompare", (cxs, 3.0, czs), (cxs, 0, czs), ortho=1355 * S)
    render(c, os.path.join(OUT, "compare_side_raw.png"))
    sc.render.film_transparent = False
    sc.render.resolution_x, sc.render.resolution_y = 1600, 900
    sc.cycles.samples = SAMPLES
if DO_RENDER:
    cx = (X(U_MUZZLE) + X(U_BUTT)) / 2
    render(camera("CamSide", (cx, 3.0, -0.07), (cx, 0, -0.07), ortho=1.06), os.path.join(OUT, "render_side.png"))
    render(camera("CamHero", (-0.62, 1.12, 0.24), (0.06, 0, -0.06), lens=50), os.path.join(OUT, "render_hero.png"))
    ct = camera("CamTop", (cx, 0, 3.0), (cx, 0, 0), ortho=1.06)
    ct.rotation_euler = (0, 0, math.pi)
    render(ct, os.path.join(OUT, "render_top.png"))

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "GoldStriker.blend"))
print("DONE")
