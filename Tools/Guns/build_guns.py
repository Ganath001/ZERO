"""Builds the Zero Strike gun models in Blender (run in background, own file per gun):

    blender -b --factory-startup --python Tools/Guns/build_guns.py -- sidewinder render

Hard-surface method: every main part is the INTERSECTION of a side profile with a front
section (and sometimes a top section), so parts get chamfers, tapers and rounded cross
sections instead of flat slabs. Ports, slots, serrations and lightening cuts are real boolean
cuts. Then bevels + weighted normals. Materials are procedural PBR (stippled grips, brushed
metal, polymer grain, worn edges) for the renders; they get baked to textures on import.
Units: cm in code, metres in the file. Muzzle +X, up +Z, the gun's right side faces -Y.
"""
import bpy, bmesh, math, os, sys
from mathutils import Vector as V

HERE = os.path.dirname(os.path.abspath(__file__))
EXPORT = os.path.join(HERE, "Export")
RENDERS = os.path.join(HERE, "renders")
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
SC = 1.0
U = 0.01

# ================================================================ materials
def _sock(node, kind, name=None, out=False):
    socks = node.outputs if out else node.inputs
    for s in socks:
        if s.type == kind and (name is None or s.name == name) and s.enabled:
            return s
    for s in socks:
        if s.type == kind and (name is None or s.name == name):
            return s

def pbr(name, col, metal, rough, grain="noise", grain_scale=900, grain_str=0.06, wear=0.0, wear_col=(0.4, 0.4, 0.42), var=0.12):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes, nt.links
    b = N.get("Principled BSDF")
    tc = N.new("ShaderNodeTexCoord")
    # broad variation (smudges, uneven finish)
    big = N.new("ShaderNodeTexNoise"); big.inputs["Scale"].default_value = 35; big.inputs["Detail"].default_value = 8
    L.new(tc.outputs["Object"], big.inputs["Vector"])
    rr = N.new("ShaderNodeMapRange")
    rr.inputs["From Min"].default_value, rr.inputs["From Max"].default_value = 0.3, 0.7
    rr.inputs["To Min"].default_value, rr.inputs["To Max"].default_value = rough - 0.08, rough + 0.1
    L.new(big.outputs["Fac"], rr.inputs["Value"])
    cmix = N.new("ShaderNodeMix"); cmix.data_type = "RGBA"
    cmix.inputs[0].default_value = var
    _sock(cmix, "RGBA", "A").default_value = (*col, 1)
    _sock(cmix, "RGBA", "B").default_value = tuple(c * 0.6 for c in col) + (1,)
    mult = N.new("ShaderNodeMath"); mult.operation = "MULTIPLY"; mult.inputs[1].default_value = var * 2
    L.new(big.outputs["Fac"], mult.inputs[0]); L.new(mult.outputs[0], cmix.inputs[0])
    base_col = _sock(cmix, "RGBA", "Result", out=True)
    rough_out = rr.outputs[0]
    # fine surface: stipple, brushed, or grain
    if grain == "stipple":
        g = N.new("ShaderNodeTexVoronoi"); g.inputs["Scale"].default_value = grain_scale
        L.new(tc.outputs["Object"], g.inputs["Vector"]); h = g.outputs["Distance"]
    elif grain == "brushed":
        mp = N.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (0.04, 1, 1)
        L.new(tc.outputs["Object"], mp.inputs["Vector"])
        g = N.new("ShaderNodeTexNoise"); g.inputs["Scale"].default_value = grain_scale; g.inputs["Detail"].default_value = 4
        L.new(mp.outputs[0], g.inputs["Vector"]); h = g.outputs["Fac"]
    else:
        g = N.new("ShaderNodeTexNoise"); g.inputs["Scale"].default_value = grain_scale; g.inputs["Detail"].default_value = 3
        L.new(tc.outputs["Object"], g.inputs["Vector"]); h = g.outputs["Fac"]
    bump = N.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = grain_str
    bump.inputs["Distance"].default_value = 0.0005
    L.new(h, bump.inputs["Height"])
    L.new(bump.outputs["Normal"], b.inputs["Normal"])
    # edge wear from curvature, broken up by noise
    if wear > 0:
        # edge mask: where the rounded-edge (bevel) normal leaves the true normal
        geo = N.new("ShaderNodeNewGeometry")
        bv = N.new("ShaderNodeBevel"); bv.inputs["Radius"].default_value = 0.0012; bv.samples = 6
        dot = N.new("ShaderNodeVectorMath"); dot.operation = "DOT_PRODUCT"
        L.new(bv.outputs["Normal"], dot.inputs[0]); L.new(geo.outputs["Normal"], dot.inputs[1])
        er = N.new("ShaderNodeMapRange")
        er.inputs["From Min"].default_value, er.inputs["From Max"].default_value = 0.985, 0.9
        L.new(dot.outputs["Value"], er.inputs["Value"])
        wn = N.new("ShaderNodeTexNoise"); wn.inputs["Scale"].default_value = 180; wn.inputs["Detail"].default_value = 10
        L.new(tc.outputs["Object"], wn.inputs["Vector"])
        wr = N.new("ShaderNodeMapRange")
        wr.inputs["From Min"].default_value, wr.inputs["From Max"].default_value = 0.42, 0.6
        L.new(wn.outputs["Fac"], wr.inputs["Value"])
        wm = N.new("ShaderNodeMath"); wm.operation = "MULTIPLY"
        L.new(er.outputs[0], wm.inputs[0]); L.new(wr.outputs[0], wm.inputs[1])
        ws = N.new("ShaderNodeMath"); ws.operation = "MULTIPLY"; ws.inputs[1].default_value = wear; ws.use_clamp = True
        L.new(wm.outputs[0], ws.inputs[0])
        cm2 = N.new("ShaderNodeMix"); cm2.data_type = "RGBA"
        L.new(ws.outputs[0], cm2.inputs[0]); L.new(base_col, _sock(cm2, "RGBA", "A"))
        _sock(cm2, "RGBA", "B").default_value = (*wear_col, 1)
        base_col = _sock(cm2, "RGBA", "Result", out=True)
        rm = N.new("ShaderNodeMix"); rm.data_type = "FLOAT"
        L.new(ws.outputs[0], rm.inputs[0]); L.new(rough_out, _sock(rm, "VALUE", "A"))
        _sock(rm, "VALUE", "B").default_value = 0.22
        rough_out = _sock(rm, "VALUE", "Result", out=True)
        mm = N.new("ShaderNodeMix"); mm.data_type = "FLOAT"
        L.new(ws.outputs[0], mm.inputs[0]); _sock(mm, "VALUE", "A").default_value = metal
        _sock(mm, "VALUE", "B").default_value = 1.0
        L.new(_sock(mm, "VALUE", "Result", out=True), b.inputs["Metallic"])
    else:
        b.inputs["Metallic"].default_value = metal
    L.new(base_col, b.inputs["Base Color"])
    L.new(rough_out, b.inputs["Roughness"])
    m.diffuse_color = (*col, 1)
    return m

