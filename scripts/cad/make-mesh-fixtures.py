#!/usr/bin/env python3
"""D-259 Task 2: write the CAD import mesh fixtures into gui/tests/data/cad/.

Python 3 standard library only. Every shape is written as ASCII STL, binary
STL, OBJ and PLY; coordinates are millimetres. Rerun after changing a shape
and commit the output (each file stays under 1 MB).

Shapes
  cylinder        closed cylinder, R 60, H 186, axis +z, base at z = 0
  vessel          the revolved vessel of plan 6 (G-CAD3): flat lid at z = 160,
                  R 60 cylindrical shell from z = 0 to 160, R 12 knuckle,
                  R 120 dish (torispherical bottom), axis +z
  cube-flipped    20 mm cube with one triangle wound the wrong way
  open-box        20 mm cube without its top face
  nonmanifold     two 10 mm cubes sharing one edge

DXF (Task 3)
  bracket.dxf     the Section mockup outline (mm): 5 LINE, 2 ARC and a CIRCLE
                  on layer OUTLINE; the same outline as one closed LWPOLYLINE
                  with bulges on layer POLY; a fit-point SPLINE, a control-point
                  SPLINE, a full and a partial ELLIPSE on layer CURVES; a TEXT
                  on layer NOTES (not imported)
  bracket-binary.stl  (Task 15) the bracket outline with its R 10 hole,
                  extruded 10 mm in z (arcs every 5 degrees), binary STL only
  units-inch.dxf  $INSUNITS 1 (inch): a 1 x 2 in POLYLINE rectangle (R12
                  VERTEX/SEQEND form) and a CIRCLE of radius 0.5 in
"""
import math
import os
import struct
import sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "gui", "tests", "data", "cad")


def fmt(x):
    s = "%.9g" % x
    return "0" if s == "-0" else s


class Mesh:
    def __init__(self):
        self.v = []
        self.t = []
        self.index = {}

    def vert(self, p):
        key = tuple(round(c, 9) + 0.0 for c in p)
        if key not in self.index:
            self.index[key] = len(self.v)
            self.v.append(key)
        return self.index[key]

    def tri(self, a, b, c):
        ia, ib, ic = self.vert(a), self.vert(b), self.vert(c)
        if len({ia, ib, ic}) == 3:
            self.t.append((ia, ib, ic))

    def quad(self, a, b, c, d):
        self.tri(a, b, c)
        self.tri(a, c, d)


def revolve(profile, segments):
    """Surface of revolution about +z from (r, z) points listed outward-normal
    consistent: walking the profile, the outside is on the right in the
    (r, z) plane when looking from +y towards the axis."""
    m = Mesh()
    ring = [(math.cos(2 * math.pi * k / segments), math.sin(2 * math.pi * k / segments)) for k in range(segments)]
    for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
        for k in range(segments):
            c0, s0 = ring[k]
            c1, s1 = ring[(k + 1) % segments]
            a = (r0 * c0, r0 * s0, z0)
            b = (r0 * c1, r0 * s1, z0)
            c = (r1 * c1, r1 * s1, z1)
            d = (r1 * c0, r1 * s0, z1)
            m.quad(a, b, c, d)
    return m


def cylinder():
    segments = 64
    profile = [(0, 0), (60, 0), (60, 186), (0, 186)]
    return revolve(profile, segments)


def vessel():
    segments = 72
    R, rk, Rd, H = 60.0, 12.0, 120.0, 160.0
    zc = math.sqrt((Rd - rk) ** 2 - (R - rk) ** 2)       # dish centre height
    # tangent point of knuckle and dish
    dx, dz = (R - rk) / (Rd - rk), -zc / (Rd - rk)
    phi_end = math.atan2(dz, dx)                       # direction from knuckle centre, below horizontal
    pts = []
    # dish from the pole outward
    theta_end = math.atan2(R - rk + rk * dx, -(rk * dz - zc))  # angle from -z axis at the tangent point
    n_dish = 12
    for i in range(n_dish + 1):
        th = theta_end * i / n_dish
        pts.append((Rd * math.sin(th), zc - Rd * math.cos(th)))
    # knuckle from the tangent point up to horizontal (z = 0, r = R)
    n_knuckle = 6
    for i in range(1, n_knuckle + 1):
        a = phi_end * (1 - i / n_knuckle)
        pts.append((R - rk + rk * math.cos(a), rk * math.sin(a)))
    pts.append((R, H))       # shell
    pts.append((0.0, H))     # lid
    return revolve(pts, segments)


