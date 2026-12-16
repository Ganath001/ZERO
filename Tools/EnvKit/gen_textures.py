"""Generates the Stillpoint shelter kit's tileable PBR textures (all original, procedural).

    python Tools/EnvKit/gen_textures.py [--size 1024]

Writes Content/Environment/Kit/Source/Textures/T_<Set>_{BC,N,ORM}.png
  BC  base colour, sRGB
  N   normal map, DirectX convention (green down), which is what Unreal expects
  ORM linear: R ambient occlusion, G roughness, B metallic
Every map tiles seamlessly. Needs numpy, scipy and Pillow.
"""
import argparse
import os
import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Content", "Environment", "Kit", "Source", "Textures")
N = 1024
rng = np.random.default_rng(7)


# ---------- tileable building blocks ----------
def grid(n=None):
    n = n or N
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / n
    return x, y


def value_noise(cells, seed):
    """Periodic smooth value noise with `cells` lattice cells across the tile."""
    r = np.random.default_rng(seed).random((cells, cells)).astype(np.float32)
    x, y = grid()
    fx, fy = x * cells, y * cells
    ix, iy = np.floor(fx).astype(int), np.floor(fy).astype(int)
    tx, ty = fx - ix, fy - iy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    a = r[iy % cells, ix % cells]; b = r[iy % cells, (ix + 1) % cells]
    c = r[(iy + 1) % cells, ix % cells]; d = r[(iy + 1) % cells, (ix + 1) % cells]
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


def fbm(base, octaves, seed, gain=.5):
    out = np.zeros((N, N), np.float32); amp = 1; tot = 0
    for o in range(octaves):
        out += value_noise(base * 2 ** o, seed + o) * amp
        tot += amp; amp *= gain
    return out / tot


def blur(a, s):
    return ndimage.gaussian_filter(a, s, mode="wrap")


def norm01(a):
    lo, hi = a.min(), a.max()
    return (a - lo) / (hi - lo + 1e-6)


def voronoi(points):
    """Periodic Voronoi: returns (F1 distance, F2-F1 edge distance, cell id), in tile units."""
    x, y = grid()
    f1 = np.full((N, N), 9, np.float32); f2 = np.full((N, N), 9, np.float32)
    cid = np.zeros((N, N), np.int32)
    for i, (px, py) in enumerate(points):
        dx = np.abs(x - px); dx = np.minimum(dx, 1 - dx)
        dy = np.abs(y - py); dy = np.minimum(dy, 1 - dy)
        d = np.sqrt(dx * dx + dy * dy)
        closer = d < f1
        f2 = np.where(closer, f1, np.minimum(f2, d))
        cid = np.where(closer, i, cid)
        f1 = np.where(closer, d, f1)
    return f1, f2 - f1, cid


def jittered(cols, rows, jit, seed):
    r = np.random.default_rng(seed); pts = []
    for j in range(rows):
        for i in range(cols):
            pts.append(((i + .5 + (r.random() - .5) * jit) / cols % 1, (j + .5 + (r.random() - .5) * jit) / rows % 1))
    return pts


def per_cell(cid, count, seed, lo=0, hi=1):
    return (np.random.default_rng(seed).uniform(lo, hi, count).astype(np.float32))[cid]


def bricks(cols, rows, mortar, seed, offset=.5):
    """Running-bond layout. Returns (edge distance in tile units, brick id, local u, v)."""
    x, y = grid()
    row = np.floor(y * rows).astype(int)
    xs = x * cols + (row % 2) * offset
    col = np.floor(xs).astype(int)
    u, v = xs - col, y * rows - row
    ex = np.minimum(u, 1 - u) / cols; ey = np.minimum(v, 1 - v) / rows
    edge = np.minimum(ex, ey)
    bid = (row * 977 + (col % cols) * 131) % 65521
    return edge, bid, u, v


