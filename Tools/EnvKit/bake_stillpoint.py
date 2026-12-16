"""Bakes Stillpoint's architecture into modelled meshes, one per kit material.

    python Tools/EnvKit/bake_stillpoint.py

Reads the layout from Source/ZeroStrike/ZSStillpointLayout.h (the same data ZSArena.cpp
uses) and writes Content/Environment/Stillpoint/Source/SM_SP_<Look>.glb: walls with layered
concrete panels, graphite wainscot, titanium rails, reinforced pilasters, a curved cove into
the ceiling and a skirting; reinforced columns; ceiling ribs and ventilation ducts; rounded
cover; blast doors; observation windows; the site B reactor ring; the A checkpoint gate;
and the wall props. Everything is bevelled or rounded and shaded with area-weighted,
angle-limited normals. Collision is NOT baked: the game keeps its exact invisible boxes.

Placement of props, doors and windows mirrors ZSArena.cpp (Dress, VaultDoor, Windows): keep
the two in step. Re-run this after changing the layout, then re-import in the editor.
"""
import math
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from meshlib import Bake, rbox, cyl, lathe, torus, extrude  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Content", "Environment", "Stillpoint", "Source")
SRC = open(os.path.join(ROOT, "Source", "ZeroStrike", "ZSStillpointLayout.h")).read()

# Must match ZSBaked.h: the bounds every baked mesh is padded to.
ANCHOR_MIN = (-6000.0, -9000.0, -800.0)
ANCHOR_MAX = (7000.0, 8000.0, 1600.0)


def arr(name):
    m = re.search(r"\b" + name + r"\[\]=\{(.*?)\};", SRC, re.S)
    return [tuple(map(float, p)) for p in re.findall(r"\{([\d.]+),([\d.]+)\}", m.group(1))]


PX = 9.0; MC = (560, 470); WH = 600.0; WT = 100.0; PS = 150.0
OUTER = ["Outer", "RockBLink", "RockBTop", "RockEast", "RockSouthW", "RockSouthE"]
RUNS = ["RunAtkL", "RunAtkR", "RunAtkS", "RunDefN", "RunDefS", "RunDefE", "RunMid", "RunBLink", "RunADoorN", "RunADoorS"]
BLOCKS = [tuple(float(x or 0) for x in b) for b in re.findall(r"\{(\d+),(\d+),(\d+),(\d+),([\d.]+)f(?:,([\d.]+)f)?\}", SRC)]
ALARMS = arr("Alarms")
BREAKERS = [(157, 220), (600, 372), (1078, 600), (360, 697)]
BARRIER_ENDS = [(85, 575), (175, 575), (985, 450), (1065, 450)]
SPAWNS = [(128, 660), (1022, 355)]
VAULTS = [((125, 730), (1, 0), (0, 1), 0.0), ((1022, 265), (-1, 0), (0, -1), 180.0)]  # pixel, Out, Along, Yaw
# Observation windows (pixel centre on an Outer wall segment). Mirrored in ZSArena.cpp.
WINDOWS = [((800, 850), "lab"), ((315, 45), "reactor")]
WIN_W, WIN_Z0, WIN_Z1 = 500.0, 110.0, 400.0


def W(p):
    return (-(p[1] - MC[1]) * PX, (p[0] - MC[0]) * PX)


def P(w):
    return (w[1] / PX + MC[0], -w[0] / PX + MC[1])


def inpoly(p, poly):
    x, y = p; c = False; n = len(poly)
    for i in range(n):
        a, b = poly[i], poly[(i + 1) % n]
        if (a[1] > y) != (b[1] > y) and x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]:
            c = not c
    return c


def room_side(poly, i, inside):
    A, B = W(poly[i]), W(poly[(i + 1) % len(poly)])
    dx, dy = B[0] - A[0], B[1] - A[1]; L = math.hypot(dx, dy)
    r = (-dy / L, dx / L)
    pr = ((A[0] + B[0]) / 2 + r[0] * 150, (A[1] + B[1]) / 2 + r[1] * 150)
    return 1 if inpoly(P(pr), poly) == inside else -1


K = Bake()