def box(lo, hi, skip_top=False):
    m = Mesh()
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    P = lambda i, j, k: ((x0, x1)[i], (y0, y1)[j], (z0, z1)[k])
    faces = [
        (P(0, 0, 0), P(0, 1, 0), P(1, 1, 0), P(1, 0, 0)),   # bottom, -z
        (P(0, 0, 1), P(1, 0, 1), P(1, 1, 1), P(0, 1, 1)),   # top, +z
        (P(0, 0, 0), P(1, 0, 0), P(1, 0, 1), P(0, 0, 1)),   # -y
        (P(0, 1, 0), P(0, 1, 1), P(1, 1, 1), P(1, 1, 0)),   # +y
        (P(0, 0, 0), P(0, 0, 1), P(0, 1, 1), P(0, 1, 0)),   # -x
        (P(1, 0, 0), P(1, 1, 0), P(1, 1, 1), P(1, 0, 1)),   # +x
    ]
    for i, f in enumerate(faces):
        if skip_top and i == 1:
            continue
        m.quad(*f)
    return m


def cube_flipped():
    m = box((0, 0, 0), (20, 20, 20))
    a, b, c = m.t[5]
    m.t[5] = (a, c, b)
    return m


def nonmanifold():
    m = box((0, 0, 0), (10, 10, 10))
    other = box((10, 10, 0), (20, 20, 10))   # shares the edge x = y = 10
    for t in other.t:
        m.tri(*(other.v[i] for i in t))
    return m


def normal(m, t):
    a, b, c = (m.v[i] for i in t)
    u = [b[k] - a[k] for k in range(3)]
    w = [c[k] - a[k] for k in range(3)]
    n = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]]
    length = math.sqrt(sum(x * x for x in n)) or 1
    return [x / length for x in n]


def write_stl_ascii(m, path, name):
    with open(path, "w", newline="\n") as f:
        f.write("solid %s\n" % name)
        for t in m.t:
            f.write("  facet normal %s\n    outer loop\n" % " ".join(fmt(x) for x in normal(m, t)))
            for i in t:
                f.write("      vertex %s\n" % " ".join(fmt(x) for x in m.v[i]))
            f.write("    endloop\n  endfacet\n")
        f.write("endsolid %s\n" % name)


def write_stl_binary(m, path, name):
    with open(path, "wb") as f:
        f.write(("evolver fixture " + name).encode().ljust(80, b" "))
        f.write(struct.pack("<I", len(m.t)))
        for t in m.t:
            f.write(struct.pack("<3f", *normal(m, t)))
            for i in t:
                f.write(struct.pack("<3f", *m.v[i]))
            f.write(b"\0\0")


def write_obj(m, path, name):
    with open(path, "w", newline="\n") as f:
        f.write("# evolver fixture %s\no %s\n" % (name, name))
        for p in m.v:
            f.write("v %s\n" % " ".join(fmt(x) for x in p))
        f.write("vn 0 0 1\n")
        for k, t in enumerate(m.t):
            if k % 2:
                f.write("f %d//1 %d//1 %d//1\n" % tuple(i + 1 for i in t))   # v//vn
            else:
                f.write("f %d %d %d\n" % tuple(i + 1 for i in t))


def write_ply(m, path, name, form):
    head = ["ply", "format %s 1.0" % form, "comment evolver fixture %s" % name,
            "element vertex %d" % len(m.v), "property float x", "property float y", "property float z",
            "element face %d" % len(m.t), "property list uchar int vertex_indices", "end_header"]
    if form == "ascii":
        with open(path, "w", newline="\n") as f:
            f.write("\n".join(head) + "\n")
            for p in m.v:
                f.write("%s\n" % " ".join(fmt(x) for x in p))
            for t in m.t:
                f.write("3 %d %d %d\n" % t)
        return
    e = "<" if form == "binary_little_endian" else ">"
    with open(path, "wb") as f:
        f.write(("\n".join(head) + "\n").encode())
        for p in m.v:
            f.write(struct.pack(e + "3f", *p))
        for t in m.t:
            f.write(struct.pack(e + "B3i", 3, *t))