def normal_from_height(h, strength):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .5 * strength * N / 1024
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .5 * strength * N / 1024
    nz = np.ones_like(h)
    l = np.sqrt(gx * gx + gy * gy + 1)
    # DirectX: +Y points down the image, so green = +dh/dy.
    return np.stack([-gx / l, gy / l, nz / l], -1)


def ao_from_height(h, radius, power=1.):
    cav = np.clip((blur(h, radius) - h) * 6 + 1, 0, 1)
    return np.clip(1 - (1 - cav) * power, 0, 1) * 0 + np.clip(1 - np.maximum(blur(h, radius) - h, 0) * 8 * power, .2, 1)


def mix(a, b, t):
    t = t[..., None] if np.ndim(t) == 2 else t
    return a * (1 - t) + b * t


def col(hexv):
    return np.array([(hexv >> 16 & 255) / 255, (hexv >> 8 & 255) / 255, (hexv & 255) / 255], np.float32)


def save(name, bc, h, rough, metal, nstrength, ao=None, aorad=6):
    os.makedirs(OUT, exist_ok=True)
    ao = ao_from_height(h, aorad) if ao is None else ao
    bc = np.clip(bc * (.55 + .45 * ao[..., None]), 0, 1)
    nm = normal_from_height(h, nstrength)
    Image.fromarray((np.clip(bc, 0, 1) ** (1 / 1) * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, f"T_{name}_BC.png"), optimize=True)
    Image.fromarray(((nm * .5 + .5) * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, f"T_{name}_N.png"), optimize=True)
    metal = np.broadcast_to(np.float32(metal), h.shape) if np.ndim(metal) == 0 else metal
    rough = np.broadcast_to(np.float32(rough), h.shape) if np.ndim(rough) == 0 else rough
    orm = np.stack([ao, np.clip(rough, 0, 1), metal], -1)
    Image.fromarray((orm * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, f"T_{name}_ORM.png"), optimize=True)
    print("wrote", name)


# ---------- the sets ----------
def cobblestone():  # 2 m tile, rounded setts in a loose grid
    f1, edge, cid = voronoi(jittered(14, 14, .55, 11))
    stone = np.clip(edge * 14 * 1024 / N * N / 1024 / .055 * .055 * 14, 0, 1)
    stone = np.clip(edge / .012, 0, 1)
    dome = np.sqrt(np.clip(edge / .03, 0, 1))
    grain = fbm(32, 4, 20)
    h = dome * .8 + grain * .15 + per_cell(cid, 196, 3, 0, .1)
    mortar = 1 - stone
    tint = per_cell(cid, 196, 5)
    c1, c2, c3 = col(0xb9a68c), col(0x8f8577), col(0xc7b49a)
    bc = mix(mix(c1, c2, tint), c3, np.clip(tint * 2 - 1, 0, 1))
    bc = bc * (.85 + .3 * fbm(16, 4, 31))[..., None]
    bc = mix(bc, col(0x5e564c), mortar * .9)
    rough = .62 + .2 * mortar + .1 * grain - .12 * dome * (1 - mortar)
    save("Cobblestone", bc, h, rough, 0, 9)


def plaster():  # 2 m tile, warm painted render; tint in the material instance
    lo = fbm(4, 5, 40); fine = fbm(64, 3, 41)
    stain = np.clip((fbm(3, 4, 42) - .55) * 3, 0, 1)
    h = lo * .5 + fine * .12
    bc = col(0xeee2cd) * (.92 + .08 * lo)[..., None] * (.97 + .03 * fine)[..., None]
    bc = mix(bc, col(0xc8b393), stain * .35)
    # a few hairline cracks
    f1, edge, _ = voronoi(jittered(5, 5, .9, 43))
    crack = np.clip(1 - edge / .0025, 0, 1) * np.clip((fbm(6, 3, 44) - .6) * 6, 0, 1)
    h = h - crack * .15
    bc = mix(bc, col(0x9f8f7a), crack * .6)
    save("Plaster", bc, h, .82 + .1 * fine, 0, 3)