def glow(name, col, strength=7.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = 0.3
    b.inputs["Emission Color"].default_value = (*col, 1)
    b.inputs["Emission Strength"].default_value = strength
    m.diffuse_color = (*col, 1)
    return m

def accent(key, col):
    """Per-gun neon colour: M['glow'] (emissive) and M['scale'] (snake scales tinted to match)."""
    M["glow"] = glow("M_Glow_" + key, col)
    M["eye"] = glow("M_Glow_Eye_" + key, (1.0, 0.85, 0.2) if col[0] < 0.5 else (0.2, 1.0, 0.9), 25)
    M["scale"] = pbr("M_Snake_" + key, tuple(0.03 + c * 0.22 for c in col), 0.85, 0.25, "stipple", 260, 0.35, var=0.3)

M = {}
def make_materials():
    M["steel"] = pbr("M_Gun_Steel", (0.035, 0.037, 0.04), 1.0, 0.34, "brushed", 500, 0.04, wear=0.8, wear_col=(0.45, 0.45, 0.46))
    M["poly"] = pbr("M_Gun_Polymer", (0.016, 0.016, 0.018), 0.0, 0.52, "noise", 1400, 0.05, wear=0.4, wear_col=(0.05, 0.05, 0.055))
    M["grip"] = pbr("M_Gun_Stipple", (0.014, 0.014, 0.016), 0.0, 0.78, "stipple", 520, 0.55)
    M["anod"] = pbr("M_Gun_Anodized", (0.028, 0.03, 0.033), 0.6, 0.42, "noise", 1200, 0.03, wear=0.7, wear_col=(0.42, 0.42, 0.44))
    M["tan"] = pbr("M_Gun_FDE", (0.15, 0.105, 0.065), 0.0, 0.62, "noise", 1400, 0.05, wear=0.4, wear_col=(0.24, 0.19, 0.13))
    M["tan_grip"] = pbr("M_Gun_FDE_Stipple", (0.14, 0.1, 0.06), 0.0, 0.8, "stipple", 520, 0.5)
    M["olive"] = pbr("M_Gun_Olive", (0.032, 0.042, 0.022), 0.0, 0.58, "noise", 1400, 0.05, wear=0.5, wear_col=(0.1, 0.11, 0.08))
    M["olive_grip"] = pbr("M_Gun_Olive_Stipple", (0.045, 0.058, 0.03), 0.0, 0.8, "stipple", 520, 0.5)
    M["rubber"] = pbr("M_Gun_Rubber", (0.01, 0.01, 0.01), 0.0, 0.88, "stipple", 900, 0.3)
    M["bright"] = pbr("M_Gun_BrightSteel", (0.5, 0.5, 0.52), 1.0, 0.22, "brushed", 600, 0.03)
    M["gold"] = pbr("M_Gun_GoldAccent", (0.8, 0.55, 0.2), 1.0, 0.28, "brushed", 600, 0.03)
    M["bore"] = pbr("M_Gun_Bore", (0.004, 0.004, 0.004), 0.5, 0.7)
    M["sight"] = pbr("M_Gun_SightDot", (0.9, 0.85, 0.75), 0.0, 0.3)
    M["fiber"] = pbr("M_Gun_FiberRed", (0.9, 0.05, 0.02), 0.0, 0.25)
    g = bpy.data.materials.new("M_Gun_Lens"); g.use_nodes = True
    bs = g.node_tree.nodes["Principled BSDF"]
    bs.inputs["Base Color"].default_value = (0.02, 0.05, 0.08, 1); bs.inputs["Roughness"].default_value = 0.03
    if "Coat Weight" in bs.inputs: bs.inputs["Coat Weight"].default_value = 1.0
    M["glass"] = g

# ================================================================ geometry helpers
PARTS, CUTTERS = [], []

def fillet(pts, n=6):
    out = []
    N = len(pts)
    for i, pt in enumerate(pts):
        r = pt[2] if len(pt) > 2 else 0.0
        p = V(pt[:2])
        if r <= 0:
            out.append(p); continue
        a, b = V(pts[i - 1][:2]), V(pts[(i + 1) % N][:2])
        d1 = p - a; l1 = d1.length; d1.normalize()
        d2 = b - p; l2 = d2.length; d2.normalize()
        t = min(r, 0.48 * l1, 0.48 * l2)
        s, e = p - d1 * t, p + d2 * t
        for k in range(n + 1):
            u = k / n
            out.append((1 - u) ** 2 * s + 2 * (1 - u) * u * p + u * u * e)
    return out

def _map(axis, u, v, a):
    if axis == "Y": return (u, a, v)   # side profile (x, z)
    if axis == "X": return (a, u, v)   # front section (y, z)
    return (u, v, a)                   # top section (x, y)

def _add_prism(bm, pts, axis, a0, a1):
    vs2 = fillet(pts)
    lo = [bm.verts.new(tuple(c * SC * U for c in _map(axis, p.x, p.y, a0))) for p in vs2]
    hi = [bm.verts.new(tuple(c * SC * U for c in _map(axis, p.x, p.y, a1))) for p in vs2]
    n = len(lo)
    bm.faces.new(lo); bm.faces.new(list(reversed(hi)))
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))

def _mesh_obj(name, bm, material=None):
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me); bm.free()
    if material: me.materials.append(material)
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o

def cutter(shapes):
    """shapes: list of (pts, axis, a0, a1). One object, used for one boolean."""
    bm = bmesh.new()
    for pts, axis, a0, a1 in shapes:
        _add_prism(bm, pts, axis, a0, a1)
    o = _mesh_obj("cutter", bm)
    o.hide_render = True; o.display_type = "WIRE"
    CUTTERS.append(o)
    return o

def _bool(o, c, op):
    md = o.modifiers.new("B", "BOOLEAN")
    md.operation = op
    md.object = c
    for attr in ("use_self", "use_hole_tolerant"):
        try: setattr(md, attr, True)
        except Exception: pass
    for s in ("EXACT", "MANIFOLD", "FLOAT"):
        try:
            md.solver = s; break
        except TypeError:
            continue

def _finish(o, bevel=0.0, seg=3, sharp=32, angle=30):
    me = o.data
    for p in me.polygons: p.use_smooth = True
    try: me.set_sharp_from_angle(angle=math.radians(sharp))
    except Exception: pass
    if bevel > 0:
        b = o.modifiers.new("Bevel", "BEVEL")
        b.width = bevel * SC * U; b.segments = seg
        b.limit_method = "ANGLE"; b.angle_limit = math.radians(angle)
        b.use_clamp_overlap = True
        try: b.harden_normals = True
        except Exception: pass
    w = o.modifiers.new("WN", "WEIGHTED_NORMAL"); w.keep_sharp = True
    PARTS.append(o)
    return o

def hs(name, side, width, material, y=0.0, front=None, top=None, cuts=(), bevel=0.25, seg=3):
    """Side profile (x,z[,r]) extruded over width, intersected with a front section (y,z[,r])
    and/or a top section (x,y[,r]), minus cuts [(pts, axis, a0, a1), ...]."""
    bm = bmesh.new()
    _add_prism(bm, side, "Y", y - width / 2, y + width / 2)
    o = _mesh_obj(name, bm, material)
    xs = [p[0] for p in side]; zs = [p[1] for p in side]
    if front:
        _bool(o, cutter([(front, "X", min(xs) - 1, max(xs) + 1)]), "INTERSECT")
    if top:
        _bool(o, cutter([(top, "Z", min(zs) - 1, max(zs) + 1)]), "INTERSECT")
    if cuts:
        _bool(o, cutter(list(cuts)), "DIFFERENCE")
    return _finish(o, bevel, seg)

def prism(name, pts, width, material, y=0.0, bevel=0.25, seg=3):
    return hs(name, pts, width, material, y=y, bevel=bevel, seg=seg)

def rbox(name, x0, z0, x1, z1, width, material, y=0.0, r=0.3, bevel=0.15):
    return hs(name, [(x0, z0, r), (x1, z0, r), (x1, z1, r), (x0, z1, r)], width, material, y=y, bevel=bevel)

def rect(x0, z0, x1, z1, r=0.0):
    return [(x0, z0, r), (x1, z0, r), (x1, z1, r), (x0, z1, r)]

def para(x, z0, z1, w, slant, r=0.08):
    """Slanted slot (parallelogram) leaning forward by slant."""
    return [(x, z0, r), (x + w, z0, r), (x + w + slant, z1, r), (x + slant, z1, r)]

def chevron_pts(x, zc, h, w, t, r=0.05):
    """Forward-pointing V of thickness t (arrow-head shaped cut)."""
    return [(x, zc + h, r), (x + t, zc + h, r), (x + t + w, zc, r), (x + t, zc - h, r), (x, zc - h, r), (x + w, zc, r)]

def hexagon(cx, cz, rad, r=0.05):
    return [(cx + rad * math.cos(math.pi / 3 * k), cz + rad * math.sin(math.pi / 3 * k), r) for k in range(6)]

def lathe(name, prof, material, c=(0, 0, 0), axis="X", seg=40, sharp=40, cuts=(), squash=1.0):
    prof = list(prof)
    if prof[0][1] > 1e-4: prof.insert(0, (prof[0][0], 0.0))
    if prof[-1][1] > 1e-4: prof.append((prof[-1][0], 0.0))
    cx, cy, cz = c
    bm = bmesh.new()
    rings = []
    for a, r in prof:
        if r < 1e-4:
            co = (cx + a, cy, cz) if axis == "X" else (cx, cy + a, cz) if axis == "Y" else (cx, cy, cz + a)
            rings.append([bm.verts.new(tuple(v * SC * U for v in co))]); continue
        ring = []
        for k in range(seg):
            t = 2 * math.pi * k / seg
            cs, sn = r * math.cos(t), r * math.sin(t) * squash
            co = (cx + a, cy + cs, cz + sn) if axis == "X" else (cx + cs, cy + a, cz + sn) if axis == "Y" else (cx + cs, cy + sn, cz + a)
            ring.append(bm.verts.new(tuple(v * SC * U for v in co)))
        rings.append(ring)
    for r0, r1 in zip(rings, rings[1:]):
        if len(r0) == 1 and len(r1) == 1: continue
        for k in range(seg):
            k2 = (k + 1) % seg
            if len(r0) == 1: bm.faces.new((r0[0], r1[k], r1[k2]))
            elif len(r1) == 1: bm.faces.new((r0[k], r0[k2], r1[0]))
            else: bm.faces.new((r0[k], r0[k2], r1[k2], r1[k]))
    o = _mesh_obj(name, bm, material)
    if cuts:
        _bool(o, cutter(list(cuts)), "DIFFERENCE")
    return _finish(o, 0.05 if cuts else 0, 2, sharp=sharp)