def box(look, c, s, yaw=0.0, r=2.0, seg=2, rot=None):
    if r < 4 or min(s) < 12:
        seg = min(seg, 1)   # small bevels read fine as a single chamfer
    K.add(look, rbox(s[0], s[1], s[2], r, seg), c, rot or (0, yaw, 0))


class Seg:
    """A wall segment in world cm with a frame: along d, room side o (unit), yaw of o."""
    def __init__(self, A, B, side):
        self.A = np.array(A); self.B = np.array(B)
        v = self.B - self.A; self.L = float(np.linalg.norm(v)); self.d = v / self.L
        self.o = np.array([-self.d[1], self.d[0]]) * side
        self.yaw = math.degrees(math.atan2(self.d[1], self.d[0]))

    def at(self, t, out, z):
        p = self.A + self.d * t + self.o * out
        return (p[0], p[1], z)


# ---------- walls ----------
COVE = [(40 - 40 * math.cos(a), 40 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 10)] + [(0, 40)]
# cove profile in (out from face, up from z=560): from the wall face at 560 curving to 40 cm out at the ceiling


def wall_face(seg, rock, windows):
    """Everything on one room-facing side of a wall segment."""
    L = seg.L
    face = WT / 2
    # skirting: rounded graphite strip
    box("SteelGrey", seg.at(L / 2, face + 2, 7), (L, 5, 14), seg.yaw, 2, 2)
    # wainscot and its titanium rail
    def gaps(t0, t1):
        for (wt0, wt1) in windows:
            if t1 > wt0 - 20 and t0 < wt1 + 20:
                return True
        return False
    bays = max(1, round(L / 300)); bw = L / bays
    for k in range(bays):
        t0, t1 = k * bw, (k + 1) * bw
        if not rock and not gaps(t0, t1):
            box("WallBand", seg.at((t0 + t1) / 2, face + 2.5, 70), (bw - 14, 5, 106), seg.yaw, 2, 2)
            # layered concrete panels above the rail, with shadow-gap reveals
            box("WallPaint", seg.at((t0 + t1) / 2, face + 1.5, 330), (bw - 22, 3, 380), seg.yaw, 1.2, 1)
        elif rock and not gaps(t0, t1):
            # board-formed concrete: three horizontal raised boards per bay
            for z in (190, 320, 450):
                box("CinderBlock", seg.at((t0 + t1) / 2, face + 1.5, z), (bw - 18, 3, 118), seg.yaw, 1.2, 1)
    # rail and the thin teal accent under it (interrupted at windows)
    spans = [(0.0, L)]
    for (wt0, wt1) in windows:
        new = []
        for (a, b) in spans:
            if wt1 <= a or wt0 >= b:
                new.append((a, b)); continue
            if wt0 > a: new.append((a, wt0 - 30))
            if wt1 < b: new.append((wt1 + 30, b))
        spans = new
    for (a, b) in spans:
        if b - a < 20: continue
        box("Titanium", seg.at((a + b) / 2, face + 4, 128), (b - a, 8, 6), seg.yaw, 2.5, 2)
    # cove into the ceiling
    prof = [(y, z) for (y, z) in COVE]
    V, F = extrude(prof, L, pivot=len(prof) - 1)
    # local: x along, y out of face, z up; map to world
    # rotate so local +y points along seg.o
    R_yaw = math.degrees(math.atan2(seg.o[1], seg.o[0])) - 90
    K.add("WallPaint" if not rock else "CinderBlock", (V + np.array([-L / 2, face, 0]), F),
          seg.at(L / 2, 0, 560), (0, R_yaw, 0))
    # reinforced pilasters between bays
    for k in range(1, bays):
        t = k * bw
        if gaps(t - 30, t + 30):
            continue
        c = seg.at(t, face + 8, WH / 2)
        box("SteelGrey", c, (34, 16, WH - 40), seg.yaw, 5, 2)
        box("Titanium", seg.at(t, face + 13, WH / 2), (12, 10, WH - 60), seg.yaw, 3, 2)
        for z in (40, WH - 70):
            box("SteelGrey", seg.at(t, face + 12, z), (46, 10, 40), seg.yaw, 3, 2)


