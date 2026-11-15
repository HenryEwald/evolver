"""Render a saved Surface Evolver dump of a capillary-channel state to PNG (U-16).

Display-only evidence for the report: the free surface is drawn with simple
Lambert shading, and the elliptic tube wall as a translucent outline. No GUI
is needed, so the pictures are reproducible from the dump alone.

Usage: python research/tools/render_state.py DUMP OUT.png [--title TEXT]
       [--view oblique|axial|side]
"""
import argparse, math, re
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection


def read_dump(path):
    text = open(path, encoding='utf-8', errors='replace').read().split('\n')
    params, verts, edges, faces = {}, {}, {}, []
    section = None
    for line in text:
        m = re.match(r'\s*PARAMETER\s+(\w+)\s*=\s*([-+0-9.eE]+)', line)
        if m:
            params[m.group(1)] = float(m.group(2))
            continue
        head = line.split('/*')[0].strip().lower()
        if head in ('vertices', 'edges', 'faces'):
            section = head
            continue
        if head == 'bodies':
            break
        if re.match(r'^[A-Za-z]', line):
            section = None
            continue
        fields = line.split()
        if not fields or not fields[0].isdigit():
            continue
        if section == 'vertices':
            verts[int(fields[0])] = tuple(float(x) for x in fields[1:4])
        elif section == 'edges':
            edges[int(fields[0])] = (int(fields[1]), int(fields[2]))
        elif section == 'faces':
            loop = []
            for token in fields[1:]:
                try:
                    loop.append(int(token))
                except ValueError:
                    break
            faces.append(loop)
    tris = []
    for loop in faces:
        pts = []
        for e in loop:
            a, b = edges[abs(e)]
            pts.append(verts[a] if e > 0 else verts[b])
        tris.append(pts)
    return params, np.array(tris, dtype=float)


def render(dump, out, title='', view='oblique', ar=None):
    params, tris = read_dump(dump)
    if ar:   # perimeter-2pi ellipse of the campaign designs: a = pi/(2 E(1 - 1/AR^2)), b = a/AR
        from scipy.special import ellipe
        params.setdefault('a', math.pi / (2 * ellipe(1 - 1 / ar ** 2)))
        params.setdefault('b', params['a'] / ar)
    # Dumps carry the profile only inside constraint formulas; the contact line
    # lies on the wall, so its extent gives the ellipse semi-axes.
    pts = tris.reshape(-1, 3)
    a, b = params.get('a', np.abs(pts[:, 0]).max()), params.get('b', np.abs(pts[:, 1]).max())
    n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-300)
    light = np.array([0.4, -0.5, 0.75]); light /= np.linalg.norm(light)
    shade = 0.35 + 0.65 * np.abs(n @ light)
    colors = np.clip(np.outer(shade, [0.25, 0.55, 0.95]), 0, 1)
    fig = plt.figure(figsize=(6.4, 4.8), dpi=150)
    ax = fig.add_subplot(projection='3d')
    ax.add_collection3d(Poly3DCollection(tris, facecolors=colors, edgecolors='none'))
    z = tris[:, :, 2]
    z0, z1 = z.min() - 0.3, z.max() + 0.3
    t = np.linspace(0, 2 * math.pi, 181)
    for zz in (z0, z1):
        ax.plot(a * np.cos(t), b * np.sin(t), zz, color='0.45', lw=0.8)
    for s in np.linspace(0, 2 * math.pi, 13)[:-1]:
        ax.plot([a * math.cos(s)] * 2, [b * math.sin(s)] * 2, [z0, z1], color='0.75', lw=0.5)
    r = max(a, b, (z1 - z0) / 2)
    zc = (z0 + z1) / 2
    ax.set_xlim(-r, r); ax.set_ylim(-r, r); ax.set_zlim(zc - r, zc + r)
    ax.set_box_aspect((1, 1, 1))
    ax.view_init(*{'oblique': (22, -55), 'axial': (90, -90), 'side': (0, -90)}[view])
    ax.set_axis_off()
    if title:
        ax.set_title(title, fontsize=9)
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)


def render_entry(args):
    project, folder, entry = args
    out = folder + '/' + entry['file']
    for view, suffix in (('oblique', ''), ('axial', '-axial')):
        render(project + '/' + entry['dump'], out.replace('.png', suffix + '.png'), entry['title'], view, entry.get('ar'))
    return entry['file']


if __name__ == '__main__':
    import json, os
    from concurrent.futures import ProcessPoolExecutor
    p = argparse.ArgumentParser()
    p.add_argument('dump', nargs='?'); p.add_argument('out', nargs='?')
    p.add_argument('--title', default=''); p.add_argument('--view', default='oblique')
    p.add_argument('--batch', help='states.json beside the PNGs: [{file, dump (project-relative), title}]')
    p.add_argument('--project', default='research/jaron-2008')
    a = p.parse_args()
    if a.batch:
        folder = os.path.dirname(os.path.abspath(a.batch))
        entries = json.load(open(a.batch))
        with ProcessPoolExecutor(min(len(entries), os.cpu_count() or 4)) as pool:
            for name in pool.map(render_entry, [(a.project, folder, e) for e in entries]):
                print('rendered', name)
    else:
        render(a.dump, a.out, a.title, a.view)