def tube(name, pts, radius, material, res=4, radii=None):
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "3D"; cu.bevel_depth = radius * SC * U; cu.bevel_resolution = res
    cu.use_fill_caps = True; cu.resolution_u = 10
    sp = cu.splines.new("NURBS"); sp.points.add(len(pts) - 1)
    for i, (p, co) in enumerate(zip(sp.points, pts)):
        p.co = (co[0] * SC * U, co[1] * SC * U, co[2] * SC * U, 1)
        if radii: p.radius = radii[i]
    sp.order_u = min(3, len(pts)); sp.use_endpoint_u = True
    o = bpy.data.objects.new(name + "_c", cu); bpy.context.scene.collection.objects.link(o)
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(o)
    me.materials.clear(); me.materials.append(material)
    mo = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(mo)
    return _finish(mo, 0, sharp=60)

def rail(x0, x1, z, width=2.1, material=None, pitch=1.0, down=False):
    """Picatinny rail with real cross slots."""
    material = material or M["anod"]
    s = -1 if down else 1
    h0, h1 = z, z + s * 0.95
    sec = [(-width * 0.34, h0), (width * 0.34, h0), (width * 0.34, z + s * 0.35), (width * 0.5, z + s * 0.55),
           (width * 0.42, h1), (-width * 0.42, h1), (-width * 0.5, z + s * 0.55), (-width * 0.34, z + s * 0.35)]
    if down: sec = list(reversed(sec))
    slots = []
    x = x0 + 0.65
    while x + 0.5 < x1 - 0.3:
        zz = (z + s * 0.5, h1 + s * 0.2) if not down else (h1 + s * 0.2, z + s * 0.5)
        slots.append((rect(x, min(zz), x + 0.5, max(zz)), "Y", -width, width))
        x += pitch
    hs("rail", rect(x0, min(h0, h1), x1, max(h0, h1)), width + 0.2, material,
       front=sec, cuts=slots, bevel=0.06, seg=2)

def scope_tube(x0, L, z, obj_r, tube_r, eye_r, body=None):
    body = body or M["anod"]
    prof = [(0.6, 0), (0.6, eye_r - 0.45), (0.25, eye_r - 0.2), (0.3, eye_r), (5.5, eye_r)]
    for i in range(5):  # knurled eyepiece ring
        a = 1.0 + i * 0.8
        prof += [(a, eye_r), (a + 0.15, eye_r - 0.12), (a + 0.4, eye_r - 0.12), (a + 0.55, eye_r)]
    prof += [(6.5, eye_r), (9.5, tube_r), (L - 9.5, tube_r), (L - 4.5, obj_r), (L, obj_r), (L, obj_r - 0.3),
             (L - 0.7, obj_r - 0.3), (L - 0.7, 0)]
    prof = sorted(prof[:2], key=lambda p: -p[0]) + prof[2:] if False else prof
    lathe("scope_body", prof, body, (x0, 0, z), seg=48)
    lathe("lens_f", [(L - 0.72, 0), (L - 0.72, obj_r - 0.31), (L - 0.62, obj_r - 0.31), (L - 0.62, 0)], M["glass"], (x0, 0, z))
    lathe("lens_r", [(0.55, 0), (0.55, eye_r - 0.46), (0.65, eye_r - 0.46), (0.65, 0)], M["glass"], (x0, 0, z))

def snake_head(x, y, z, size, body_m):
    """Snake head lying along +X with its jaw at (x, y, z): flattened skull, brow ridges, glowing eyes, forked tongue."""
    s = size
    lathe("snake_head", [(0, 0.55 * s), (0.6 * s, 0.85 * s), (1.6 * s, 1.0 * s), (2.6 * s, 0.85 * s), (3.4 * s, 0.5 * s), (3.7 * s, 0)],
          body_m, (x, y, z), seg=32, squash=0.6)
    for side in (-1, 1):
        lathe("snake_brow", [(0, 0), (0.2 * s, 0.22 * s), (1.0 * s, 0.25 * s), (1.6 * s, 0)], body_m, (x + 1.5 * s, y + side * 0.55 * s, z + 0.42 * s), seg=16)
        lathe("snake_eye", [(0, 0), (0.05 * s, 0.17 * s), (0.3 * s, 0.2 * s), (0.5 * s, 0.1 * s), (0.55 * s, 0)], M["eye"], (x + 2.0 * s, y + side * 0.72 * s, z + 0.22 * s), seg=16)
        tube("snake_tongue", [(x + 3.6 * s, y, z - 0.1 * s), (x + 4.6 * s, y, z - 0.15 * s), (x + 5.2 * s, y + side * 0.3 * s, z - 0.1 * s)], 0.06 * s, M["glow"], res=2)
    for side in (-1, 1):  # fangs
        lathe("snake_fang", [(0, 0.09 * s), (-0.45 * s, 0)], M["bright"], (x + 3.0 * s, y + side * 0.3 * s, z - 0.2 * s), axis="Z", seg=10)

def snake_coil(x0, x1, cz, R, body_r, turns, body_m):
    """Glowing-spined snake coiled around a barrel along X from tail (x0) to head (x1)."""
    n = int(turns * 16) + 1
    pts, radii, spine, spine_r = [], [], [], []
    for i in range(n):
        t = i / (n - 1)
        th = math.pi / 2 - 2 * math.pi * turns * (1 - t)       # ends on top of the barrel
        rad = 0.25 + 0.75 * min(1.0, t * 1.6)                   # thin tail, full body
        x = x0 + (x1 - x0) * t
        pts.append((x, R * math.cos(th), cz + R * math.sin(th)))
        radii.append(rad)
        ro = R + body_r * rad * 0.82
        spine.append((x, ro * math.cos(th), cz + ro * math.sin(th)))
        spine_r.append(rad)
    neck = (x1 + body_r * 1.5, 0, cz + R + body_r * 0.15)
    pts.append(neck); radii.append(1.0)
    tube("snake_body", pts, body_r, body_m, res=5, radii=radii)
    tube("snake_spine", spine, body_r * 0.28, M["glow"], res=3, radii=spine_r)
    snake_head(neck[0] - body_r * 0.8, 0, neck[2] + body_r * 0.05, body_r * 2.0, body_m)

def join(name):
    """Apply every part's modifiers (keeping the custom normals) and join into one mesh."""
    dg = bpy.context.evaluated_depsgraph_get()
    baked = [bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg) for o in PARTS]
    for o, me in zip(PARTS, baked):
        o.modifiers.clear()
        old = o.data; o.data = me
        if old.users == 0: bpy.data.meshes.remove(old)
    for o in CUTTERS:
        me = o.data; bpy.data.objects.remove(o); bpy.data.meshes.remove(me)
    CUTTERS.clear()
    keep = [o for o in PARTS if len(o.data.polygons)]
    print("EMPTY_PARTS", [o.name for o in PARTS if not len(o.data.polygons)])
    for o in PARTS:
        if o not in keep: bpy.data.objects.remove(o)
    with bpy.context.temp_override(active_object=keep[0], object=keep[0], selected_objects=keep, selected_editable_objects=keep):
        bpy.ops.object.join()
    ob = keep[0]
    PARTS.clear()
    ob.name = name; ob.data.name = name
    col = bpy.data.collections.new(name.replace("SM_", ""))
    bpy.context.scene.collection.children.link(col); col.objects.link(ob)
    bpy.context.scene.collection.objects.unlink(ob)
    add_ink(ob, 0.0008 if "Sidewinder" in name else 0.0015)
    return ob

def ink_material():
    m = bpy.data.materials.get("M_Ink_Outline")
    if m: return m
    m = bpy.data.materials.new("M_Ink_Outline"); m.use_nodes = True
    nt = m.node_tree; N = nt.nodes
    for n in list(N):
        if n.type != "OUTPUT_MATERIAL": N.remove(n)
    out = [n for n in N if n.type == "OUTPUT_MATERIAL"][0]
    em = N.new("ShaderNodeEmission"); em.inputs["Color"].default_value = (0.004, 0.004, 0.008, 1)
    tr = N.new("ShaderNodeBsdfTransparent")
    geo = N.new("ShaderNodeNewGeometry")
    mx = N.new("ShaderNodeMixShader")
    # transparent when seen from behind, and to every non-camera ray (so the hull casts no shadow)
    lp = N.new("ShaderNodeLightPath")
    inv = N.new("ShaderNodeMath"); inv.operation = "SUBTRACT"; inv.inputs[0].default_value = 1.0
    nt.links.new(lp.outputs["Is Camera Ray"], inv.inputs[1])
    mxv = N.new("ShaderNodeMath"); mxv.operation = "MAXIMUM"
    nt.links.new(geo.outputs["Backfacing"], mxv.inputs[0]); nt.links.new(inv.outputs[0], mxv.inputs[1])
    nt.links.new(mxv.outputs[0], mx.inputs[0])
    nt.links.new(em.outputs[0], mx.inputs[1]); nt.links.new(tr.outputs[0], mx.inputs[2])
    nt.links.new(mx.outputs[0], out.inputs["Surface"])
    m.use_backface_culling = True
    m.diffuse_color = (0, 0, 0, 1)
    return m