def wall_core(seg_world, rock, windows_t):
    """Concrete core of the segment (both faces), with openings for observation windows."""
    A, B = seg_world.A, seg_world.B; L = seg_world.L
    look = "CinderBlock" if rock else "WallPaint"
    cuts = sorted(windows_t)
    t = -WT / 2
    pieces = []
    for (w0, w1) in cuts:
        pieces.append((t, w0, 0, WH))
        pieces.append((w0, w1, 0, WIN_Z0))
        pieces.append((w0, w1, WIN_Z1, WH))
        t = w1
    pieces.append((t, L + WT / 2, 0, WH))
    for (t0, t1, z0, z1) in pieces:
        if t1 - t0 < 1: continue
        box(look, seg_world.at((t0 + t1) / 2, 0, (z0 + z1) / 2), (t1 - t0, WT, z1 - z0), seg_world.yaw, 1.5, 1)


def observation_room(seg, t, kind):
    """Glass window at the wall, a small lit room behind it (inside the rock)."""
    face = WT / 2
    c0 = WIN_W / 2
    # titanium frame around the opening
    for (dt, dz, sx, sz) in ((0, WIN_Z0 - 6, WIN_W + 36, 14), (0, WIN_Z1 + 6, WIN_W + 36, 14), (-c0 - 11, (WIN_Z0 + WIN_Z1) / 2, 22, WIN_Z1 - WIN_Z0 + 24), (c0 + 11, (WIN_Z0 + WIN_Z1) / 2, 22, WIN_Z1 - WIN_Z0 + 24)):
        box("Titanium", seg.at(t + dt, face + 5, dz), (sx, 14, sz), seg.yaw, 4, 2)
    box("LedTeal", seg.at(t, face + 4, WIN_Z0 - 15), (WIN_W, 3, 2), seg.yaw, .8, 1)
    # mullion and glass
    box("Titanium", seg.at(t, face - 10, (WIN_Z0 + WIN_Z1) / 2), (8, 8, WIN_Z1 - WIN_Z0), seg.yaw, 2, 1)
    box("Glass", seg.at(t, face - 12, (WIN_Z0 + WIN_Z1) / 2), (WIN_W, 2, WIN_Z1 - WIN_Z0), seg.yaw, .5, 1)
    # the room: floor, back wall, side walls, ceiling (behind the wall, -o side)
    depth = 380; wroom = WIN_W + 260
    back = -face - depth
    box("FloorPlate", seg.at(t, -face - depth / 2, WIN_Z0 - 10), (wroom, depth, 20), seg.yaw, 1, 1)
    box("Graphite", seg.at(t, back - 10, 260), (wroom, 20, 340), seg.yaw, 2, 1)
    for s in (-1, 1):
        box("Graphite", seg.at(t + s * (wroom / 2 + 10), -face - depth / 2, 260), (20, depth, 340), seg.yaw, 2, 1)
    box("ConcreteCeiling", seg.at(t, -face - depth / 2, 440), (wroom, depth, 20), seg.yaw, 1, 1)
    box("LedWarm", seg.at(t, -face - depth / 2, 428), (wroom - 120, 60, 3), seg.yaw, 1, 1)
    if kind == "lab":
        # benches with screens and sample cabinets
        for k in (-1, 0, 1):
            box("Titanium", seg.at(t + k * 190, back + 50, WIN_Z0 + 80), (150, 70, 6), seg.yaw, 2, 2)
            box("GraphiteDark", seg.at(t + k * 190, back + 50, WIN_Z0 + 40), (140, 60, 74), seg.yaw, 3, 2)
            box("Screen", seg.at(t + k * 190, back + 4, WIN_Z0 + 170), (110, 3, 62), seg.yaw, 1, 1)
            box("GraphiteDark", seg.at(t + k * 190, back + 2, WIN_Z0 + 170), (122, 4, 74), seg.yaw, 2, 1)
        for s in (-1, 1):
            box("Glass", seg.at(t + s * (wroom / 2 - 40), back + 60, WIN_Z0 + 110), (50, 50, 200), seg.yaw, 2, 1)
            box("LedTeal", seg.at(t + s * (wroom / 2 - 40), back + 60, WIN_Z0 + 212), (52, 52, 4), seg.yaw, 1, 1)
    else:
        # reactor control: a big glowing core pillar behind the glass
        c = seg.at(t, -face - depth * .55, 0)
        K.add("Titanium", lathe([(0, WIN_Z0), (90, WIN_Z0), (90, WIN_Z0 + 20), (70, WIN_Z0 + 30), (70, 420), (90, 430), (90, 440), (0, 440)], 40), c)
        K.add("LedTeal", cyl(110, 200, 40, 2), (c[0], c[1], 260))
        for z in (180, 260, 340):
            K.add("GraphiteDark", torus(60, 6, 40, 10), (c[0], c[1], z))
        box("Screen", seg.at(t - 230, back + 4, 250), (90, 3, 60), seg.yaw, 1, 1)
        box("Screen", seg.at(t + 230, back + 4, 250), (90, 3, 60), seg.yaw, 1, 1)