def brick():  # 2 m tile, 8 x 30 bricks
    edge, bid, u, v = bricks(8, 30, .1, 50)
    face = np.clip(edge / .0035, 0, 1)
    bev = np.sqrt(np.clip(edge / .006, 0, 1))
    r = np.random.default_rng(51).random(65521).astype(np.float32)
    tone = r[bid]
    grain = fbm(48, 4, 52)
    bc = mix(mix(col(0xb4643f), col(0x8e4a30), tone), col(0xc98a5a), np.clip(tone * 3 - 2.2, 0, 1))
    bc = bc * (.85 + .25 * grain)[..., None]
    bc = mix(bc, col(0xb7ab98), 1 - face)
    h = bev * .7 + grain * .2
    save("Brick", bc, h, .78 + .1 * (1 - face), 0, 8)


def rooftile():  # 2 m tile, terracotta barrel tiles, 8 across, 10 courses
    x, y = grid()
    cols, rows = 8, 10
    row = np.floor(y * rows).astype(int)
    xs = x * cols + (row % 2) * .5
    u = xs - np.floor(xs); v = y * rows - row
    barrel = np.sin(u * np.pi) ** .7
    lap = np.clip(v / .85, 0, 1) ** 1.5           # each course rises toward the next one's overlap
    shadow = np.clip((v - .85) / .15, 0, 1)
    h = barrel * .6 + lap * .4 - shadow * .5
    tid = (row * 31 + np.floor(xs).astype(int) % cols) % 997
    tone = np.random.default_rng(60).random(997).astype(np.float32)[tid]
    grain = fbm(40, 4, 61)
    bc = mix(col(0xc0603a), col(0x9c4528), tone) * (.85 + .25 * grain)[..., None]
    bc = mix(bc, col(0xd88a5c), np.clip(barrel - .8, 0, 1) * 1.5)
    lichen = np.clip((fbm(6, 4, 62) - .62) * 5, 0, 1) * (1 - barrel)
    bc = mix(bc, col(0x8a8a62), lichen * .5)
    save("RoofTile", bc, h, .7 + .15 * grain, 0, 10)


def concrete():  # 4 m tile, form panels
    edge, bid, u, v = bricks(2, 4, .1, 70, offset=0)
    seam = np.clip(1 - edge / .0012, 0, 1)
    lo = fbm(5, 5, 71); fine = fbm(96, 2, 72)
    pores = np.clip((fbm(256, 1, 73) - .8) * 5, 0, 1) * .6  # fine, low-contrast air holes
    tone = np.random.default_rng(74).random(65521).astype(np.float32)[bid]
    bc = col(0xb9b1a4) * (.9 + .1 * lo + .04 * tone)[..., None] * (.97 + .03 * fine)[..., None]
    bc = mix(bc, col(0x6d6a64), pores * .5 + seam * .5)
    h = lo * .3 + fine * .1 - pores * .06 - seam * .4
    save("Concrete", bc, h, .86 - .05 * lo, 0, 4)


def wood():  # 1 m tile, 6 planks
    x, y = grid()
    planks = 6
    p = np.floor(x * planks).astype(int); u = x * planks - p
    off = np.random.default_rng(80).random(planks)[p]
    warp = fbm(8, 3, 81)
    rings = np.sin((y * 9 + off * 7 + warp * 1.6 + u * .4) * np.pi * 6) * .5 + .5
    fibers = fbm(16, 4, 82)
    gap = np.clip(1 - np.minimum(u, 1 - u) * planks / .006 / planks * 1, 0, 1)
    gap = np.clip(1 - np.minimum(u, 1 - u) / .03, 0, 1)
    tone = np.random.default_rng(83).random(planks).astype(np.float32)[p]
    bc = mix(col(0x8a5a35), col(0x5e3b22), rings * .6 + tone * .3) * (.9 + .2 * fibers)[..., None]
    bc = mix(bc, col(0x2a1a10), gap)
    h = rings * .15 + fibers * .2 - gap * .8
    save("Wood", bc, h, .62 + .15 * rings, 0, 6)