def dxf(path, insunits, entities):
    rows = ["0", "SECTION", "2", "HEADER", "9", "$ACADVER", "1", "AC1015", "9", "$INSUNITS", "70", str(insunits),
            "0", "ENDSEC", "0", "SECTION", "2", "ENTITIES"]
    for kind, layer, codes in entities:
        rows += ["0", kind, "8", layer]
        for code, value in codes:
            rows += [str(code), value if isinstance(value, str) else fmt(value)]
    rows += ["0", "ENDSEC", "0", "EOF"]
    with open(path, "w", newline="\r\n") as f:          # DXF files usually use CRLF
        f.write("\n".join(rows) + "\n")


def bracket(path):
    outline = [(0, 0), (284, 0), (284, 38), (74, 38), (60, 52), (60, 190), (0, 190)]
    e = []
    for a, b in [((0, 0), (284, 0)), ((284, 0), (284, 38)), ((284, 38), (74, 38)), ((60, 52), (60, 190)), ((0, 190), (0, 0))]:
        e.append(("LINE", "OUTLINE", [(10, a[0]), (20, a[1]), (30, 0), (11, b[0]), (21, b[1]), (31, 0)]))
    # fillet R14 about (74, 52), counterclockwise from 180 to 270 degrees
    e.append(("ARC", "OUTLINE", [(10, 74), (20, 52), (30, 0), (40, 14), (50, 180), (51, 270)]))
    # top R30 about (30, 190), counterclockwise from 0 to 180 degrees
    e.append(("ARC", "OUTLINE", [(10, 30), (20, 190), (30, 0), (40, 30), (50, 0), (51, 180)]))
    e.append(("CIRCLE", "OUTLINE", [(10, 30), (20, 166), (30, 0), (40, 10)]))
    bulges = {3: -math.tan(math.pi / 8), 5: 1.0}
    codes = [(90, len(outline)), (70, 1)]
    for k, (x, y) in enumerate(outline):
        codes += [(10, x), (20, y)]
        if k in bulges:
            codes.append((42, bulges[k]))
    e.append(("LWPOLYLINE", "POLY", codes))
    e.append(("SPLINE", "CURVES", [(70, 8), (71, 3), (74, 4), (11, 300), (21, 0), (31, 0), (11, 320), (21, 20), (31, 0),
                                   (11, 340), (21, 10), (31, 0), (11, 360), (21, 30), (31, 0)]))
    # clamped cubic B-spline by control points: 4 points, 8 knots
    e.append(("SPLINE", "CURVES", [(70, 8), (71, 3), (72, 8), (73, 4)] + [(40, k) for k in (0, 0, 0, 0, 1, 1, 1, 1)]
              + [(10, 300), (20, 100), (30, 0), (10, 310), (20, 140), (30, 0), (10, 350), (20, 140), (30, 0), (10, 360), (20, 100), (30, 0)]))
    e.append(("ELLIPSE", "CURVES", [(10, 400), (20, 50), (30, 0), (11, 30), (21, 0), (31, 0), (40, 0.5), (41, 0), (42, 2 * math.pi)]))
    e.append(("ELLIPSE", "CURVES", [(10, 400), (20, 150), (30, 0), (11, 30), (21, 0), (31, 0), (40, 0.5), (41, 0), (42, math.pi / 2)]))
    e.append(("TEXT", "NOTES", [(10, 0), (20, -20), (30, 0), (40, 5), (1, "vane bracket")]))
    dxf(path, 4, e)