def column(c):
    x, y = c
    prof = [(0, 0), (80, 0), (80, 8), (72, 14), (66, 18), (62, 34), (62, 520), (66, 540), (76, 566), (82, 590), (82, 600), (0, 600)]
    K.add("ConcreteWarm", lathe(prof, 40), (x, y, 0))
    for z in (150, 420):
        K.add("SteelGrey", cyl(136, 10, 32, 2), (x, y, z))
    K.add("Hazard", cyl(134, 80, 40, 3), (x, y, 58))
    for k in range(4):
        a = math.radians(45 + 90 * k)
        box("Titanium", (x + math.cos(a) * 64, y + math.sin(a) * 64, 290), (12, 20, 480), math.degrees(a), 4, 1)
        for z in (60, 520):
            box("SteelGrey", (x + math.cos(a) * 66, y + math.sin(a) * 66, z), (16, 30, 40), math.degrees(a), 3, 1)


def walls():
    polys = [arr(n) for n in OUTER]
    win_world = [(W(p), kind) for (p, kind) in WINDOWS]
    for wi, poly in enumerate(polys):
        rock = wi > 0
        for i in range(len(poly)):
            A, B = W(poly[i]), W(poly[(i + 1) % len(poly)])
            if math.hypot(B[0] - A[0], B[1] - A[1]) < 1: continue
            side = room_side(poly, i, wi == 0)
            seg = Seg(A, B, side)
            # windows on this segment
            wins, kinds = [], []
            for (wc, kind) in win_world:
                rel = np.array(wc) - seg.A
                t = rel @ seg.d; off = abs(rel @ np.array([-seg.d[1], seg.d[0]]))
                if off < 5 and 0 < t < seg.L:
                    wins.append((t - WIN_W / 2, t + WIN_W / 2)); kinds.append((t, kind))
            wall_core(seg, rock, wins)
            wall_face(seg, rock, wins)
            for (t, kind) in kinds:
                observation_room(seg, t, kind)
        for p in poly:
            column(W(p))
    for n in RUNS:
        poly = arr(n)
        for i in range(len(poly) - 1):
            A, B = W(poly[i]), W(poly[i + 1])
            for side in (1, -1):
                seg = Seg(A, B, side)
                if side == 1:
                    wall_core(seg, False, [])
                wall_face(seg, False, [])
        for p in poly:
            column(W(p))


