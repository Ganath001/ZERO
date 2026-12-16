"""Generates the Zero Strike effect textures (run once, outside Unreal; needs numpy + Pillow).

    python Tools/VFX/gen_textures.py

Writes PNGs to Content/VFX/Source. Tools/VFX/build_vfx.py imports them into /Game/VFX.

  T_ZS_Smoke       8x8 flipbook, 64 frames of a billowing puff with baked top-left lighting
                   (RGB = lit colour, A = density). Smoke grenades, impact dust, muzzle smoke.
  T_ZS_Muzzle      2x2 flipbook of muzzle-flash stars (RGB = colour ramp, A = intensity).
  T_ZS_Glow        soft round glow.
  T_ZS_Spark       hot round dot; stretched along its velocity it becomes a spark streak.
  T_ZS_BulletHole  bullet hole decal (RGB colour, A coverage) and T_ZS_BulletHole_N normal map.
  T_ZS_Shard       small angular chip silhouette (glass and armour fragments as sprites).
"""
import os
import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Content", "VFX", "Source")
rng = np.random.default_rng(1977)


def save(name, rgba):
    os.makedirs(OUT, exist_ok=True)
    a = np.clip(rgba * 255 + .5, 0, 255).astype(np.uint8)
    Image.fromarray(a, "RGBA" if a.shape[2] == 4 else "RGB").save(os.path.join(OUT, name + ".png"), optimize=True)
    print("wrote", name, a.shape)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- 3D value noise (periodic lattice)
LAT = 32
lattice = rng.random((LAT, LAT, LAT)).astype(np.float32)


def vnoise(x, y, z):
    xi, yi, zi = np.floor(x).astype(int), np.floor(y).astype(int), np.floor(z).astype(int)
    xf, yf, zf = x - xi, y - yi, z - zi
    u, v, w = [f * f * f * (f * (f * 6 - 15) + 10) for f in (xf, yf, zf)]
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                c = lattice[(xi + dx) % LAT, (yi + dy) % LAT, (zi + dz) % LAT]
                out = out + c * (u if dx else 1 - u) * (v if dy else 1 - v) * (w if dz else 1 - w)
    return out


def fbm(x, y, z, octaves=6, billow=False):
    s, amp, norm = 0, 1.0, 0
    for o in range(octaves):
        n = vnoise(x, y, z)
        if billow:
            n = 1 - abs(2 * n - 1)
        s = s + n * amp
        norm += amp
        x, y, z = x * 2.03 + 17.1, y * 2.03 + 3.7, z * 2.03 + 9.2
        amp *= .5
    return s / norm


# ---------------------------------------------------------------- smoke flipbook
def smoke(cell=256, cols=8, rows=8):
    n = cols * rows
    sheet = np.zeros((rows * cell, cols * cell, 4), np.float32)
    yy, xx = np.mgrid[0:cell, 0:cell].astype(np.float32)
    px = (xx + .5) / cell * 2 - 1
    py = (yy + .5) / cell * 2 - 1
    for f in range(n):
        t = f / (n - 1)
        r = .46 + .34 * t ** .6
        # Lumpy cauliflower outline: the radius is pushed in and out by big billows.
        lump = fbm(px * 2.3 + 2, (py + t * .3) * 2.3 + 5, t * .9, 5, billow=True)
        d = np.sqrt(px * px + py * py) / (r * (.72 + .55 * lump))
        thick = np.clip(1 - d * d, 0, 1) ** .8                      # soft sphere thickness
        # Two noise layers: big billows and fine detail, drifting up and curling as it ages.
        k = 2.4
        big = fbm(px * k + 4, (py + t * .35) * k + 7, t * 1.4, 5, billow=True)
        fine = fbm(px * 7 + 11, (py + t * .5) * 7, t * 2.3 + 5, 4)
        shape = thick * (.45 + .85 * big) * (.8 + .4 * fine)
        erosion = .06 + .34 * t ** 1.4
        dens = smoothstep(erosion, erosion + .65, shape) ** 1.15
        dens *= (1 - .55 * t ** 2)                                  # thins out at the end
        dens *= smoothstep(0, .08, t + .02) * .4 + .6              # first frames a touch lighter
        # Light from the upper left: march toward it through the density.
        occ = np.zeros_like(dens)
        for i in range(1, 7):
            occ += np.roll(np.roll(dens, 5 * i, axis=1), 7 * i, axis=0) * (1 - i / 8)
        light = np.exp(-occ * .7)
        rim = smoothstep(.0, .35, dens) * (1 - smoothstep(.35, .8, dens))  # bright thin edges
        shadow = np.array([.36, .375, .40])
        lit = np.array([.97, .965, .95])
        rgb = shadow + (lit - shadow) * (light[..., None] * .85 + .15 * rim[..., None])
        rgb *= (.82 + .18 * fine)[..., None]
        cy, cx = divmod(f, cols)
        sheet[cy * cell:(cy + 1) * cell, cx * cell:(cx + 1) * cell, :3] = rgb
        sheet[cy * cell:(cy + 1) * cell, cx * cell:(cx + 1) * cell, 3] = dens
    save("T_ZS_Smoke", sheet)


# ---------------------------------------------------------------- muzzle flash 2x2
def ramp(i):
    """Intensity 0..1 -> colour: deep orange, orange, yellow, white-hot."""
    stops = np.array([[0, .55, .12, .02], [.35, 1, .38, .06], [.65, 1, .78, .35], [1, 1, 1, .95]])
    out = np.zeros(i.shape + (3,), np.float32)
    for c in range(3):
        out[..., c] = np.interp(i, stops[:, 0], stops[:, c + 1])
    return out