def metal():  # 1 m tile, dark gunmetal panels, rivets, brushed
    edge, bid, u, v = bricks(2, 2, .1, 90, offset=0)
    seam = np.clip(1 - edge / .0025, 0, 1)
    x, y = grid()
    brushed = blur(np.random.default_rng(91).random((N, N)).astype(np.float32), (0.3, 14))
    # rivets near each panel corner
    ru = np.minimum(u, 1 - u) * 2; rv = np.minimum(v, 1 - v) * 2
    rv_ = (np.abs(ru * .5 - .04) ** 2 + np.abs(rv * .5 - .04) ** 2)
    rivet = np.clip(1 - np.sqrt(rv_) / .012, 0, 1)
    wear = np.clip((fbm(12, 4, 92) - .55) * 4, 0, 1) * np.clip(1 - edge / .02, 0, 1)
    bc = mix(col(0x2e3236), col(0x9aa0a6), wear)
    bc = bc * (.92 + .16 * norm01(brushed))[..., None]
    bc = mix(bc, col(0x121416), seam)
    h = -seam * .8 + rivet * .6 + brushed * .05
    rough = .42 + .2 * norm01(brushed) - .15 * wear
    metalm = .6 + .4 * wear
    save("MetalPanel", bc, h, rough, metalm, 6)


def limestone():  # 2 m tile, ashlar trim blocks
    edge, bid, u, v = bricks(3, 5, .1, 100)
    face = np.clip(edge / .002, 0, 1)
    chip = np.sqrt(np.clip(edge / .008, 0, 1))
    grain = fbm(24, 5, 101); fine = fbm(128, 2, 102)
    tone = np.random.default_rng(103).random(65521).astype(np.float32)[bid]
    bc = mix(col(0xe6d8bd), col(0xcdb894), tone * .7) * (.9 + .15 * grain)[..., None]
    bc = mix(bc, col(0x9d8f78), 1 - face)
    h = chip * .6 + grain * .2 + fine * .05
    save("Limestone", bc, h, .74 + .1 * fine, 0, 6)


def pavement():  # 4 m tile, big plaza slabs 4 x 4 with staggered rows
    edge, bid, u, v = bricks(4, 4, .1, 110, offset=.37)
    face = np.clip(edge / .0015, 0, 1)
    grain = fbm(20, 5, 111)
    tone = np.random.default_rng(112).random(65521).astype(np.float32)[bid]
    dirt = np.clip(1 - edge / .01, 0, 1)
    bc = mix(col(0xd0c2a6), col(0xb2a184), tone) * (.9 + .15 * grain)[..., None]
    bc = mix(bc, col(0x7d7262), dirt * .4)
    bc = mix(bc, col(0x4f483e), 1 - face)
    h = face * .4 + grain * .15
    save("Pavement", bc, h, .7 + .12 * dirt, 0, 5)


def foliage():  # 1 m tile, stylized leaf clumps for trees, hedges and planters
    f1, edge, cid = voronoi(jittered(16, 16, .9, 120))
    leaf = np.clip(1 - f1 / .045, 0, 1) ** .6
    tone = per_cell(cid, 256, 121)
    bc = mix(col(0x3d5a2a), col(0x6f8a3a), tone) * (.6 + .5 * leaf)[..., None]
    bc = mix(bc, col(0x9fb05a), np.clip(leaf - .85, 0, 1) * 3 * tone)
    h = leaf
    save("Foliage", bc, h, .7, 0, 6)