def add_ink(ob, thickness=0.0009):
    """Anime ink outline: inverted hull (copy pushed out along normals, faces flipped, ink material)."""
    ob.data.materials.append(ink_material())
    ink = len(ob.data.materials) - 1
    bm = bmesh.new(); bm.from_mesh(ob.data)
    skip = {i for i, m in enumerate(ob.data.materials) if m and (m.name.startswith("M_Glow") or m.name == "M_Gun_Lens")}
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index in skip], context="FACES")
    for v in bm.verts:
        v.co += v.normal * thickness
    bmesh.ops.reverse_faces(bm, faces=bm.faces)
    for f in bm.faces:
        f.material_index = ink; f.smooth = True
    me = bpy.data.meshes.new(ob.name + "_ink"); bm.to_mesh(me); bm.free()
    for m in ob.data.materials: me.materials.append(m)
    hull = bpy.data.objects.new(ob.name + "_ink", me)
    for c in ob.users_collection: c.objects.link(hull)
    with bpy.context.temp_override(active_object=ob, object=ob, selected_objects=[ob, hull], selected_editable_objects=[ob, hull]):
        bpy.ops.object.join()

# ================================================================ guns
def sidewinder():
    """Striker-fired service pistol: chamfered slide with real serrations and port, undercut guard."""
    global SC
    SC = 1.0
    SL, FR = M["steel"], M["poly"]
    accent("Sidewinder", (0.05, 0.85, 1.0))
    X1 = 16.3
    serr = []
    for i in range(8):
        x = -2.7 + i * 0.42
        for y0, y1 in ((-2, -1.12), (1.12, 2)):
            serr.append(([(x, 3.55), (x + 0.2, 3.55), (x + 0.55, 6.6), (x + 0.35, 6.6)], "Y", y0, y1))
    for i in range(5):
        x = 11.4 + i * 0.42
        for y0, y1 in ((-2, -1.12), (1.12, 2)):
            serr.append(([(x, 3.9), (x + 0.2, 3.9), (x + 0.55, 6.6), (x + 0.35, 6.6)], "Y", y0, y1))
    port = ([(4.0, 5.25, 0.15), (8.2, 5.25, 0.15), (9.0, 7.0), (3.4, 7.0)], "Y", -2, 0.35)
    window = (para(10.0, 5.9, 7.0, 2.6, 0.9), "Y", -0.55, 0.55)        # slanted top lightening cut
    slashes = [(para(6.5 + i * 1.1, 3.35, 3.85, 0.45, 0.45), "Y", y0, y1) for i in range(3) for y0, y1 in ((-2, -1.18), (1.18, 2))]
    hs("slide", [(-3.3, 3.15, 0.1), (X1 - 0.7, 3.15, 0.1), (X1, 4.1, 0.15), (X1, 5.3, 0.15), (X1 - 1.5, 6.25, 0.2),
                 (-2.4, 6.25, 0.2), (-3.6, 5.7, 0.1), (-3.3, 4.6, 0.1)],
       2.6, SL, front=[(-1.3, 3.15), (1.3, 3.15), (1.3, 5.3, 0.1), (0.7, 6.25, 0.1), (-0.7, 6.25, 0.1), (-1.3, 5.3, 0.1)],
       top=[(-3.9, -1.3), (13.8, -1.3), (X1 + 0.1, -0.8, 0.15), (X1 + 0.1, 0.8, 0.15), (13.8, 1.3), (-3.9, 1.3)],
       cuts=serr + [port, window] + slashes, bevel=0.1, seg=2)
    # barrel hood showing through the port and the top window
    hs("hood", rect(3.6, 4.0, 14.2, 6.05, 0.2), 1.7, M["bright"], front=[(-0.85, 4.0), (0.85, 4.0), (0.85, 5.7, 0.4), (-0.85, 5.7 + 0.35, 0.4)], bevel=0.08)
    lathe("barrel", [(X1 - 3, 0.68), (X1 + 0.15, 0.68), (X1 + 0.2, 0.6), (X1 + 0.2, 0.44), (X1 - 0.6, 0.44), (X1 - 0.6, 0)], M["bright"], (0, 0, 4.75))
    lathe("guide_rod", [(X1 - 0.5, 0), (X1 - 0.5, 0.36), (X1 + 0.05, 0.36), (X1 + 0.05, 0.22), (X1 - 0.2, 0.22), (X1 - 0.2, 0)], M["steel"], (0, 0, 3.75))
    hs("extractor", [(8.7, 5.2, 0.1), (11.4, 5.35, 0.3), (11.2, 5.9, 0.2), (8.7, 5.9, 0.1)], 0.3, M["bright"], y=-1.27, bevel=0.05)
    # sights: rear 2-dot, front fibre
    hs("rear_sight", [(-2.3, 6.1), (-0.5, 6.1), (-0.75, 7.0, 0.25), (-2.0, 7.05, 0.1)], 2.2, SL,
       front=[(-1.1, 6.0), (1.1, 6.0), (1.1, 6.8, 0.2), (0.25, 7.2), (0.25, 6.65, 0.1), (-0.25, 6.65, 0.1), (-0.25, 7.2), (-1.1, 6.8, 0.2)], bevel=0.05)
    for y in (-0.62, 0.62):
        lathe("rear_dot", [(0, 0), (0, 0.14), (0.05, 0.14), (0.05, 0)], M["sight"], (-2.27, y, 6.78), axis="X", seg=16)
    hs("front_sight", [(X1 - 1.9, 6.1), (X1 - 0.6, 6.1), (X1 - 0.8, 6.95, 0.25), (X1 - 1.7, 6.95, 0.15)], 0.7, SL, bevel=0.05)
    lathe("fiber", [(0, 0), (0, 0.16), (1.0, 0.16), (1.0, 0)], M["fiber"], (X1 - 1.75, 0, 6.72), axis="X", seg=16)
    # frame with undercut trigger guard and dust-cover rail
    hs("frame", [(-4.2, 3.25, 0.1), (15.4, 3.25, 0.1), (16.6, 2.75, 0.1), (15.4, 1.85, 0.2), (7.4, 1.85, 0.2), (7.6, 0.3, 0.3),
                 (8.1, -1.1, 0.1), (6.4, -0.8, 0.3), (2.0, -0.8, 0.3), (1.2, 0.5, 0.4), (-3.3, 1.1, 0.5), (-4.7, 2.5, 0.3)], 2.5, FR,
       front=[(-1.25, -1.2, 0.5), (1.25, -1.2, 0.5), (1.25, 3.25), (-1.25, 3.25)],
       cuts=[([(6.3, 1.45, 0.5), (6.3, 0.35, 0.9), (5.5, -0.18, 0.4), (2.4, -0.18, 0.5), (1.9, 0.9, 0.4), (2.4, 1.45, 0.3)], "Y", -2, 2)],
       bevel=0.3, seg=3)
    rail(8.6, 15.0, 1.85, width=1.9, material=FR, down=True)
    # grip: tapered cross-section, stippled
    grip_v = [(chevron_pts(-3.4, -3.0 - i * 1.7, 0.55, 0.9, 0.35), "Y", y0, y1) for i in range(3) for y0, y1 in ((-2, -1.32), (1.32, 2))]
    hs("grip", [(1.7, 1.0, 0.3), (1.2, -1.0, 0.5), (0.95, -7.5, 0.4), (-3.9, -7.85, 0.3), (-4.9, -5.2, 0.8), (-3.6, 0.6, 1.0),
                (-6.0, 2.3, 0.15), (-4.3, 3.1, 0.2), (-1.8, 3.1, 0.0)], 3.0, M["grip"],
       top=[(-6.3, -0.7, 0.3), (-3.6, -1.5, 0.6), (0.4, -1.5, 0.6), (1.9, -0.8, 0.3), (1.9, 0.8, 0.3), (0.4, 1.5, 0.6), (-3.6, 1.5, 0.6), (-6.3, 0.7, 0.3)],
       cuts=grip_v, bevel=0.3, seg=3)
    hs("mag_base", [(-4.4, -8.8, 0.2), (2.3, -8.9, 0.1), (1.3, -7.45, 0.15), (-4.1, -7.7, 0.15)], 2.6, FR,
       top=[(-4.8, -1.0, 0.3), (1.6, -1.0, 0.3), (2.4, 0, 0.1), (1.6, 1.0, 0.3), (-4.8, 1.0, 0.3)], bevel=0.12)
    # trigger with safety blade, controls
    hs("trigger", [(3.6, 1.5), (4.25, 1.5), (4.15, 0.6, 0.4), (3.75, -0.05, 0.2), (3.3, 0.2, 0.2), (3.65, 1.0, 0.3)], 0.7, M["steel"], bevel=0.08)
    hs("trig_safety", [(3.75, 0.2), (3.95, 0.2), (3.95, 1.0), (3.75, 1.0)], 0.25, M["bright"], bevel=0.04)
    hs("slide_stop", [(-0.8, 2.75, 0.2), (2.6, 2.75, 0.2), (3.0, 3.05, 0.3), (2.6, 3.5, 0.2), (-0.8, 3.35, 0.2)], 0.3, M["steel"], y=-1.33, bevel=0.06)
    hs("takedown", [(4.6, 2.55, 0.2), (6.8, 2.55, 0.2), (6.8, 3.05, 0.2), (4.6, 3.05, 0.2)], 2.75, M["steel"], bevel=0.06)
    lathe("mag_release", [(0, 0), (0, 0.42), (0.18, 0.42), (0.22, 0.32), (0.22, 0)], M["poly"], (1.4, -1.25, 0.95), axis="Y", seg=20)
    lathe("pin", [(0, 0), (0, 0.17), (0.05, 0.17), (0.05, 0)], M["bright"], (-2.4, -1.25, 2.4), axis="Y", seg=12)
    lathe("pin2", [(0, 0), (0, 0.17), (0.05, 0.17), (0.05, 0)], M["bright"], (5.0, -1.25, 1.45), axis="Y", seg=12)
    # --- neon serpent inlaid along both sides of the slide, head at the muzzle end
    for y in (-1.31, 1.31):
        pts = [(x * 0.5, y, 4.55 + 0.42 * math.sin(x * 0.5 * 0.75)) for x in range(-1, 28)]
        tube("serpent_inlay", pts, 0.12, M["glow"], res=2, radii=[0.3 + 0.7 * i / len(pts) for i in range(len(pts))])
    hs("serpent_head", [(13.6, 4.75, 0.15), (14.4, 4.35, 0.2), (15.5, 4.7, 0.3), (14.4, 5.15, 0.2)], 2.68, M["glow"], bevel=0.04)
    hs("serpent_eye", [(14.55, 4.78), (14.85, 4.72), (14.85, 4.88), (14.55, 4.9)], 2.74, M["eye"], bevel=0.0)
    hs("glow_mag", [(-4.1, -8.3, 0.05), (1.3, -8.12, 0.05), (1.3, -8.04, 0.05), (-4.1, -8.22, 0.05)], 2.65, M["glow"], bevel=0.0)
    hs("glow_frame", rect(8.0, 2.35, 15.2, 2.5, 0.05), 2.55, M["glow"], bevel=0.0)
    return join("SM_Sidewinder")

