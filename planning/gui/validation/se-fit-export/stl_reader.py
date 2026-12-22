#!/usr/bin/env python3
"""Independent STL reader for the SE-FIT-EXPORT output release gate (E1).

Standard library only. Shares no code with the Qt writer (gui/export/) or the
Qt import reader (gui/cad/meshreaders.cpp). Reads ASCII and binary STL and
reports triangle count, signed volume (divergence theorem, sum of
v1 . (v2 x v3) / 6), bounds, boundary edges and loops, non-manifold edges,
directed-edge (winding) consistency and stored normal vs vertex winding.
Topology welds vertices by exact parsed coordinates.

Tolerances were fixed before the first run (session 3 handoff, 2026-12-22):
  ASCII 17 significant digits: coordinates 1e-12 relative, volume 1e-12 relative
  binary float32:              coordinates 1e-6 absolute,  volume 1e-5 relative
  CLI fe/stl.cmd (%f, 6 dp):   coordinates 5e-7 absolute

Usage:
  stl_reader.py report FILE...
  stl_reader.py check DIR            (DIR/expected.json written by --verify-stl-export)
  stl_reader.py compare GUI.stl CLI.stl
Exit status 0 when every check passes.
"""
import json
import math
import os
import struct
import sys

TOL = {
    "ascii": {"coord_rel": 1e-12, "volume_rel": 1e-12},
    "binary": {"coord_abs": 1e-6, "volume_rel": 1e-5},
    "cli_coord_abs": 5e-7,
    # SE-FIT E2 (fixed before the first transformed run): a mirror image of
    # every vertex must exist within this fraction of the bounding diagonal.
    "mirror_rel": 1e-12,
}


def parse(path):
    data = open(path, "rb").read()
    if len(data) >= 84:
        n = struct.unpack_from("<I", data, 80)[0]
        # Binary when the size matches the count, unless it reads as ASCII
        # (an ASCII file may begin with "solid" and match by accident).
        if len(data) == 84 + 50 * n and not (data[:5] == b"solid" and b"facet normal" in data[:512]):
            tris = []
            for i in range(n):
                f = struct.unpack_from("<12f", data, 84 + 50 * i)
                tris.append((f[0:3], f[3:6], f[6:9], f[9:12]))
            return "binary", tris
    text = data.decode("ascii")
    tokens = text.split()
    if not tokens or tokens[0] != "solid":
        raise ValueError(path + ": neither binary STL nor ASCII 'solid'")
    tris = []
    i = 0
    while i < len(tokens):
        if tokens[i] == "facet":
            if tokens[i + 1] != "normal":
                raise ValueError("expected 'normal' after 'facet'")
            normal = tuple(float(t) for t in tokens[i + 2:i + 5])
            i += 5
            if tokens[i:i + 2] != ["outer", "loop"]:
                raise ValueError("expected 'outer loop'")
            i += 2
            verts = []
            for _ in range(3):
                if tokens[i] != "vertex":
                    raise ValueError("expected 'vertex'")
                verts.append(tuple(float(t) for t in tokens[i + 1:i + 4]))
                i += 4
            if tokens[i:i + 2] != ["endloop", "endfacet"]:
                raise ValueError("expected 'endloop endfacet'")
            i += 2
            tris.append((normal, verts[0], verts[1], verts[2]))
        else:
            i += 1
    if tokens[-1] != "endsolid" and "endsolid" not in tokens[-3:]:
        raise ValueError(path + ": missing endsolid")
    return "ascii", tris


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def analyse(tris):
    ids = {}

    def vid(p):
        return ids.setdefault(p, len(ids))

    directed = {}
    undirected = {}
    volume = 0.0
    lo = [math.inf] * 3
    hi = [-math.inf] * 3
    normal_mismatch = 0
    zero_area = 0
    for n, a, b, c in tris:
        volume += dot(a, cross(b, c)) / 6.0
        for p in (a, b, c):
            for k in range(3):
                lo[k] = min(lo[k], p[k])
                hi[k] = max(hi[k], p[k])
        w = cross(sub(b, a), sub(c, a))
        wl = math.sqrt(dot(w, w))
        nl = math.sqrt(dot(n, n))
        if wl == 0:
            zero_area += 1
        elif nl > 0 and dot(w, n) / (wl * nl) < 0.99:
            normal_mismatch += 1
        ia, ib, ic = vid(a), vid(b), vid(c)
        for u, v in ((ia, ib), (ib, ic), (ic, ia)):
            directed[(u, v)] = directed.get((u, v), 0) + 1
            key = (min(u, v), max(u, v))
            undirected[key] = undirected.get(key, 0) + 1
    # Doubled faces: the same three vertices in any order and orientation.
    faces = {}
    for n, a, b, c in tris:
        key = tuple(sorted((vid(a), vid(b), vid(c))))
        faces[key] = faces.get(key, 0) + 1
    duplicate = sum(k - 1 for k in faces.values() if k > 1)
    boundary = [e for e, k in undirected.items() if k == 1]
    nonmanifold = sum(1 for k in undirected.values() if k > 2)
    inconsistent = sum(1 for k in directed.values() if k > 1)
    # Boundary loops: connected components of the boundary-edge graph.
    parent = {}

    def find(x):
        while parent.setdefault(x, x) != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for u, v in boundary:
        parent[find(u)] = find(v)
    loops = len({find(u) for e in boundary for u in e})
    return {
        "triangles": len(tris), "vertices": len(ids), "signed_volume": volume,
        "lo": lo, "hi": hi, "boundary_edges": len(boundary), "open_loops": loops,
        "nonmanifold_edges": nonmanifold, "inconsistent_edges": inconsistent,
        "normal_mismatch": normal_mismatch, "zero_area": zero_area,
        "duplicate_faces": duplicate, "points": list(ids),
    }