def bracket_outline():
    """The bracket outline counterclockwise and its hole clockwise (mm)."""
    p = [(0.0, 0.0), (284.0, 0.0), (284.0, 38.0), (74.0, 38.0)]
    p += [(74 + 14 * math.cos(math.radians(270 - 5 * k)), 52 + 14 * math.sin(math.radians(270 - 5 * k))) for k in range(1, 18)]
    p += [(60.0, 52.0), (60.0, 190.0)]
    p += [(30 + 30 * math.cos(math.radians(5 * k)), 190 + 30 * math.sin(math.radians(5 * k))) for k in range(1, 36)]
    p += [(0.0, 190.0)]
    hole = [(30 + 10 * math.cos(math.radians(180 - 5 * k)), 166 + 10 * math.sin(math.radians(180 - 5 * k))) for k in range(72)]
    return p, hole


def ear_clip(poly):
    """Triangles of a simple counterclockwise polygon (index triples); repeated points allowed (bridges)."""
    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    idx = list(range(len(poly)))
    out = []
    while len(idx) > 3:
        for k in range(len(idx)):
            i, j, l = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = poly[i], poly[j], poly[l]
            if cross(a, b, c) <= 1e-12:
                continue
            inside = False
            for m in idx:
                q = poly[m]
                if q in (a, b, c):
                    continue
                if cross(a, b, q) >= 0 and cross(b, c, q) >= 0 and cross(c, a, q) >= 0:
                    inside = True
                    break
            if not inside:
                out.append((i, j, l))
                del idx[k]
                break
        else:
            raise RuntimeError("ear clipping found no ear")
    out.append(tuple(idx))
    return out


def bracket_mesh():
    outer, hole = bracket_outline()
    # Bridge the hole's leftmost point (20, 166) to the outline corner (0, 190).
    corner = outer.index((0.0, 190.0))
    poly = outer[:corner + 1] + hole + [hole[0], outer[corner]] + outer[corner + 1:]
    m = Mesh()
    h = 10.0
    for i, j, l in ear_clip(poly):
        a, b, c = poly[i], poly[j], poly[l]
        m.tri((a[0], a[1], h), (b[0], b[1], h), (c[0], c[1], h))
        m.tri((a[0], a[1], 0.0), (c[0], c[1], 0.0), (b[0], b[1], 0.0))
    for ring in (outer, hole):
        for k in range(len(ring)):
            p, q = ring[k], ring[(k + 1) % len(ring)]
            m.quad((p[0], p[1], 0.0), (q[0], q[1], 0.0), (q[0], q[1], h), (p[0], p[1], h))
    return m


def units_inch(path):
    e = [("POLYLINE", "0", [(66, 1), (70, 1)])]
    for x, y in [(0, 0), (1, 0), (1, 2), (0, 2)]:
        e.append(("VERTEX", "0", [(10, x), (20, y), (30, 0)]))
    e.append(("SEQEND", "0", []))
    e.append(("CIRCLE", "0", [(10, 0.5), (20, 1), (30, 0), (40, 0.5)]))
    dxf(path, 1, e)


def main():
    out = os.path.normpath(sys.argv[1] if len(sys.argv) > 1 else OUT)
    os.makedirs(out, exist_ok=True)
    shapes = [("cylinder", cylinder(), "binary_little_endian"),
              ("vessel", vessel(), "binary_big_endian"),
              ("cube-flipped", cube_flipped(), "ascii"),
              ("open-box", box((0, 0, 0), (20, 20, 20), skip_top=True), "ascii"),
              ("nonmanifold", nonmanifold(), "binary_little_endian")]
    for name, m, ply in shapes:
        write_stl_ascii(m, os.path.join(out, name + "-ascii.stl"), name)
        write_stl_binary(m, os.path.join(out, name + "-binary.stl"), name)
        write_obj(m, os.path.join(out, name + ".obj"), name)
        write_ply(m, os.path.join(out, name + ".ply"), name, ply)
        print("%-14s %6d vertices %6d triangles" % (name, len(m.v), len(m.t)))
    m = bracket_mesh()
    write_stl_binary(m, os.path.join(out, "bracket-binary.stl"), "bracket")
    print("%-14s %6d vertices %6d triangles" % ("bracket", len(m.v), len(m.t)))
    bracket(os.path.join(out, "bracket.dxf"))
    units_inch(os.path.join(out, "units-inch.dxf"))
    print("bracket.dxf, units-inch.dxf")


if __name__ == "__main__":
    main()