def wasp():
    """Compact SMG: chamfered upper, hollow vented handguard, suppressor, reflex sight, telescoping stock."""
    global SC
    SC = 1.0
    UP, FU, FG = M["anod"], M["olive"], M["olive_grip"]
    accent("Wasp", (0.45, 1.0, 0.05))
    hs("upper", [(-11, 0, 0.15), (21, 0, 0.15), (21.8, 4.2, 0.15), (20, 6.4, 0.2), (-8.5, 6.4, 0.2), (-12.6, 4.6, 0.1), (-11.6, 2.0, 0.1)], 4.0, UP,
       front=[(-2.0, 0), (2.0, 0), (2.0, 4.6, 0.1), (1.2, 6.4, 0.15), (-1.2, 6.4, 0.15), (-2.0, 4.6, 0.1)],
       cuts=[([(2.0, 2.6, 0.2), (8.0, 2.6, 0.2), (8.8, 4.9, 0.2), (2.6, 4.9, 0.2)], "Y", -3, -1.6),
             ([(-9.5, 2.6, 0.2), (-3.4, 2.6, 0.2), (-3.0, 3.4, 0.2), (-9.0, 3.4, 0.2)], "Y", -3, -1.6)]
            + [(para(10.5 + i * 1.4, 2.4, 4.6, 0.5, 0.9), "Y", y0, y1) for i in range(4) for y0, y1 in ((-3, -1.75), (1.75, 3))], bevel=0.12, seg=2)
    # swept dorsal fin over the rear sight rail
    hs("fin", [(-12.0, 6.2, 0.05), (-6.0, 6.2, 0.05), (-9.0, 8.6, 0.1), (-12.8, 9.2, 0.05), (-11.4, 7.6, 0.1)], 0.7, UP, bevel=0.1)
    hs("fin_glow", [(-11.6, 7.0, 0.05), (-7.4, 6.5, 0.05), (-9.4, 8.1, 0.05), (-12.2, 8.6, 0.05)], 0.76, M["glow"] if "glow" in M else UP, bevel=0.0)
    hs("bolt", rect(2.2, 2.7, 8.4, 4.8, 0.3), 3.3, M["bright"], bevel=0.06)
    tube("charge", [(-6.5, -2.0, 3.0), (-6.5, -3.0, 3.0), (-6.0, -3.5, 3.0)], 0.35, M["steel"])
    # lower receiver + magwell
    hs("lower", [(-10.5, 0.2, 0.2), (15, 0.2, 0.3), (15, -2.4, 0.8), (12.2, -3.0, 0.4), (5.0, -3.0, 0.5), (3.3, -2.5, 0.6),
                 (-0.4, -2.5, 0.8), (-9, -2.4, 1.0), (-10.5, -1.2, 0.6)], 3.6, FU,
       front=[(-1.8, -3.2), (1.8, -3.2), (1.8, 0.2), (-1.8, 0.2)], bevel=0.35)
    hs("magwell", [(5.6, -2.6, 0.3), (11.8, -2.6, 0.3), (12.0, -6.6, 0.8), (5.4, -6.6, 0.6)], 3.4, FU,
       top=[(5.0, -1.5, 0.5), (12.6, -1.7, 0.9), (12.6, 1.7, 0.9), (5.0, 1.5, 0.5)], bevel=0.35, seg=4)
    ribs = [(chevron_pts(9.2 - 0.3, -17.2 + 2.6 * i, 0.35, -1.4, 3.5) if False else [(6.0, -16.6 + 2.6 * i, 0.05), (9.6, -17.3 + 2.6 * i, 0.05), (13.0, -16.6 + 2.6 * i, 0.05), (13.0, -16.1 + 2.6 * i, 0.05), (9.6, -16.8 + 2.6 * i, 0.05), (6.0, -16.1 + 2.6 * i, 0.05)], "Y", -2, -1.1) for i in range(4)]
    hs("mag", [(6.4, -6.2), (10.9, -6.2), (11.9, -19.5, 0.2), (7.4, -19.5, 0.2)], 2.5, M["steel"], cuts=ribs, bevel=0.12, seg=2)
    hs("mag_base", [(6.6, -20.4, 0.15), (13.6, -20.9, 0.05), (12.3, -19.2, 0.15), (7.1, -19.2, 0.15)], 2.8, M["poly"], bevel=0.1)
    hs("grip", [(1.6, -2.3, 0.3), (0.9, -5.6, 0.6), (0.2, -7.0, 0.2), (0.3, -12.0, 0.3), (-5.6, -13.0, 0.1), (-4.8, -10.5, 0.6), (-4.1, -2.5, 0.4)], 3.4, FG,
       top=[(-6.0, -0.8, 0.3), (-3.8, -1.7, 0.6), (0.4, -1.7, 0.6), (2.0, -0.9, 0.3), (2.0, 0.9, 0.3), (0.4, 1.7, 0.6), (-3.8, 1.7, 0.6), (-6.0, 0.8, 0.3)],
       cuts=[(chevron_pts(-3.6, -4.5 - i * 2.2, 0.6, 1.0, 0.4), "Y", y0, y1) for i in range(3) for y0, y1 in ((-3, -1.5), (1.5, 3))],
       bevel=0.25, seg=3)
    hs("guard", [(5.4, -2.7, 0.3), (5.6, -5.6, 0.8), (4.6, -6.3, 0.6), (1.2, -6.3, 0.4), (0.9, -5.6, 0.2), (1.2, -5.6), (4.4, -5.6, 0.4), (4.7, -2.7)],
       1.4, FU, bevel=0.2)
    hs("trigger", [(2.7, -2.9), (3.4, -2.9), (3.35, -4.0, 0.4), (2.9, -4.9, 0.2), (2.4, -4.6, 0.2), (2.85, -3.7, 0.3)], 0.7, M["steel"], bevel=0.08)
    lathe("selector", [(0, 0), (0, 0.65), (0.25, 0.65), (0.3, 0.45), (0.3, 0)], UP, (-3.2, -1.82, -1.2), axis="Y", seg=20)
    hs("sel_lever", [(-3.2, -1.5, 0.1), (-1.2, -0.9, 0.3), (-1.3, -0.5, 0.3), (-3.2, -0.9, 0.1)], 0.2, UP, y=-2.05, bevel=0.05)
    # hollow handguard with real vent holes
    vents = [(hexagon(18.2 + i * 2.6, 3.6 if i % 2 else 2.6, 1.05), "Y", -3, 3) for i in range(5)]
    vents += [([(16.0, 0.9), (29.0, 0.9), (31.5, 2.9), (30.0, 4.9), (16.0, 4.9)], "X", -1.9, 1.9)]
    hs("handguard", [(15.5, -0.6, 0.15), (27.5, -0.6, 0.1), (31.8, 2.6, 0.15), (30.2, 5.6, 0.15), (15.5, 5.6, 0.15)], 4.6, FU,
       front=[(-2.3, -0.6, 0.4), (2.3, -0.6, 0.4), (2.3, 4.8, 0.2), (1.7, 5.6, 0.2), (-1.7, 5.6, 0.2), (-2.3, 4.8, 0.2)],
       top=[(15.0, -2.3), (27.0, -2.3), (32.2, -1.2, 0.3), (32.2, 1.2, 0.3), (27.0, 2.3), (15.0, 2.3)], cuts=vents, bevel=0.14, seg=2)
    # angular blades under the handguard
    for i in range(3):
        hs("blade", [(18.5 + i * 3.4, -0.5), (21.5 + i * 3.4, -0.5), (19.6 + i * 3.4, -2.2, 0.05)], 0.5, UP, bevel=0.06)
    rail(-5.5, 29.6, 6.35, width=2.1)
    lathe("barrel", [(14, 0.75), (33, 0.75)], M["steel"], (0, 0, 2.9))
    sup = [(32.8, 0), (32.8, 1.6), (33.3, 1.95)]
    for i in range(6):
        a = 34.6 + i * 2.4
        sup += [(a, 1.95), (a + 0.12, 1.75), (a + 0.6, 1.75), (a + 0.72, 1.95)]
    sup += [(48.8, 1.95), (49.5, 1.7), (49.6, 0.5), (49.2, 0.45), (49.2, 0)]
    lathe("suppressor", sup, UP, (0, 0, 2.9), seg=48)
    # reflex sight: housing with a real window
    hs("rdot", [(1.0, 7.3, 0.2), (8.2, 7.3, 0.2), (7.8, 11.3, 1.4), (5.0, 11.6, 1.2), (1.4, 9.0, 0.6)], 2.9, UP,
       front=[(-1.45, 7.3), (1.45, 7.3), (1.45, 10.6, 0.8), (0.6, 11.6, 0.4), (-0.6, 11.6, 0.4), (-1.45, 10.6, 0.8)],
       cuts=[(rect(3.0, 8.3, 7.1, 10.8, 0.7) if False else [(-1.05, 8.2, 0.3), (1.05, 8.2, 0.3), (1.05, 10.3, 0.6), (-1.05, 10.3, 0.6)], "X", 0.0, 9)],
       bevel=0.15)
    hs("rdot_glass", rect(7.5, 8.2, 7.6, 10.4), 2.2, M["glass"], bevel=0.0)
    lathe("rdot_knob", [(0, 0.6), (0.9, 0.6), (1.0, 0.45)], UP, (3.2, -1.45, 8.6), axis="Y", seg=20)
    # telescoping stock
    for z in (4.6, 1.2):
        for y in (-1.3, 1.3):
            tube("stock_rod", [(-10.5, y, z), (-30, y, z)], 0.38, M["bright"], res=3)
    hs("butt", [(-33.2, -5.5, 0.15), (-30.2, -3.5, 0.2), (-29.4, 2.6, 0.2), (-30.0, 6.4, 0.15), (-31.6, 7.6, 0.1), (-33.2, 6.4, 0.2)], 4.2, FU,
       cuts=[([(-32.5, -3.2, 0.2), (-30.9, -2.0, 0.2), (-30.5, 3.8, 0.3), (-32.5, 4.6, 0.3)], "Y", -3, 3)], bevel=0.18, seg=2)
    hs("butt_pad", [(-34.4, -4.6, 0.7), (-33.0, -4.6, 0.6), (-33.0, 6.6, 0.6), (-34.4, 6.6, 0.7)], 4.3, M["rubber"],
       front=[(-2.15, -4.6, 1.0), (2.15, -4.6, 1.0), (2.15, 6.6, 1.0), (-2.15, 6.6, 1.0)], bevel=0.25)
    # --- neon: serpent coiled round the suppressor, glowing vents, accent lines
    snake_coil(33.6, 46.0, 2.9, 2.8, 0.85, 2.0, M["scale"])
    lathe("vent_glow", [(16.2, 1.25), (29.8, 1.25)], M["glow"], (0, 0, 2.9))
    hs("glow_upper", rect(-10.0, 1.0, 14.8, 1.18, 0.05), 4.06, M["glow"], bevel=0.0)
    hs("glow_mag", rect(8.2, -18.6, 8.45, -7.0), 2.55, M["glow"], bevel=0.0)
    hs("glow_butt", rect(-32.4, -3.8, -32.2, 5.6), 4.25, M["glow"], bevel=0.0)
    return join("SM_Wasp")