def mirror_x_worst(points, lo, hi):
    """Largest distance from a mirrored vertex (-x, y, z) to its nearest
    vertex, as a fraction of the bounding diagonal (brute force)."""
    diag = math.sqrt(sum((h - l) ** 2 for l, h in zip(lo, hi))) or 1.0
    worst = 0.0
    for x, y, z in points:
        best = min((px + x) ** 2 + (py - y) ** 2 + (pz - z) ** 2 for px, py, pz in points)
        worst = max(worst, math.sqrt(best) / diag)
    return worst


class Checks:
    def __init__(self):
        self.ok = True

    def __call__(self, ok, name):
        print(("PASS " if ok else "FAIL ") + name)
        self.ok &= bool(ok)
        return ok


def check_dir(directory):
    expected = json.load(open(os.path.join(directory, "expected.json")))
    c = Checks()
    print("reader stl_reader.py (stdlib, Python %s)" % sys.version.split()[0])
    for key in sorted(expected):
        e = expected[key]
        path = os.path.join(directory, e["file"])
        kind, tris = parse(path)
        r = analyse(tris)
        tol = TOL[kind]
        side = json.load(open(path + ".json"))
        d = side["diagnostics"]
        print("%s: %s %s triangles %d volume %.17g boundary %d loops %d inconsistent %d unit %s scale %s"
              % (key, e["file"], kind, r["triangles"], r["signed_volume"], r["boundary_edges"],
                 r["open_loops"], r["inconsistent_edges"], side.get("unit"), side.get("scale")))
        c(side["encoding"].split()[0] == kind, key + " encoding matches sidecar (" + side["encoding"] + ")")
        c(r["triangles"] == e["triangles"] == d["triangles"], key + " triangle count")
        c(r["normal_mismatch"] == 0 and r["zero_area"] == 0, key + " stored normals follow vertex winding")
        c(r["boundary_edges"] == e.get("boundary_edges", r["boundary_edges"]) == d["boundary_edges"], key + " boundary edges")
        c(r["open_loops"] == d["open_loops"] and r["open_loops"] == e.get("open_loops", r["open_loops"]), key + " open loops")
        c(r["nonmanifold_edges"] == d["nonmanifold_edges"], key + " non-manifold edges")
        c(r["inconsistent_edges"] == d["inconsistent_edges"] == e.get("inconsistent_edges", d["inconsistent_edges"]),
          key + " inconsistent (same-direction) edges")
        if "duplicate_faces" in e:
            c(r["duplicate_faces"] == e["duplicate_faces"], "%s doubled faces %d" % (key, r["duplicate_faces"]))
        if e.get("symmetric_x"):
            worst = mirror_x_worst(r["points"], r["lo"], r["hi"])
            c(worst <= TOL["mirror_rel"], "%s mirror image across x = 0, worst %.3g <= %g" % (key, worst, TOL["mirror_rel"]))
        if "volume" in e:
            err = abs(r["signed_volume"] - e["volume"]) / max(abs(e["volume"]), 1e-300)
            c(err <= tol["volume_rel"], "%s signed volume vs engine, rel %.3g <= %g" % (key, err, tol["volume_rel"]))
        for k in ("lo", "hi"):
            if k not in e:
                continue
            for got, want in zip(r[k], e[k]):
                lim = tol["coord_rel"] * max(1.0, abs(want)) if kind == "ascii" else tol["coord_abs"] * max(1.0, abs(want))
                if not c(abs(got - want) <= lim, "%s bounds %s %.17g vs %.17g" % (key, k, got, want)):
                    break
    return c.ok


def canon(tri, digits):
    vs = [tuple(round(x, digits) for x in v) for v in tri[1:]]
    i = vs.index(min(vs))
    return tuple(vs[i:] + vs[:i])     # rotation keeps the winding


def compare(gui_path, cli_path):
    c = Checks()
    _, g = parse(gui_path)
    _, l = parse(cli_path)
    c(len(g) == len(l), "triangle count GUI %d CLI %d" % (len(g), len(l)))
    tol = TOL["cli_coord_abs"]
    # Pair each CLI triangle with a GUI triangle of the same cyclic vertex
    # order within the CLI's 6-decimal rounding.
    remaining = list(g)
    worst = 0.0
    unmatched = 0
    for t in l:
        best = None
        for j, u in enumerate(remaining):
            for rot in range(3):
                uv = u[1:][rot:] + u[1:][:rot]
                err = max(abs(a - b) for p, q in zip(t[1:], uv) for a, b in zip(p, q))
                if err <= tol and (best is None or err < best[0]):
                    best = (err, j)
        if best is None:
            unmatched += 1
        else:
            worst = max(worst, best[0])
            remaining.pop(best[1])
    c(unmatched == 0, "every CLI triangle matches a GUI triangle with the same winding (worst %.3g <= %g)" % (worst, tol))
    rg, rl = analyse(g), analyse(l)
    c(abs(rg["signed_volume"] - rl["signed_volume"]) <= 1e-5, "signed volume GUI %.17g CLI %.17g" % (rg["signed_volume"], rl["signed_volume"]))
    return c.ok


def main(argv):
    if len(argv) >= 3 and argv[1] == "report":
        for p in argv[2:]:
            kind, tris = parse(p)
            print(p, kind, json.dumps(analyse(tris)))
        return 0
    if len(argv) == 3 and argv[1] == "check":
        return 0 if check_dir(argv[2]) else 1
    if len(argv) == 4 and argv[1] == "compare":
        return 0 if compare(argv[2], argv[3]) else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