def tech():  # 1 m tile, pearl-white composite panels with crimson light seams (the futuristic layer)
    edge, bid, u, v = bricks(2, 4, .1, 130, offset=.5)
    seam = np.clip(1 - edge / .002, 0, 1)
    bev = np.sqrt(np.clip(edge / .01, 0, 1))
    grain = fbm(32, 3, 131)
    bc = col(0xece9e4) * (.96 + .04 * grain)[..., None]
    bc = mix(bc, col(0x1a1b1e), seam)
    h = bev * .6 + grain * .03
    save("TechPanel", bc, h, .28 + .1 * grain + .4 * seam, seam * .8, 8)
    # emissive mask for the seams (the material multiplies it by a crimson colour)
    Image.fromarray((np.clip(seam, 0, 1) * 255).astype(np.uint8)).save(os.path.join(OUT, "T_TechPanel_E.png"), optimize=True)



# ---------- Stillpoint shelter sets (retro bunker / fallout shelter) ----------
def chips(seed, scale=10, amount=.6):
    """Worn-paint mask: 1 where paint has chipped off."""
    return np.clip((fbm(scale, 5, seed) - amount) * 8, 0, 1)


def shelterwall():  # 2 m tile, painted poured concrete; the instance tints the paint (cream, teal, olive)
    lo = fbm(5, 5, 200); fine = fbm(96, 2, 201)
    pores = np.clip((fbm(256, 1, 202) - .8) * 5, 0, 1) * .6
    chip = chips(203, 9, .64)
    stain = np.clip((fbm(3, 4, 204) - .5) * 2.5, 0, 1)
    x, y = grid()
    drip = blur(np.random.default_rng(205).random((N, N)).astype(np.float32), (40, .6))
    drip = np.clip((norm01(drip) - .55) * 3, 0, 1) * y     # grime streaks running down
    paint = np.ones(3, np.float32) * (.93 + .07 * lo)[..., None] * (.97 + .03 * fine)[..., None]
    conc = col(0x8c877e) * (.85 + .2 * lo)[..., None]
    bc = mix(paint, conc, chip)
    bc = mix(bc, col(0x6a6257), np.clip(stain * .35 + drip * .4, 0, .7))
    h = lo * .3 + fine * .08 - pores * .05 + (1 - chip) * .25
    rough = .7 + .15 * chip + .05 * fine
    # BC here is near-white paint so the material Tint colours it; masked chips stay concrete grey.
    save("ShelterWall", bc, h, rough, 0, 4)
    Image.fromarray((np.clip(1 - chip, 0, 1) * 255).astype(np.uint8)).save(os.path.join(OUT, "T_ShelterWall_M.png"), optimize=True)


def cinderblock():  # 2 m tile, painted block wall, 5 blocks x 10 courses (40 x 20 cm)
    edge, bid, u, v = bricks(5, 10, .1, 210)
    face = np.clip(edge / .003, 0, 1)
    bev = np.sqrt(np.clip(edge / .006, 0, 1))
    pores = np.clip((fbm(160, 1, 211) - .8) * 5, 0, 1)
    lo = fbm(6, 4, 212); chip = chips(213, 12, .66)
    bc = np.ones(3, np.float32) * (.9 + .1 * lo)[..., None]
    bc = mix(bc, col(0x7d786f), chip)
    bc = mix(bc, col(0xa49d90), 1 - face)
    bc = mix(bc, col(0x5f5a52), pores * .35)
    h = bev * .6 - pores * .05 + lo * .1
    save("CinderBlock", bc, h, .8 + .1 * chip, 0, 7)
    Image.fromarray((np.clip((1 - chip) * face, 0, 1) * 255).astype(np.uint8)).save(os.path.join(OUT, "T_CinderBlock_M.png"), optimize=True)