# ---------- floor, ceiling, ventilation ----------
def floor_ceiling():
    lo, hi = W((30, 870)), W((1100, 30))
    mid = ((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2); sp = (hi[0] - lo[0], hi[1] - lo[1])
    box("ConcreteFloor", (mid[0], mid[1], -25), (sp[0], sp[1], 50), 0, 0, 0)
    box("ConcreteCeiling", (mid[0], mid[1], WH + 25), (sp[0], sp[1], 50), 0, 0, 0)

    def plates(l, t, r, b):
        c = W(((l + r) / 2, (t + b) / 2))
        box("FloorTile", (c[0], c[1], .4), ((b - t) * PX, (r - l) * PX, 1.2), 0, .5, 1)
    plates(285, 70, 440, 305); plates(240, 105, 490, 260)
    plates(745, 625, 900, 850); plates(710, 680, 955, 800)
    for s in SPAWNS:
        c = W(s); box("FloorTile", (c[0], c[1], .45), (1000, 1000, 1.3), 0, .5, 1)
    # coffered ceiling: riveted steel ribs across X every 5 m and lighter concrete cross ribs
    x = lo[0]
    while x <= hi[0]:
        box("SteelGrey", (x, mid[1], WH - 15), (36, sp[1], 30), 0, 6, 2)
        x += 500
    y = lo[1]
    while y <= hi[1]:
        box("ConcreteCeiling", (mid[0], y, WH - 8), (sp[0], 24, 16), 0, 5, 2)
        y += 500


def pipes():
    """Only a few accent pipes: one rusty pipe on every other long outer-wall segment."""
    poly = arr("Outer")
    for i in range(len(poly)):
        A, B = W(poly[i]), W(poly[(i + 1) % len(poly)])
        L = math.hypot(B[0] - A[0], B[1] - A[1])
        if L < 1500 or i % 2: continue
        seg = Seg(A, B, room_side(poly, i, True))
        off, h, d = WT / 2 + 18, 505, 20
        K.add("Rust", cyl(d, L - 300, 20, 0), seg.at(L / 2, off, h), (90, seg.yaw, 0))
        t = 250
        while t < L - 250:
            box("SteelGrey", seg.at(t, off, h), (8, d + 8, d + 8), seg.yaw, 2, 1)
            t += 400


# ---------- cover ----------
def crate(c, s, z0=0):
    """Wooden supply crate with steel corner posts and a strap; s = (x, y, height), base at z0."""
    box("Wood", (c[0], c[1], z0 + s[2] / 2), (s[0] - 4, s[1] - 4, s[2]), 0, 5, 2)
    for q in range(4):
        box("SteelGrey", (c[0] + (1 if q & 1 else -1) * (s[0] / 2 - 7), c[1] + (1 if q & 2 else -1) * (s[1] / 2 - 7), z0 + s[2] / 2), (16, 16, s[2] + 2), 0, 6, 2)
    box("SteelGrey", (c[0], c[1], z0 + s[2] * .5), (s[0] + 1, s[1] + 1, 10), 0, 3, 1)


def cover():
    for k, (l, t, r, b, h, top) in enumerate(BLOCKS):
        c = W(((l + r) / 2, (t + b) / 2)); s = ((b - t) * PX, (r - l) * PX, h * 100); lg = max(s[0], s[1])
        if lg <= 320:
            if h >= 2:   # tall sight blocker: two crates stacked, the top one a bit smaller
                crate(c, (s[0], s[1], s[2] / 2))
                crate(c, (s[0] - 20, s[1] - 20, s[2] / 2), s[2] / 2)
            else:
                crate(c, s)
        elif lg <= 600:  # rounded steel locker block with a lid
            box(("SteelBlue", "SteelMint", "SteelYellow")[k % 3], (c[0], c[1], s[2] / 2 - 2), (s[0], s[1], s[2] - 4), 0, 18, 3)
            box("SteelGrey", (c[0], c[1], s[2] - 3), (s[0] + 4, s[1] + 4, 8), 0, 4, 2)
            box("Hazard", (c[0], c[1], 10), (s[0] + 3, s[1] + 3, 20), 0, 6, 2)
        else:  # sculpted concrete barrier
            box("ConcreteWarm", (c[0], c[1], s[2] / 2), s, 0, 40, 3)
            box("Hazard", (c[0], c[1], s[2] - 12), (s[0] + 3, s[1] + 3, 22), 0, 30, 2)
        if top:  # crate stacked on the left/top half for the jump-up peek (matches ZSArena)
            ax = s[0] >= s[1]
            ts = (s[0] / 2 if ax else s[0], s[1] if ax else s[1] / 2, top * 100)
            crate((c[0] + (s[0] / 4 if ax else 0), c[1] - (0 if ax else s[1] / 4)), (ts[0] - 10, ts[1] - 10, ts[2]), s[2])


# ---------- doors, landmarks ----------
def blast_door(px, out, along, yaw):
    """Round shelter vault door set into the spawn's back wall (modelled, bevelled)."""
    f = W(px); o = np.array(out, float); a = np.array(along, float)
    face = np.array(f) + o * (WT / 2)
    at = lambda A, O, Z: (face[0] + a[0] * A + o[0] * O, face[1] + a[1] * A + o[1] * O, Z)
    door = "SteelYellow" if out[0] > 0 else "SteelBlue"
    ax = (90, yaw, 0)   # lathe axis (Z) laid along Out
    Z = 235
    # frame: a thick rusted ring with a rounded lip
    K.add("Rust", lathe([(205, -2), (250, -2), (262, 6), (262, 14), (250, 20), (205, 20), (200, 10)], 64), at(0, 0, Z), ax)
    K.add("SteelGrey", torus(212, 8, 64, 10), at(0, 20, Z), ax)
    # the door: a domed, bevelled disc
    K.add(door, lathe([(0, 0), (196, 0), (196, 18), (190, 26), (150, 32), (0, 36)], 64), at(0, 4, Z), ax)
    K.add("SteelGrey", lathe([(0, 0), (58, 0), (58, 10), (48, 20), (20, 26), (0, 27)], 40), at(0, 38, Z), ax)
    for k in range(3):
        K.add("SteelGrey", rbox(10, 290, 18, 4, 2), at(0, 44, Z), (0, yaw, k * 60))
    for k in range(12):
        ang = math.radians(k * 30)
        K.add("SteelGrey", cyl(22, 12, 16, 3), at(math.cos(ang) * 168, 40, Z + math.sin(ang) * 168), ax)
    for h in (-110, 110):
        box("SteelGrey", at(236, 24, Z + h), (40, 44, 62), yaw, 8, 2)
        K.add("Rust", cyl(20, 80, 20, 3), at(236, 30, Z + h), (0, 0, 0))
    box("Hazard", at(0, 14, 4), (28, 480, 8), yaw, 3, 1)


def reactor_ring():
    c = W((368, 195))
    K.add("GraphiteDark", torus(260, 18, 64, 14), (c[0], c[1], 500))
    K.add("LedTeal", torus(238, 5, 64, 8), (c[0], c[1], 500))
    K.add("Titanium", torus(282, 6, 64, 8), (c[0], c[1], 500))
    K.add("Titanium", lathe([(0, 470), (40, 470), (64, 480), (70, 500), (70, 600), (0, 600)], 40), (c[0], c[1], 0))
    K.add("LedTeal", cyl(142, 6, 40, 0), (c[0], c[1], 520))
    for k in range(6):
        ang = math.radians(k * 60)
        p = (c[0] + math.cos(ang) * 260, c[1] + math.sin(ang) * 260)
        K.add("Titanium", cyl(8, 90, 12, 0), (p[0], p[1], 555))
        box("GraphiteDark", (c[0] + math.cos(ang) * 150, c[1] + math.sin(ang) * 150, 505), (220, 14, 10), math.degrees(ang), 4, 2)


def checkpoint():
    a, b = W((690, 710)), W((690, 770))
    m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2); L = math.hypot(b[0] - a[0], b[1] - a[1])
    yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    box("GraphiteDark", (m[0], m[1], 505), (L + 120, 70, 60), yaw, 12, 3)
    box("Titanium", (m[0], m[1], 470), (L + 60, 40, 10), yaw, 4, 2)
    box("LedTeal", (m[0], m[1], 464), (L, 12, 2), yaw, 1, 1)
    for s in (-1, 1):
        p = (m[0] + (b[0] - a[0]) / L * s * (L / 2 - 12), m[1] + (b[1] - a[1]) / L * s * (L / 2 - 12))
        box("LedTeal", (p[0], p[1], 250), (10, 10, 300), yaw, 3, 2)


