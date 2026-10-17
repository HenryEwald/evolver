# Render a Phase A V25 dump (gas bubble, tank outline, vanes) to PNG views.
# Usage: python planning/fluid/validation/PT2-ring-render.py dump.dmp out.png "title"
# Shaded gas facets from the dump; the tank and vanes are drawn analytically
# from the dump's RD, HC, BB, VW and UVH parameters. A picture, not evidence.
import math
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Line3DCollection, Poly3DCollection
import numpy as np

SURFACE = "#fcfcfb"
INK = "#0b0b0b"
INK2 = "#52514e"
GAS = np.array([0x2a, 0x78, 0xd6]) / 255.0
VANE = "#8c8b86"


def load(path):
    text = open(path, encoding="utf-8").read()
    p = {m.group(1).upper(): float(m.group(2))
         for m in re.finditer(r"^PARAMETER\s+(\w+)\s*=\s*([-+\deE.]+)", text, re.M)}
    verts, edges, faces = {}, {}, []
    section = ""
    for line in text.splitlines():
        h = re.match(r"^(vertices|edges|faces|bodies|read)\b", line, re.I)
        if h:
            section = h.group(1).lower()
            continue
        if not re.match(r"^\s*\d+\s", line):
            continue
        t = line.split()
        if section == "vertices" and "fixed" not in t:
            verts[int(t[0])] = [float(x) for x in t[1:4]]
        elif section == "edges":
            edges[int(t[0])] = (int(t[1]), int(t[2]))
        elif section == "faces":
            ids = []
            for x in t[1:]:
                if re.match(r"^-?\d+$", x):
                    ids.append(int(x))
                else:
                    break
            tri = []
            for s in ids:
                a, b = edges[abs(s)]
                tri.append(a if s > 0 else b)
            faces.append([verts[v] for v in tri])
    return p, np.array(faces)


def tank_lines(p):
    rd, hc, bb = p["RD"], p["HC"], p["BB"]
    lines = []
    th = np.linspace(0, 2 * math.pi, 97)
    for z in (-hc, hc):
        lines.append(np.c_[rd * np.cos(th), rd * np.sin(th), np.full_like(th, z)])
    s = np.linspace(0, math.pi / 2, 25)
    for ang in np.arange(0, 2 * math.pi, math.pi / 2):  # meridians in the vane planes
        c, d = math.cos(ang), math.sin(ang)
        r = np.r_[rd * np.cos(s)[::-1], np.full(2, rd), rd * np.cos(s)]
        z = np.r_[-hc - bb * np.sin(s)[::-1], [-hc, hc], hc + bb * np.sin(s)]
        lines.append(np.c_[r * c, r * d, z])
    return lines


def vane_polys(p):
    # Each vane: strip r <= VW over the window height, the full outflow dome
    # section, and the vent dome above HC+UVH, in its own half-plane.
    rd, hc, bb, vw, uvh = p["RD"], p["HC"], p["BB"], p["VW"], p["UVH"]
    top = hc + uvh
    rtop = rd * math.sqrt(max(0.0, 1 - ((top - hc) / bb) ** 2))
    s = np.linspace(0, math.pi / 2, 20)
    outflow = [(0, -hc)] + [(rd * math.cos(a), -hc - bb * math.sin(a)) for a in s]
    vent = [(0, top), (rtop, top)] + [
        (rd * math.cos(a), hc + bb * math.sin(a)) for a in s
        if hc + bb * math.sin(a) >= top]
    strip = [(0, -hc), (vw, -hc), (vw, top), (0, top)]
    polys = []
    for ang in (0, math.pi / 2, math.pi, 3 * math.pi / 2):
        c, d = math.cos(ang), math.sin(ang)
        for shape in (outflow, vent, strip):
            polys.append([(r * c, r * d, z) for r, z in shape])
    return polys


def draw(ax, p, tris, elev, azim):
    ax.set_facecolor(SURFACE)
    light = np.array([0.4, -0.5, 0.75])
    light /= np.linalg.norm(light)
    n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-300)
    shade = 0.45 + 0.55 * np.abs(n @ light)
    colors = np.c_[GAS[None, :] * shade[:, None] + (1 - shade[:, None]) * 0.15, np.full(len(tris), 0.92)]
    ax.add_collection3d(Poly3DCollection(vane_polys(p), facecolors=VANE, alpha=0.3, edgecolors="none"))
    ax.add_collection3d(Poly3DCollection(tris, facecolors=colors, edgecolors="none"))
    ax.add_collection3d(Line3DCollection(tank_lines(p), colors=INK2, linewidths=0.6, alpha=0.6))
    lim = p["RD"] * 1.05
    zl = p["HC"] + p["BB"]
    ax.set_xlim(-lim, lim)
    ax.set_ylim(-lim, lim)
    ax.set_zlim(-zl, zl)
    ax.set_box_aspect((2 * lim, 2 * lim, 2 * zl))
    ax.view_init(elev=elev, azim=azim)
    ax.set_axis_off()


def main():
    dump, out, title = sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else ""
    p, tris = load(dump)
    fig = plt.figure(figsize=(10, 5.0), facecolor=SURFACE)
    for k, (elev, azim, label) in enumerate([(18, -60, "Oblique"), (90, -90, "Top (+x right, +y up)")]):
        ax = fig.add_subplot(1, 2, k + 1, projection="3d")
        draw(ax, p, tris, elev, azim)
        ax.set_title(label, color=INK2, fontsize=10)
    fig.suptitle(title, color=INK, fontsize=12)
    fig.text(0.5, 0.02, "Blue: gas bubble (liquid fills the rest). Grey: vanes. Lines: tank wall.",
             ha="center", color=INK2, fontsize=9)
    fig.subplots_adjust(left=0.0, right=1.0, top=0.9, bottom=0.06, wspace=0.0)
    fig.savefig(out, dpi=140, facecolor=SURFACE)


if __name__ == "__main__":
    main()
