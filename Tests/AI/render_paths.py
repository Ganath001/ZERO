"""Draws stillpoint.grid and stillpoint.paths (written by NavBrainTest) to stillpoint-ai.png.
Usage: python3 render_paths.py [folder with the two files]"""
import sys, os
from PIL import Image, ImageDraw
d = sys.argv[1] if len(sys.argv) > 1 else '.'
lines = open(os.path.join(d, 'stillpoint.grid')).read().split('\n')
W, H, minx, miny, cell = lines[0].split(); W, H = int(W), int(H); minx, miny, cell = float(minx), float(miny), float(cell)
S = 5  # pixels per cell
# Draw like the reference picture: world +X is up, +Y is right.
img = Image.new('RGB', (H * S, W * S), (24, 24, 28))
dr = ImageDraw.Draw(img)
colours = {'#': (60, 60, 66), 'x': (120, 105, 70), '.': (200, 196, 188)}
def px(x, y):  # world cm -> image pixel
    return ((y - miny) / cell * S, (W - (x - minx) / cell) * S)
for j in range(H):
    for i, c in enumerate(lines[1 + j]):
        X, Y = px(minx + i * cell, miny + j * cell)
        dr.rectangle([X, Y - S, X + S - 1, Y - 1], fill=colours[c])
style = {'PATH': ((220, 40, 60), 3), 'FLANK': ((40, 150, 255), 4)}
for ln in open(os.path.join(d, 'stillpoint.paths')):
    t = ln.split(); k = t[0]; v = list(map(float, t[1:]))
    pts = [px(v[i], v[i + 1]) for i in range(0, len(v), 2)]
    if k in style:
        dr.line(pts, fill=style[k][0], width=style[k][1])
        x, y = pts[0]; dr.ellipse([x - 7, y - 7, x + 7, y + 7], fill=style[k][0])
    elif k == 'COVER':
        x, y = pts[0]; dr.rectangle([x - 6, y - 6, x + 6, y + 6], outline=(40, 200, 90), width=3)
    elif k == 'THREAT':
        x, y = pts[0]; dr.ellipse([x - 9, y - 9, x + 9, y + 9], outline=(255, 200, 0), width=4)
dr.text((10, 10), 'red: sentinel routes to attacker spawn   blue: lurker flank out of sight of mid (yellow)   green: nearest cover', fill=(255, 255, 255))
dr.text((10, 24), 'light: walkable   brown: waist-high cover (blocks walking, not sight)   dark: walls / tall cover', fill=(255, 255, 255))
img.save(os.path.join(d, 'stillpoint-ai.png'))
print('wrote', os.path.join(d, 'stillpoint-ai.png'))