def ranger():
    """Carbine: chamfered upper with port and forward assist, hollow slotted handguard, curved mag,
    holo sight with a real window, ported brake, shaped adjustable stock."""
    global SC
    SC = 1.0
    AN, FU, FG = M["anod"], M["tan"], M["tan_grip"]
    accent("Ranger", (1.0, 0.1, 0.75))
    hs("upper", [(-11, 0, 0.3), (19, 0, 0.3), (19, 5.4, 0.5), (18, 6.0, 0.4), (-10.4, 6.0, 0.5), (-11, 5.3, 0.4)], 3.6, AN,
       front=[(-1.8, 0), (1.8, 0), (1.8, 4.4, 0.2), (1.3, 6.0, 0.3), (-1.3, 6.0, 0.3), (-1.8, 4.4, 0.2)],
       cuts=[(rect(1.0, 2.4, 9.0, 4.6, 0.35), "Y", -3, -1.3)], bevel=0.25)
    hs("bolt_carrier", rect(1.2, 2.5, 8.8, 4.5, 0.3), 2.9, M["bright"], bevel=0.06)
    hs("deflector", [(-1.5, 2.0, 0.3), (1.0, 2.0, 0.1), (1.0, 5.0, 0.2), (-0.5, 4.6, 0.6)], 1.0, AN, y=-1.9, bevel=0.15)
    lathe("fwd_assist", [(0, 0.6), (1.5, 0.6), (2.0, 0.8), (3.0, 0.8), (3.1, 0.62)], AN, (-3.3, -1.0, 4.1), axis="Y", seg=24)
    hs("charging", [(-13.0, 4.5, 0.3), (-10.5, 4.5, 0.1), (-10.5, 5.6, 0.1), (-13.0, 5.6, 0.3)], 4.8, AN,
       top=[(-13.4, -2.4, 0.5), (-12.0, -1.0), (-10.0, -1.0), (-10.0, 1.0), (-12.0, 1.0), (-13.4, 2.4, 0.5)], bevel=0.12)
    hs("lower", [(-11, 0.1, 0.2), (15, 0.1, 0.2), (15, -2.3, 0.6), (12.6, -4.4, 0.5), (4.2, -4.4, 0.4), (3.0, -2.8, 0.5),
                 (-8, -2.8, 0.6), (-11, -1.0, 0.6)], 3.4, AN,
       front=[(-1.7, -4.6), (1.7, -4.6), (1.7, 0.1), (-1.7, 0.1)], bevel=0.3)
    hs("magwell", [(4.2, -3.0, 0.2), (12.6, -3.0, 0.2), (12.6, -7.6, 0.8), (4.4, -7.6, 0.6)], 3.5, AN,
       top=[(3.8, -1.5, 0.5), (13.2, -1.8, 1.0), (13.2, 1.8, 1.0), (3.8, 1.5, 0.5)], bevel=0.3, seg=4)
    ribs = [([(5.5 + 0.55 * i, -16 + 2.8 * i), (14 + 0.9 * i, -17.2 + 2.8 * i), (14 + 0.9 * i, -16.7 + 2.8 * i), (5.5 + 0.55 * i, -15.5 + 2.8 * i)], "Y", -2, -1.1) for i in range(3)]
    hs("mag", [(4.9, -7.0, 0), (12.0, -7.0, 0), (13.0, -13.0, 4.0), (17.2, -23.0, 0.5), (10.4, -24.2, 0.5), (7.2, -13.8, 4.0)], 2.6, FU,
       cuts=ribs, bevel=0.22)
    hs("mag_base", [(10.0, -24.9, 0.45), (17.9, -23.6, 0.45), (17.5, -22.4, 0.2), (10.2, -23.6, 0.2)], 2.95, FU, bevel=0.14)
    hs("grip", [(-0.4, -2.6, 0.5), (-3.4, -13.0, 1.5), (-7.8, -12.6, 1.4), (-4.7, -2.6, 0.8)], 3.4, FG,
       top=[(-8.6, -1.0, 0.6), (-6.8, -1.7, 1.0), (-1.6, -1.7, 1.0), (0.4, -0.9, 0.6), (0.4, 0.9, 0.6), (-1.6, 1.7, 1.0), (-6.8, 1.7, 1.0), (-8.6, 1.0, 0.6)],
       bevel=0.5, seg=4)
    hs("guard", [(4.0, -2.8, 0.2), (4.0, -5.6, 0.7), (3.0, -6.1, 0.5), (-1.6, -5.4, 0.3), (-1.6, -4.7), (2.9, -5.2, 0.3), (3.2, -2.8)], 1.4, AN, bevel=0.2)
    hs("trigger", [(1.5, -2.7), (2.2, -2.7), (2.1, -3.8, 0.4), (1.6, -4.6, 0.2), (1.1, -4.3, 0.2), (1.6, -3.5, 0.3)], 0.65, M["steel"], bevel=0.08)
    lathe("selector", [(0, 0), (0, 0.6), (0.25, 0.6), (0.3, 0.42), (0.3, 0)], AN, (-4.6, -1.7, -1.0), axis="Y", seg=20)
    hs("sel_lever", [(-4.6, -1.3, 0.1), (-2.6, -0.6, 0.3), (-2.7, -0.2, 0.3), (-4.6, -0.6, 0.1)], 0.2, AN, y=-1.95, bevel=0.05)
    lathe("mag_release", [(0, 0), (0, 0.55), (0.2, 0.55), (0.25, 0.4), (0.25, 0)], AN, (13.2, -1.75, -1.6), axis="Y", seg=20)
    # hollow free-float handguard with M-LOK slots cut through
    slots = []
    for i in range(7):
        x = 21 + i * 4.2
        slots.append((chevron_pts(x, 2.9, 1.5, 1.4, 0.8), "Y", -4, 4))           # arrow-head vents pointing at the muzzle
        slots.append(([(x, -0.7, 0.2), (x + 2.2, -0.7, 0.2), (x + 2.9, 0.7, 0.2), (x + 0.7, 0.7, 0.2)], "Z", -2, 1))
    slots.append(([(-2.0, 0.0, 0.4), (2.0, 0.0, 0.4), (2.0, 5.4, 0.4), (-2.0, 5.4, 0.4)], "X", 19.2, 56))
    hs("handguard", [(18.5, -0.6, 0.15), (47.5, -0.6, 0.1), (54.0, 2.4, 0.15), (52.8, 6.0, 0.15), (18.5, 6.0, 0.2), (17.6, 2.6, 0.15)], 5.0, FU,
       front=[(-2.5, -0.6, 0.6), (2.5, -0.6, 0.6), (2.5, 4.6, 0.2), (1.9, 6.0, 0.15), (-1.9, 6.0, 0.15), (-2.5, 4.6, 0.2)],
       top=[(17.0, -2.5), (47.0, -2.5), (54.5, -1.4, 0.3), (54.5, 1.4, 0.3), (47.0, 2.5), (17.0, 2.5)],
       cuts=slots, bevel=0.14, seg=2)
    for i in range(2):  # swept gill fins near the nose
        for y in (-2.62, 2.62):
            hs("gill", [(44.5 + i * 2.6, 1.4, 0.05), (46.6 + i * 2.6, 1.4, 0.05), (48.6 + i * 2.6, 4.6, 0.05), (47.2 + i * 2.6, 4.6, 0.05)], 0.35, AN, y=y, bevel=0.05)
    rail(18.5, 51.5, 6.0, width=2.1)
    rail(-10.4, 18.6, 6.0, width=2.1)
    lathe("barrel", [(15, 0.95), (52, 0.95), (68, 0.85)], M["steel"], (0, 0, 3.0))
    hs("gas_block", rect(40, 1.7, 43, 4.3, 0.4), 2.6, M["steel"], front=[(-1.3, 1.7, 0.6), (1.3, 1.7, 0.6), (1.3, 4.3, 0.8), (-1.3, 4.3, 0.8)], bevel=0.1)
    lathe("gas_tube", [(18.5, 0.3), (40, 0.3)], M["steel"], (0, 0, 4.6))
    ports = [(rect(68.9 + i * 1.6, 2.0, 69.8 + i * 1.6, 4.0, 0.4), "Y", -3, 3) for i in range(3)]
    ports += [([(69.5, -0.3, 0.2), (70.3, -0.3, 0.2), (70.3, 0.3, 0.2), (69.5, 0.3, 0.2)], "Z", 3.5, 6)]
    lathe("brake", [(67.8, 0), (67.8, 1.0), (68.2, 1.3), (73.6, 1.3), (74.0, 1.05), (74.0, 0.5), (73.4, 0.5), (73.4, 0)], AN, (0, 0, 3.0), seg=40, cuts=ports)
    lathe("bore_in", [(68.2, 0.6), (73.5, 0.6)], M["bore"], (0, 0, 3.0))
    # buffer tube + adjustable stock with lightening cut and cheek weld
    btube = [(-11, 1.6)]
    for i in range(6):
        a = -14 - i * 2.4
        btube += [(a, 1.6), (a - 0.1, 1.45), (a - 0.6, 1.45), (a - 0.7, 1.6)]
    btube += [(-30, 1.6), (-30.2, 1.4)]
    lathe("buffer", btube, AN, (0, 0, 3.3), seg=40)
    hs("stock", [(-40, -8.0, 0.15), (-36, -6.6, 0.6), (-29, -2.8, 0.8), (-21, 0.2, 0.4), (-20.5, 5.2, 0.3),
                 (-23, 6.0, 0.4), (-31, 5.4, 1.0), (-38.5, 8.4, 0.1), (-40, 6.8, 0.2)], 4.0, FU,
       top=[(-41, -1.6, 0.3), (-30, -2.0, 0.6), (-20, -1.9, 0.3), (-20, 1.9, 0.3), (-30, 2.0, 0.6), (-41, 1.6, 0.3)],
       cuts=[([(-37.5, -4.8, 0.15), (-30.6, -1.4, 0.2), (-37.0, 2.6, 0.15)], "Y", -3, 3),
             ([(-29.5, 1.2, 0.1), (-23.6, 1.6, 0.1), (-22.6, 3.2, 0.1), (-28.4, 3.0, 0.1)], "Y", -3, -1.55)],
       bevel=0.2, seg=2)
    hs("stock_spine", [(-38.2, 7.9, 0.05), (-31.4, 5.6, 0.2), (-26.0, 6.2, 0.3), (-31.0, 6.6, 0.2), (-37.6, 9.0, 0.05)], 0.9, AN, bevel=0.1)
    hs("butt_pad", [(-41.5, -8.3, 0.3), (-39.6, -8.3, 0.2), (-39.6, 7.4, 0.2), (-41.5, 8.2, 0.3)], 4.3, M["rubber"],
       front=[(-2.15, -8.3, 1.0), (2.15, -8.3, 1.0), (2.15, 8.2, 1.0), (-2.15, 8.2, 1.0)], bevel=0.25)
    lathe("sling_loop", [(-0.7, 0.9), (0.7, 0.9)], M["steel"], (-37.2, 0, -5.6), axis="Y", seg=20, cuts=[(rect(-37.6, -6.0, -36.8, -5.2, 0.3), "Y", -2, 2)])
    # holographic sight with a real window
    hs("holo", [(-1.2, 6.95, 0.15), (10.0, 6.95, 0.15), (11.2, 12.9, 0.15), (4.6, 12.9, 0.3), (3.6, 9.2, 0.3), (-1.6, 8.6, 0.15)], 3.6, AN,
       front=[(-1.8, 6.9), (1.8, 6.9), (1.8, 11.6, 0.2), (1.0, 12.9, 0.15), (-1.0, 12.9, 0.15), (-1.8, 11.6, 0.2)],
       cuts=[([(-1.35, 9.0, 0.4), (1.35, 9.0, 0.4), (1.35, 12.2, 0.6), (-1.35, 12.2, 0.6)], "X", 3.0, 13)], bevel=0.15)
    hs("holo_glass", rect(8.6, 9.0, 8.7, 12.2), 2.8, M["glass"], bevel=0.0)
    for x in (0.3, 1.5):
        lathe("holo_btn", [(0, 0), (0, 0.4), (0.25, 0.4), (0.3, 0.3), (0.3, 0)], M["rubber"], (x, -1.8, 8.1), axis="Y", seg=16)
    hs("fsight", [(48.4, 6.9, 0.2), (50.6, 6.9, 0.2), (50.3, 7.9, 0.4), (48.7, 7.9, 0.4)], 1.8, AN, bevel=0.1)
    # --- neon: serpent coiled round the barrel, glowing M-LOK slots, reticle, accent lines
    snake_coil(55.0, 64.5, 3.0, 1.75, 0.8, 1.6, M["scale"])
    lathe("slot_glow", [(19.0, 1.7), (51.5, 1.7)], M["glow"], (0, 0, 2.7))
    lathe("reticle", [(0, 0), (0, 0.12), (0.05, 0.12), (0.05, 0)], M["glow"], (8.55, 0, 10.6), seg=16)
    tube("reticle_ring", [(8.55, 0.55 * math.cos(a), 10.6 + 0.55 * math.sin(a)) for a in [i * math.pi / 8 for i in range(17)]], 0.035, M["glow"], res=1)
    hs("glow_upper", rect(-10.5, 0.55, 18.5, 0.72, 0.05), 3.66, M["glow"], bevel=0.0)
    hs("glow_mag", [(7.1, -9.0), (7.4, -9.0), (10.9, -23.4), (10.6, -23.5)], 2.65, M["glow"], bevel=0.0)
    hs("glow_stock", [(-39.6, -6.0, 0.2), (-30.0, -1.4, 0.3), (-29.8, -1.1, 0.3), (-39.6, -5.6, 0.2)], 4.1, M["glow"], bevel=0.0)
    return join("SM_Ranger")

