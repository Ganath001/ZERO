"""Realistic material look-dev for the Gold Striker (Blender/Cycles, headless).

  blender -b GoldStriker.blend --python realistic_look.py -- --hdri studio.hdr --out DIR [--samples 128]

Replaces the flat MI_GoldStriker_* shaders with physically based ones: anodized black aluminium
with worn bright edges, brushed gold with anisotropic streaks, clear-coated carbon weave, smoked
transmissive polymer magazine, neon inside glass. Lit by a studio HDRI plus a key light.
Render-only look (Cycles nodes); once approved these get baked to textures for Unreal.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
HDRI = argv[argv.index("--hdri") + 1]
OUT = argv[argv.index("--out") + 1]
SAMPLES = int(argv[argv.index("--samples") + 1]) if "--samples" in argv else 128
os.makedirs(OUT, exist_ok=True)


def fresh(name):
    m = bpy.data.materials[name]
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(b.outputs[0], out.inputs["Surface"])
    return nt, b


def noise(nt, scale, detail=8, rough=0.6, stretch=None):
    tc = nt.nodes.new("ShaderNodeTexCoord")
    n = nt.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    n.inputs["Roughness"].default_value = rough
    if stretch:
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = stretch
        nt.links.new(tc.outputs["Object"], mp.inputs[0])
        nt.links.new(mp.outputs[0], n.inputs["Vector"])
    else:
        nt.links.new(tc.outputs["Object"], n.inputs["Vector"])
    return n


def maprange(nt, src, a, b, lo, hi):
    r = nt.nodes.new("ShaderNodeMapRange")
    r.inputs["From Min"].default_value = a
    r.inputs["From Max"].default_value = b
    r.inputs["To Min"].default_value = lo
    r.inputs["To Max"].default_value = hi
    nt.links.new(src, r.inputs["Value"])
    return r.outputs["Result"]


def bump(nt, height_out, strength, dist=0.0005):
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = strength
    bp.inputs["Distance"].default_value = dist
    nt.links.new(height_out, bp.inputs["Height"])
    return bp.outputs["Normal"]


def edge_mask(nt, radius=0.0012, lo=0.12, hi=0.3):
    """1 on sharp convex edges: bevel-rounded normal vs true normal, broken up by noise."""
    bv = nt.nodes.new("ShaderNodeBevel")
    bv.samples = 8
    bv.inputs["Radius"].default_value = radius
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    dot = nt.nodes.new("ShaderNodeVectorMath"); dot.operation = "DOT_PRODUCT"
    nt.links.new(bv.outputs[0], dot.inputs[0]); nt.links.new(geo.outputs["Normal"], dot.inputs[1])
    inv = maprange(nt, dot.outputs["Value"], 1.0, 0.9, 0.0, 1.0)
    n = noise(nt, 180, 10, 0.7)
    mul = nt.nodes.new("ShaderNodeMath"); mul.operation = "MULTIPLY"
    nt.links.new(inv, mul.inputs[0])
    nt.links.new(maprange(nt, n.outputs["Fac"], 0.35, 0.65, 0.0, 2.2), mul.inputs[1])
    return maprange(nt, mul.outputs[0], lo, hi, 0.0, 1.0)


def mix_col(nt, fac, a, b):
    mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = "RGBA"
    nt.links.new(fac, mx.inputs["Factor"])
    mx.inputs["A"].default_value = (*a, 1); mx.inputs["B"].default_value = (*b, 1)
    return mx.outputs["Result"]


def mix_val(nt, fac, a, b):
    mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = "FLOAT"
    nt.links.new(fac, mx.inputs["Factor"])
    mx.inputs["A"].default_value = a; mx.inputs["B"].default_value = b
    return mx.outputs["Result"]


# Anodized black aluminium, bare metal showing on worn edges.
nt, b = fresh("MI_GoldStriker_Black")
e = edge_mask(nt)
nt.links.new(mix_col(nt, e, (0.012, 0.012, 0.014), (0.55, 0.55, 0.57)), b.inputs["Base Color"])
nt.links.new(mix_val(nt, e, 0.75, 1.0), b.inputs["Metallic"])
grain = noise(nt, 900, 4, 0.5)
nt.links.new(maprange(nt, noise(nt, 14, 6, 0.6).outputs["Fac"], 0.3, 0.7, 0.30, 0.46), b.inputs["Roughness"])
nt.links.new(bump(nt, grain.outputs["Fac"], 0.06), b.inputs["Normal"])

# Brushed gold: streaks along the barrel axis, anisotropic, slightly darker in noise patches.
nt, b = fresh("MI_GoldStriker_Gold")
brush = noise(nt, 60, 12, 0.8, stretch=(0.02, 1.0, 1.0))
b.inputs["Base Color"].default_value = (1.0, 0.62, 0.16, 1)
b.inputs["Metallic"].default_value = 1.0
nt.links.new(maprange(nt, brush.outputs["Fac"], 0.3, 0.7, 0.08, 0.2), b.inputs["Roughness"])
b.inputs["Anisotropic"].default_value = 0.65
nt.links.new(bump(nt, brush.outputs["Fac"], 0.08), b.inputs["Normal"])

# Carbon: 2x2 twill weave under a glossy clear coat.
nt, b = fresh("MI_GoldStriker_Carbon")
tc = nt.nodes.new("ShaderNodeTexCoord")
wave1 = nt.nodes.new("ShaderNodeTexWave"); wave1.wave_type = "BANDS"; wave1.bands_direction = "DIAGONAL"
wave1.inputs["Scale"].default_value = 420; nt.links.new(tc.outputs["Object"], wave1.inputs["Vector"])
chk = nt.nodes.new("ShaderNodeTexChecker"); chk.inputs["Scale"].default_value = 560
nt.links.new(tc.outputs["Object"], chk.inputs["Vector"])
mulc = nt.nodes.new("ShaderNodeMath"); mulc.operation = "MULTIPLY"
nt.links.new(wave1.outputs["Fac"], mulc.inputs[0]); nt.links.new(chk.outputs["Fac"], mulc.inputs[1])
nt.links.new(mix_col(nt, mulc.outputs[0], (0.008, 0.008, 0.009), (0.045, 0.045, 0.05)), b.inputs["Base Color"])
b.inputs["Metallic"].default_value = 0.2
b.inputs["Roughness"].default_value = 0.45
b.inputs["Coat Weight"].default_value = 1.0
b.inputs["Coat Roughness"].default_value = 0.04
nt.links.new(bump(nt, mulc.outputs[0], 0.15), b.inputs["Normal"])

# Smoked polymer magazine: tinted transmission with faint scuffs.
nt, b = fresh("MI_GoldStriker_Smoke")
b.inputs["Base Color"].default_value = (0.26, 0.22, 0.30, 1)
b.inputs["Transmission Weight"].default_value = 0.85
b.inputs["IOR"].default_value = 1.49
nt.links.new(maprange(nt, noise(nt, 40, 8, 0.7).outputs["Fac"], 0.4, 0.75, 0.04, 0.18), b.inputs["Roughness"])

# Neon tubes: emissive core under a thin glossy glass skin.
for name, col in (("MI_GoldStriker_NeonGold", (1.0, 0.55, 0.12)), ("MI_GoldStriker_NeonPurple", (0.55, 0.12, 1.0))):
    nt, b = fresh(name)
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Emission Color"].default_value = (*col, 1)
    b.inputs["Emission Strength"].default_value = 3.5
    b.inputs["Roughness"].default_value = 0.08
    b.inputs["Coat Weight"].default_value = 1.0

# ---- Lighting and cameras ----------------------------------------------------------------
sc = bpy.context.scene
for o in [o for o in sc.objects if o.type in ("LIGHT", "CAMERA")]:
    bpy.data.objects.remove(o)
sc.render.engine = "CYCLES"
sc.cycles.samples = SAMPLES
sc.cycles.use_denoising = True
sc.render.resolution_x, sc.render.resolution_y = 1600, 900
sc.view_settings.view_transform = "AgX"
sc.view_settings.look = "AgX - Punchy"
w = bpy.data.worlds.new("HDRI"); sc.world = w; w.use_nodes = True
wn = w.node_tree
env = wn.nodes.new("ShaderNodeTexEnvironment"); env.image = bpy.data.images.load(HDRI)
bg = next(n for n in wn.nodes if n.type == "BACKGROUND")
bg.inputs["Strength"].default_value = 0.8
lp = wn.nodes.new("ShaderNodeLightPath")
mixw = wn.nodes.new("ShaderNodeMixShader")
dark = wn.nodes.new("ShaderNodeBackground"); dark.inputs[0].default_value = (0.012, 0.012, 0.014, 1)
wn.links.new(env.outputs["Color"], bg.inputs["Color"])
wn.links.new(lp.outputs["Is Camera Ray"], mixw.inputs[0])
wn.links.new(bg.outputs[0], mixw.inputs[1]); wn.links.new(dark.outputs[0], mixw.inputs[2])
wn.links.new(mixw.outputs[0], next(n for n in wn.nodes if n.type == "OUTPUT_WORLD").inputs[0])

gun = next(o for o in sc.objects if o.type == "MESH")
vs = [gun.matrix_world @ Vector(c) for c in gun.bound_box]
lo = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs)))
hi = Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
c = (lo + hi) / 2
L = hi.x - lo.x


def look(o, loc, tgt=None):
    tgt = c if tgt is None else Vector(tgt)
    o.location = loc
    o.rotation_euler = (tgt - Vector(loc)).to_track_quat("-Z", "Y").to_euler()


def light(name, off, power, size, col=(1, 1, 1)):
    ld = bpy.data.lights.new(name, "AREA"); ld.energy = power; ld.size = size; ld.color = col
    lo_ = bpy.data.objects.new(name, ld); sc.collection.objects.link(lo_); look(lo_, c + Vector(off))


# The gun's right side is -Y; the camera views the left side (+Y) like the concept art.
light("Key", (0.4, 1.0, 0.9), 60, 0.6, (1.0, 0.96, 0.9))
light("Rim", (-0.5, -0.9, 0.6), 45, 0.4, (0.75, 0.8, 1.0))
light("Strip", (0.0, 0.6, 1.2), 25, 1.6)


def cam(name, off, lens=50, tgt=None, fstop=None):
    cd = bpy.data.cameras.new(name); cd.lens = lens
    if fstop:
        cd.dof.use_dof = True; cd.dof.aperture_fstop = fstop
        cd.dof.focus_distance = (Vector(off)).length
    co = bpy.data.objects.new(name, cd); sc.collection.objects.link(co)
    look(co, c + Vector(off), tgt)
    return co


shots = (("real_hero.png", cam("Hero", (-0.55, 1.35, 0.3), 45, tgt=c + Vector((0.02, 0, -0.03)), fstop=8)),
         ("real_side.png", cam("Side", (0, 1.9, 0.0), 70)),
         ("real_closeup.png", cam("Close", (0.16, 0.42, 0.10), 50, tgt=c + Vector((0.02, 0, -0.03)), fstop=5.6)))
for nm, co in shots:
    sc.camera = co
    sc.render.filepath = os.path.join(OUT, nm)
    bpy.ops.render.render(write_still=True)
    print("[real] rendered", nm)
