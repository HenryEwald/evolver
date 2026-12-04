#!/usr/bin/env python3
"""Transplant: keep the Design-generated header (identical physics: constraints,
wetting/content line integrals, quantities) for 07-sphere-bridge, but replace
the dense generated mesh with a coarse 3-ring, n-gon hand mesh.
usage: mkbridge.py n out.fe [lean]
lean: drop gravity/tension_update facet methods and info-only edge methods."""
import math, re, sys
n = int(sys.argv[1]); out = sys.argv[2]; lean = len(sys.argv) > 3
import os
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../../gui/fluid/templates/07-sphere-bridge.fe')).read()
header = src.split('// <<< design header')[0]
R = 1.3107962043836836; zc = 1.441875824822052; rr = 0.75
zk = zc - math.sqrt(R * R - rr * rr)
up = ["wetting_Water_Upper_sphere_0_instance", "gravity_wall_Water__b92d8c896a_instance",
      "wetted_area_Water_U_6db53879bd_instance", "contact_length_Wate_e8c268c3ee_instance"]
lo = ["wetting_Water_Lower_sphere_0_instance", "gravity_wall_Water__135663853b_instance",
      "wetted_area_Water_L_42563c4099_instance", "contact_length_Wate_4c84572414_instance"]
fac = ["gravity_Water_instance", "tension_update_Water_instance"]
if lean:
    up = up[:1]; lo = lo[:1]; fac = []
    # keep declarations but they are unused on elements
V = []
rings = []
for z, cons in ((-zk, "constraint 3"), (0.0, ""), (zk, "constraint 1")):
    ring = []
    for k in range(n):
        a = 2 * math.pi * (k + (0.5 if z == 0.0 else 0.0)) / n
        V.append((rr * math.cos(a), rr * math.sin(a), z, cons)); ring.append(len(V))
    rings.append(ring)
A, M, B = rings
T = []
for k in range(n):
    k1 = (k + 1) % n
    T += [(A[k], A[k1], M[k]), (A[k1], M[k1], M[k])]
    T += [(M[k], B[k1], B[k]), (M[k], M[k1], B[k1])]
# edges from triangles; contact edges oriented opposite to facet traversal
E = {}; elines = []
def attrs(a, b):
    if a in A and b in A:
        return "constraint 3 " + " ".join("method " + m for m in lo)
    if a in B and b in B:
        return "constraint 1 " + " ".join("method " + m for m in up)
    return ""
def eid(a, b):
    if (a, b) in E: return E[(a, b)]
    if (b, a) in E: return -E[(b, a)]
    at = attrs(a, b)
    if at:   # contact: store reversed orientation
        elines.append("%d %d %d %s" % (len(elines) + 1, b, a, at)); E[(b, a)] = len(elines); return -E[(b, a)]
    elines.append("%d %d %d" % (len(elines) + 1, a, b)); E[(a, b)] = len(elines); return E[(a, b)]
flines = []
for t in T:
    ids = [eid(t[i], t[(i + 1) % 3]) for i in range(3)]
    flines.append("%d %d %d %d %s density tension_Water" % (len(flines) + 1, ids[0], ids[1], ids[2], " ".join("method " + m for m in fac)))
L = [header, "vertices"] + ["%d %.15g %.15g %.15g %s" % (i + 1, *v) for i, v in enumerate(V)]
L += ["edges"] + elines + ["faces"] + flines + ["bodies", "1 %s volume 1" % " ".join(str(i + 1) for i in range(len(flines))), "read"]
open(out, "w").write("\n".join(L) + "\n")