def rivetsteel():  # 1 m tile, riveted painted steel plates with worn edges and rust bleed
    edge, bid, u, v = bricks(2, 2, .1, 220, offset=0)
    seam = np.clip(1 - edge / .002, 0, 1)
    x, y = grid()
    # rivet rows 4 cm in from every plate edge, every 10 cm
    gx = (x * 20) % 1; gy = (y * 20) % 1
    nearv = np.abs((x * 2) % 1 - .04) < .02; nearv |= np.abs((x * 2) % 1 - .96) < .02
    nearh = np.abs((y * 2) % 1 - .04) < .02; nearh |= np.abs((y * 2) % 1 - .96) < .02
    dxv = np.minimum(np.abs((x * 2) % 1 - .04), np.abs((x * 2) % 1 - .96)) / 2
    dyv = np.abs(gy - .5) / 20
    dxh = np.abs(gx - .5) / 20
    dyh = np.minimum(np.abs((y * 2) % 1 - .04), np.abs((y * 2) % 1 - .96)) / 2
    r1 = np.sqrt(dxv ** 2 + dyv ** 2); r2 = np.sqrt(dxh ** 2 + dyh ** 2)
    rivet = np.clip(1 - np.minimum(r1, r2) / .006, 0, 1) ** .5
    wear = np.clip((fbm(14, 4, 221) - .5) * 4, 0, 1) * np.clip(1 - edge / .015, 0, 1)
    wear = np.maximum(wear, rivet * .7)
    rustbleed = np.clip(blur((rivet > .2).astype(np.float32), (14, 1.5)) * 6, 0, 1)
    rustbleed = np.roll(rustbleed, int(N * .012), 0) * (fbm(20, 3, 222) * .8 + .2)
    lo = fbm(5, 4, 223)
    paint = np.ones(3, np.float32) * (.9 + .1 * lo)[..., None]
    bc = mix(paint, col(0x6b6e72), wear)
    bc = mix(bc, col(0x7a3e1c), np.clip(rustbleed, 0, .8))
    bc = mix(bc, col(0x1d1e20), seam)
    h = -seam * .8 + rivet * .9 + lo * .05
    rough = .55 + .2 * rustbleed - .2 * wear
    metalm = np.clip(wear, 0, 1)
    save("RivetSteel", bc, h, rough, metalm, 7)
    Image.fromarray((np.clip((1 - wear) * (1 - rustbleed * .8) * (1 - seam), 0, 1) * 255).astype(np.uint8)).save(os.path.join(OUT, "T_RivetSteel_M.png"), optimize=True)


def rust():  # 1 m tile, corroded bare steel for pipes, barrels, vault frame
    lo = fbm(6, 6, 230); fine = fbm(80, 3, 231)
    pits = np.clip((fbm(64, 2, 232) - .7) * 6, 0, 1)
    flake = np.clip((lo - .45) * 5, 0, 1)
    bc = mix(col(0x4a4c4f), col(0x8a4a22), flake)
    bc = mix(bc, col(0x5c2c14), pits * .7) * (.85 + .25 * fine)[..., None]
    h = flake * .3 + fine * .15 - pits * .4
    save("Rust", bc, h, .55 + .35 * flake, 1 - flake, 6)


def floortile():  # 2 m tile, worn 33 cm vinyl shelter tiles in a two-tone checker
    x, y = grid()
    n = 6
    i = np.floor(x * n).astype(int); j = np.floor(y * n).astype(int)
    u = x * n - i; v = y * n - j
    edge = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v)) / n
    seam = np.clip(1 - edge / .0015, 0, 1)
    check = ((i + j) % 2).astype(np.float32)
    tone = np.random.default_rng(240).random(n * n).astype(np.float32)[(j % n) * n + i % n]
    lo = fbm(4, 5, 241); fine = fbm(64, 3, 242)
    scuff = np.clip((fbm(10, 5, 243) - .55) * 3, 0, 1)
    bc = mix(col(0xc9bfa8), col(0x5d6b63), check) * (.92 + .08 * tone)[..., None] * (.95 + .08 * fine)[..., None]
    bc = mix(bc, col(0x6f6558), scuff * .45 + (1 - lo) * .1)
    bc = mix(bc, col(0x2b2925), seam)
    h = -seam * .7 + fine * .05 - scuff * .05
    save("FloorTile", bc, h, .45 + .3 * scuff + .1 * fine, 0, 4)