def muzzle(cell=512):
    sheet = np.zeros((cell * 2, cell * 2, 4), np.float32)
    yy, xx = np.mgrid[0:cell, 0:cell].astype(np.float32)
    px = (xx + .5) / cell * 2 - 1
    py = (yy + .5) / cell * 2 - 1
    r = np.sqrt(px * px + py * py)
    th = np.arctan2(py, px)
    for v in range(4):
        prongs = [4, 5, 6, 5][v]
        off = rng.random() * np.pi
        petal = np.zeros_like(r)
        for p in range(prongs):
            a = off + p * 2 * np.pi / prongs + rng.normal(0, .15)
            width = rng.uniform(.16, .34)
            length = rng.uniform(.6, 1.0)
            da = np.angle(np.exp(1j * (th - a)))
            petal = np.maximum(petal, length * np.exp(-(da / width) ** 2))
        streak = .7 + .3 * fbm(th * 14 + v * 9, r * 3, v * 1.7, 3)
        body = np.exp(-r / (.10 + .55 * petal * streak)) + .5 * np.exp(-r / .16) * smoothstep(.98, .7, r)
        core = np.exp(-(r / .11) ** 2)
        inten = np.clip(body * .95 + core, 0, 1) * smoothstep(.97, .5, r)
        inten *= .8 + .2 * fbm(px * 8 + v, py * 8, 3.3 + v, 3)
        rgb = ramp(inten)
        cy, cx = divmod(v, 2)
        sheet[cy * cell:(cy + 1) * cell, cx * cell:(cx + 1) * cell, :3] = rgb
        sheet[cy * cell:(cy + 1) * cell, cx * cell:(cx + 1) * cell, 3] = np.clip(inten * 1.2, 0, 1)
    save("T_ZS_Muzzle", sheet)


def dots(size=128):
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    px = (xx + .5) / size * 2 - 1
    py = (yy + .5) / size * 2 - 1
    r = np.sqrt(px * px + py * py)
    glow = np.exp(-(r / .42) ** 2) * smoothstep(1, .8, r)
    img = np.ones((size, size, 4), np.float32)
    img[..., 3] = glow
    save("T_ZS_Glow", img)
    spark = np.clip(np.exp(-(r / .16) ** 2) + .35 * np.exp(-(r / .45) ** 2), 0, 1) * smoothstep(1, .75, r)
    img = np.ones((size, size, 4), np.float32)
    img[..., 3] = spark
    save("T_ZS_Spark", img)


def shard(size=128):
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    px = (xx + .5) / size * 2 - 1
    py = (yy + .5) / size * 2 - 1
    # Irregular polygon: intersection of half-planes.
    inside = np.ones_like(px, bool)
    for a in np.linspace(0, 2 * np.pi, 6, endpoint=False) + rng.normal(0, .3, 6):
        inside &= (px * np.cos(a) + py * np.sin(a)) < rng.uniform(.45, .85)
    edge = np.abs(px * .3 + py * .7)
    img = np.ones((size, size, 4), np.float32)
    img[..., :3] = (.75 + .25 * (1 - edge))[..., None]
    img[..., 3] = inside.astype(np.float32)
    save("T_ZS_Shard", img)


# ---------------------------------------------------------------- bullet hole decal
def bullet_hole(size=256):
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    px = (xx + .5) / size * 2 - 1
    py = (yy + .5) / size * 2 - 1
    r = np.sqrt(px * px + py * py)
    th = np.arctan2(py, px)
    wob = 1 + .18 * (fbm(np.cos(th) * 2 + 3, np.sin(th) * 2 + 3, 1.0, 4) - .5) * 2
    rr = r / wob
    hole = smoothstep(.15, .12, rr)
    rim = np.exp(-((rr - .19) / .05) ** 2) * (.6 + .4 * fbm(px * 14, py * 14, 2, 3))
    scorch = smoothstep(.62, .15, rr) * (.55 + .45 * fbm(px * 5 + 1, py * 5, 4, 4))
    cracks = np.zeros_like(r)
    for i in range(6):
        a = rng.uniform(0, 2 * np.pi)
        L = rng.uniform(.3, .6)
        da = np.angle(np.exp(1j * (th - a)))
        jag = da + .012 * np.sin(r * 55 + i * 2)
        w = .006 + .012 * (1 - r / L)
        cracks = np.maximum(cracks, np.exp(-(jag * r / w) ** 2) * smoothstep(L, L * .6, r) * (r > .12))
    height = -hole * 1.0 + rim * .45 - cracks * .3 - scorch * .05
    col = np.full(r.shape + (3,), .42, np.float32)
    col *= (1 - .75 * scorch)[..., None]
    col = col * (1 - hole[..., None]) + .015 * hole[..., None]
    col *= (1 - .6 * cracks)[..., None]
    col += (rim * .25)[..., None]
    alpha = np.clip(hole + .7 * cracks + .55 * scorch + .5 * rim, 0, 1)
    img = np.concatenate([col, alpha[..., None]], -1)
    save("T_ZS_BulletHole", img)
    gy, gx = np.gradient(height * 6)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    save("T_ZS_BulletHole_N", n * .5 + .5)


if __name__ == "__main__":
    dots()
    shard()
    bullet_hole()
    muzzle()
    smoke()