CLOSE = {"SM_Sidewinder": ((-0.01, -0.02, 0.02), (0.17, 0.02, 0.075)),
         "SM_Wasp": ((0.30, -0.04, -0.01), (0.53, 0.04, 0.07)),
         "SM_Ranger": ((0.49, -0.04, 0.0), (0.72, 0.04, 0.07))}
BUILDERS = {"sidewinder": sidewinder, "wasp": wasp, "ranger": ranger}

# ================================================================ render
def setup_bloom(sc):
    """Soft glow around the neon parts (compositor glare)."""
    try:
        ng = bpy.data.node_groups.new("Bloom", "CompositorNodeTree")
        ng.interface.new_socket("Image", in_out="OUTPUT", socket_type="NodeSocketColor")
        rl = ng.nodes.new("CompositorNodeRLayers")
        gl = ng.nodes.new("CompositorNodeGlare")
        out = ng.nodes.new("NodeGroupOutput")
        for nm, val in (("Type", "Bloom"), ("Quality", "High")):
            if nm in gl.inputs:
                try: gl.inputs[nm].default_value = val
                except Exception: pass
        for nm, val in (("Highlights Threshold", 1.2), ("Threshold", 1.2), ("Strength", 0.7), ("Size", 0.6)):
            if nm in gl.inputs:
                try: gl.inputs[nm].default_value = val
                except Exception: pass
        try: gl.glare_type = "BLOOM"
        except Exception: pass
        ng.links.new(rl.outputs["Image"], gl.inputs["Image"])
        ng.links.new(gl.outputs["Image"], out.inputs[0])
        sc.compositing_node_group = ng
        print("BLOOM ok", [i.name for i in gl.inputs])
    except Exception as e:
        print("BLOOM failed", e)