def hazard():  # 1 m tile, worn yellow/black diagonal stripes for door frames and edges
    x, y = grid()
    s = ((x + y) * 6) % 1 < .5
    chip = chips(250, 14, .6)
    lo = fbm(8, 4, 251)
    bc = np.where(s[..., None], col(0xd9a514), col(0x1b1b1b)) * (.85 + .2 * lo)[..., None]
    bc = mix(bc, col(0x77736b), chip)
    h = (1 - chip) * .3 + lo * .05
    save("Hazard", bc, h, .6 + .2 * chip, chip * .3, 4)



# ---------- research-facility sets (clean, premium) ----------
def panelclean():  # 2 m tile, clean composite wall panels (2 x 1 m) with recessed seams; tinted per look
    edge, bid, u, v = bricks(1, 2, .1, 300, offset=0)
    seam = np.clip(1 - edge / .0016, 0, 1)
    bev = np.sqrt(np.clip(edge / .006, 0, 1))
    lo = fbm(4, 4, 301); fine = fbm(128, 2, 302)
    smudge = np.clip((fbm(6, 4, 303) - .6) * 2, 0, 1)
    tone = np.random.default_rng(304).random(65521).astype(np.float32)[bid]
    bc = np.ones(3, np.float32) * (.94 + .04 * lo + .03 * tone)[..., None] * (.985 + .015 * fine)[..., None]
    bc = mix(bc, np.ones(3, np.float32) * .8, smudge * .15)
    bc = mix(bc, np.ones(3, np.float32) * .15, seam)
    h = bev * .5 + fine * .02
    mask = np.clip(1 - seam, 0, 1)
    save("PanelClean", bc, h, .38 + .08 * fine + .1 * smudge + .3 * seam, .0, 6)
    Image.fromarray((mask * 255).astype(np.uint8)).save(os.path.join(OUT, "T_PanelClean_M.png"), optimize=True)


def brushedmetal():  # 1 m tile, brushed titanium
    streak = blur(np.random.default_rng(310).random((N, N)).astype(np.float32), (0.4, 40))
    streak = norm01(streak)
    lo = fbm(5, 4, 311); fine = fbm(200, 1, 312)
    bc = np.ones(3, np.float32) * (.86 + .1 * streak + .03 * lo)[..., None]
    h = streak * .05 + fine * .01
    save("BrushedMetal", bc, h, .24 + .12 * streak + .05 * lo, 1.0, 2)


def floorplate():  # 2 m tile, large dark floor plates 1 m with fine anti-slip grain and bevelled joints
    edge, bid, u, v = bricks(2, 2, .1, 320, offset=0)
    seam = np.clip(1 - edge / .0015, 0, 1)
    bev = np.sqrt(np.clip(edge / .005, 0, 1))
    x, y = grid()
    dots = ((np.sin(x * N * np.pi / 8) * np.sin(y * N * np.pi / 8)) > .7).astype(np.float32)
    dots = blur(dots, .7)
    scuff = np.clip((fbm(8, 5, 321) - .55) * 2.5, 0, 1)
    tone = np.random.default_rng(322).random(65521).astype(np.float32)[bid]
    bc = np.ones(3, np.float32) * (.9 + .06 * tone)[..., None] * (1 - .06 * dots)[..., None]
    bc = mix(bc, np.ones(3, np.float32) * .1, seam)
    h = bev * .5 + dots * .12
    save("FloorPlate", bc, h, .42 + .15 * scuff - .1 * dots + .3 * seam, .55 * (1 - seam), 6)


SETS = [concrete, shelterwall, cinderblock, rivetsteel, floortile, panelclean, brushedmetal, floorplate, rust, wood, hazard]


if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("--size", type=int, default=1024); ap.add_argument("--only")
    a = ap.parse_args(); N = a.size
    for f in SETS:
        if not a.only or a.only in f.__name__:
            f()
