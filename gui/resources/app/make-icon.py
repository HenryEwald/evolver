#!/usr/bin/env python3
"""Generate the Surface Evolver application icon.

A catenoid, the classic minimal surface: its left half is the coarse
triangulated mesh the Evolver starts from and its right half the smooth
surface it evolves to, split by a yellow line and outlined in white.

    python3 make-icon.py            # writes evolver.svg beside this script
    python3 make-icon.py --ico      # also evolver.ico from PNG renders

--ico needs Pillow and PNG renders of evolver.svg named png/<size>.png
(16 24 32 48 64 128 256). Use a renderer with transparency and SVG clip-path
support so the coarse mesh stays on the left, e.g.
    for s in 16 24 32 48 64 128 256; do rsvg-convert -w $s -h $s evolver.svg -o png/$s.png; done
"""
import math, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SIZES = [16, 24, 32, 48, 64, 128, 256]

def norm(v):
    l = math.sqrt(sum(c * c for c in v)); return [c / l for c in v]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def sub(a, b): return [a[i] - b[i] for i in range(3)]
def dot(a, b): return sum(a[i] * b[i] for i in range(3))
def lerp(a, b, t): return '#%02x%02x%02x' % tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))

LIGHT = norm([-0.55, 0.65, 0.9])
OUT_DARK, OUT_LIT = (28, 78, 190), (150, 215, 255)     # outside of the film
IN_DARK, IN_LIT = (40, 30, 100), (150, 120, 235)       # inside, seen through the top
# Fill the badge at taskbar sizes while leaving room for the outline.
SCALE, CX, CY = 210, 256, 256
C, VMAX = 0.5, 0.7                                      # r = C cosh(v / C), |v| <= VMAX

def point(u, v):
    x, y, z = C * math.cosh(v / C) * math.cos(u), v, C * math.cosh(v / C) * math.sin(u)
    ax, ay = 0.42, 0.20                                # tilt so the inside shows
    y, z = y * math.cos(ax) - z * math.sin(ax), y * math.sin(ax) + z * math.cos(ax)
    x, z = x * math.cos(ay) + z * math.sin(ay), -x * math.sin(ay) + z * math.cos(ay)
    return [x, y, z]

def patches(n, m, split=True):
    """The surface as triangles (split) or as quads, sorted far to near."""
    v = lambda j: -VMAX + 2 * VMAX * j / m
    u = lambda i: 2 * math.pi * i / n
    out = []
    for i in range(n):
        for j in range(m):
            a, b, c, d = point(u(i), v(j)), point(u(i+1), v(j)), point(u(i+1), v(j+1)), point(u(i), v(j+1))
            if not split: out.append([a, b, c, d])
            else: out += [[a, b, c], [a, c, d]] if (i + j) % 2 else [[a, b, d], [b, c, d]]
    return sorted(out, key=lambda t: sum(p[2] for p in t) / len(t))

def colour(t):
    n = norm(cross(sub(t[1], t[0]), sub(t[2], t[0])))
    outside = n[2] < 0          # this winding points the outward normal away from +z
    if outside: n = [-c for c in n]
    k = max(0.0, dot(n, LIGHT)) ** 0.8
    return lerp(OUT_DARK, OUT_LIT, k) if outside else lerp(IN_DARK, IN_LIT, k)

def pts(t): return ' '.join(f'{CX + SCALE * p[0]:.1f},{CY - SCALE * p[1]:.1f}' for p in t)

def svg():
    smooth, outline, coarse = patches(96, 32, False), patches(48, 16, False), patches(16, 6)
    o = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512">',
         '<defs><linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">'
         '<stop offset="0" stop-color="#2b3340"/><stop offset="1" stop-color="#14171d"/></linearGradient>'
         f'<clipPath id="left"><rect width="{CX}" height="512"/></clipPath>'
         f'<clipPath id="right"><rect x="{CX}" width="{512 - CX}" height="512"/></clipPath></defs>',
         '<rect x="16" y="16" width="480" height="480" rx="104" fill="url(#bg)"/>',
         '<rect x="16.5" y="16.5" width="479" height="479" rx="103.5" fill="none" stroke="#fff" stroke-opacity="0.08" stroke-width="2"/>']
    # White silhouette outline: the whole surface stroked wide, under the fill.
    o.append('<g fill="#e6f4ff" stroke="#e6f4ff" stroke-width="14" stroke-linejoin="round">')
    o += [f'<polygon points="{pts(t)}"/>' for t in outline]
    o.append('</g>')
    o.append('<g clip-path="url(#right)" stroke-width="0.8" stroke-linejoin="round">')
    for t in smooth:
        c = colour(t); o.append(f'<polygon points="{pts(t)}" fill="{c}" stroke="{c}"/>')
    o.append('</g><g clip-path="url(#left)" stroke="#0b1430" stroke-opacity="0.75" stroke-width="2.4" stroke-linejoin="round">')
    o += [f'<polygon points="{pts(t)}" fill="{colour(t)}"/>' for t in coarse]
    o.append('</g>')
    # The upper rim, where the film meets its wire, outlined like the silhouette.
    rim = [point(2 * math.pi * i / 96, VMAX) for i in range(97)]
    o.append(f'<polyline points="{pts(rim)}" fill="none" stroke="#e6f4ff" stroke-width="7" stroke-linejoin="round"/>')
    top, bot = min(CY - SCALE * p[1] for p in rim), max(CY - SCALE * point(2 * math.pi * i / 96, -VMAX)[1] for i in range(96))
    o.append(f'<line x1="{CX}" y1="{top - 12:.0f}" x2="{CX}" y2="{bot + 12:.0f}" stroke="#ffd21a" stroke-width="10" stroke-linecap="round"/>')
    o.append('</svg>\n')
    return '\n'.join(o)

def ico():
    from PIL import Image
    imgs = [Image.open(os.path.join(HERE, 'png', f'{s}.png')).convert('RGBA') for s in SIZES]
    imgs[-1].save(os.path.join(HERE, 'evolver.ico'), sizes=[(s, s) for s in SIZES], append_images=imgs[:-1])

if __name__ == '__main__':
    with open(os.path.join(HERE, 'evolver.svg'), 'w', newline='\n') as f: f.write(svg())
    if '--ico' in sys.argv: ico()