def setup_render():
    sc = bpy.context.scene
    setup_bloom(sc)
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 64
    sc.cycles.use_denoising = True
    sc.cycles.device = "CPU"
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        for kind in ("OPTIX", "CUDA", "HIP", "ONEAPI", "METAL"):
            try:
                prefs.compute_device_type = kind
            except TypeError:
                continue
            prefs.get_devices()
            gpus = [d for d in prefs.devices if d.type != "CPU"]
            if gpus:
                for d in prefs.devices: d.use = d.type != "CPU"
                sc.cycles.device = "GPU"
                break
    except Exception:
        pass
    sc.render.resolution_x, sc.render.resolution_y = 1500, 800
    w = bpy.data.worlds.new("Studio"); w.use_nodes = True
    nt = w.node_tree; bg = nt.nodes["Background"]
    hdr = bpy.utils.system_resource("DATAFILES", path=os.path.join("studiolights", "world", "studio.exr"))
    if hdr and os.path.exists(hdr):
        env = nt.nodes.new("ShaderNodeTexEnvironment"); env.image = bpy.data.images.load(hdr)
        nt.links.new(env.outputs["Color"], bg.inputs["Color"])
    bg.inputs["Strength"].default_value = 0.35
    sc.world = w
    try:
        sc.view_settings.view_transform = "AgX"; sc.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass

def add_light(name, loc, energy, size, col=(1, 1, 1), target=None):
    ld = bpy.data.lights.new(name, "AREA"); ld.energy, ld.size, ld.color = energy, size, col
    o = bpy.data.objects.new(name, ld); o.location = loc
    bpy.context.scene.collection.objects.link(o)
    o.rotation_euler = (V(target) - o.location).to_track_quat("-Z", "Y").to_euler()

def render_gun(ob, path, box=None):
    sc = bpy.context.scene
    for o in [o for o in bpy.data.objects if o.type in ("LIGHT", "CAMERA") or o.name.startswith("Backdrop")]:
        bpy.data.objects.remove(o)
    bb = [ob.matrix_world @ V(c) for c in ob.bound_box]
    lo = V((min(v.x for v in bb), min(v.y for v in bb), min(v.z for v in bb)))
    hi = V((max(v.x for v in bb), max(v.y for v in bb), max(v.z for v in bb)))
    if box: lo, hi = V(box[0]), V(box[1])
    c = (lo + hi) / 2
    L = max(hi.x - lo.x, (hi.z - lo.z) * 1.9)
    cd = bpy.data.cameras.new("Cam"); cd.lens = 70
    cam = bpy.data.objects.new("Cam", cd); sc.collection.objects.link(cam); sc.camera = cam
    cam.location = c + V((0.34, -1.0, 0.24)).normalized() * L * 2.35
    cam.rotation_euler = (c - cam.location).to_track_quat("-Z", "Y").to_euler()
    add_light("Key", c + V((0.4, -0.8, 1.0)) * L, 60 * L * L, L * 0.9, target=c)
    add_light("Fill", c + V((-0.9, -0.9, 0.2)) * L, 14 * L * L, L * 1.2, (0.85, 0.9, 1.0), target=c)
    add_light("Rim", c + V((-0.3, 1.0, 0.7)) * L, 70 * L * L, L * 0.6, (1.0, 0.92, 0.82), target=c)
    add_light("Strip", c + V((0.0, -0.5, 1.2)) * L, 25 * L * L, L * 0.25, target=c)
    me = bpy.data.meshes.new("Backdrop"); bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=L * 3); bm.to_mesh(me); bm.free()
    bd = bpy.data.objects.new("Backdrop", me)
    bd.location = c + V((0, L * 1.4, 0)); bd.rotation_euler = (math.radians(90), 0, 0)
    me.materials.append(pbr("M_Backdrop", (0.03, 0.032, 0.038), 0.0, 0.8))
    sc.collection.objects.link(bd)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)

# ================================================================ main
def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    make_materials()
    pick = [a for a in ARGS if a in BUILDERS] or list(BUILDERS)
    os.makedirs(EXPORT, exist_ok=True); os.makedirs(RENDERS, exist_ok=True)
    for k in pick:
        g = BUILDERS[k]()
        g.data.calc_loop_triangles()
        print("TRIS", g.name, len(g.data.loop_triangles))
        for o in bpy.data.objects: o.select_set(o == g)
        bpy.context.view_layer.objects.active = g
        bpy.ops.export_scene.gltf(filepath=os.path.join(EXPORT, g.name + ".glb"), use_selection=True, export_apply=True, export_yup=True)
    blend = os.path.join(HERE, "ZS_Gun_%s_Claude.blend" % pick[0].capitalize()) if len(pick) == 1 else os.path.join(HERE, "ZS_Guns_Claude.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend)
    if "render" in ARGS:
        setup_render()
        for o in [o for o in bpy.data.objects if o.name.startswith("SM_")]:
            if True:
                render_gun(o, os.path.join(RENDERS, o.name + ".png"))
                if o.name in CLOSE:
                    render_gun(o, os.path.join(RENDERS, o.name + "_closeup.png"), CLOSE[o.name])

main()