# ---------- wall props (mirror ZSArena.cpp Dress) ----------
class Spot:
    def __init__(s, face, along, out, yaw):
        s.f, s.a, s.o, s.yaw = face, along, out, yaw

    def at(s, A, O, Z):
        return (s.f[0] + s.a[0] * A + s.o[0] * O, s.f[1] + s.a[1] * A + s.o[1] * O, Z)


def lockers(s, n=3):
    for k in range(n):
        A = (k - (n - 1) * .5) * 52
        box("SteelMint", s.at(A, 15, 99), (30, 50, 182), s.yaw, 3, 2)
        for v in range(3):
            box("GraphiteDark", s.at(A, 30.5, 170 - v * 7), (2, 30, 3), s.yaw, .8, 1)
        box("Titanium", s.at(A + 17, 32, 110), (3, 3, 26), s.yaw, 1.4, 1)
    box("SteelGrey", s.at(0, 16, 4), (32, n * 52 + 4, 8), s.yaw, 2, 2)


def console(s):
    box("SteelGrey", s.at(0, 14, 58), (28, 140, 116), s.yaw, 4, 2)
    K.add("SteelMint", rbox(26, 140, 8, 3, 2), s.at(0, 20, 121), (-20, s.yaw, 0))
    box("SteelMint", s.at(0, 16, 168), (30, 70, 52), s.yaw, 6, 2)
    box("Screen", s.at(0, 31.5, 170), (2, 58, 38), s.yaw, .8, 1)


def canisters(s, seed):
    n = 2 + seed % 2
    for k in range(n):
        c = s.at((k - (n - 1) * .5) * 56, 27, 0)
        body = ("SteelBlue", "Rust", "SteelYellow")[(seed + k) % 3]
        K.add(body, lathe([(0, 0), (23, 0), (25, 2), (25, 86), (23, 90), (0, 90)], 28), c)
        for z in (28, 62):
            K.add("SteelGrey", torus(25.5, 2, 28, 6), (c[0], c[1], z))
        K.add("SteelGrey", torus(23.5, 1.5, 28, 6), (c[0], c[1], 89))


def rack(s, seed):
    for A in (-92, 92):
        for O in (3, 29):
            box("SteelGrey", s.at(A, O, 100), (5, 5, 200), s.yaw, 2, 1)
    for L in range(3):
        Z = 40 + L * 60
        box("Wood", s.at(0, 16, Z), (30, 188, 4), s.yaw, 1.5, 1)
        for k in range(3):
            H = (seed * 7 + L * 5 + k * 3) % 5
            if H == 0: continue
            w, ht = 24 + H * 3, 18 + H * 4
            box("Wood" if H % 2 else "SteelBlue", s.at(-60 + k * 60 + (H - 2) * 4, 15, Z + 2 + ht / 2), (24, w, ht), s.yaw + (H - 2) * 4, 3, 2)


def dress():
    polys = [arr(n) for n in OUTER]
    keep = [W(a) for a in ALARMS] + [W(p) for p in BREAKERS + BARRIER_ENDS + SPAWNS] + [W(v[0]) for v in VAULTS] + [W(w[0]) for w in WINDOWS]
    for wi in range(6):
        poly = polys[wi]
        for i in range(len(poly)):
            A, B = W(poly[i]), W(poly[(i + 1) % len(poly)]); dx, dy = B[0] - A[0], B[1] - A[1]; L = math.hypot(dx, dy)
            if L < 900: continue
            d = (dx / L, dy / L); sd = room_side(poly, i, wi == 0); o = (-d[1] * sd, d[0] * sd); t = 380.0
            while t < L - 380:
                face = (A[0] + d[0] * t + o[0] * WT / 2, A[1] + d[1] * t + o[1] * WT / 2)
                if all((k[0] - face[0]) ** 2 + (k[1] - face[1]) ** 2 >= 450 ** 2 for k in keep):
                    s = Spot(face, d, o, math.degrees(math.atan2(o[1], o[0])))
                    H = (wi * 131 + i * 37 + int(t) // 7) % 7
                    if H in (0, 4): lockers(s)
                    elif H == 1: console(s)
                    elif H in (2, 5): canisters(s, H + i)
                    elif H == 3: rack(s, i + wi)
                t += 720


def main():
    os.makedirs(OUT, exist_ok=True)
    floor_ceiling(); walls(); pipes(); cover(); dress()
    for v in VAULTS:
        blast_door(*v)
    reactor_ring(); checkpoint()
    for f in os.listdir(OUT):
        if f.startswith("SM_SP_") and f.endswith(".glb"):
            os.remove(os.path.join(OUT, f))
    total = 0
    for look in sorted(K.parts):
        n = K.export(look, os.path.join(OUT, "SM_SP_%s.glb" % look), (ANCHOR_MIN, ANCHOR_MAX))
        total += n
        print("%-16s %8d tris" % (look, n))
    print("total", total, "tris")


if __name__ == "__main__":
    main()
