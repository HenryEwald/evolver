#!/usr/bin/env python3
"""Contact-angle estimators on an Evolver dump of a Design-generated surface
whose contact walls are planes or spheres.

usage: angle_est.py file.dmp WALL [WALL ...]
  WALL = label:nx,ny,nz           plane wall; normal out of the liquid
       | label:S:cx,cy,cz:sign    sphere wall; normal = sign*(P - c)/|P - c|,
                                  sign -1 when the liquid is outside the sphere
  label is the wall's contact constraint number in the dump.

For each contact edge (an edge on the wall constraint) the free facet beside
it is found and the angle through the liquid is measured between
  t  the free-surface direction leaving the line, perpendicular to it, and
  w  the wall direction under the liquid, perpendicular to the line.
Estimators:
  facet   flat facet through the corner vertices: what fluid_report measures.
  patch   quadratic model only: the exact tangent of the curved six-node
          patch at the contact edge's midpoint (O(h^2)).
  fit     linear model: least-squares quadratic fit of the free surface over
          the two-ring of each contact vertex, through the vertex (O(h^2)).
Prints the length-weighted mean, min and max of each estimator per wall."""
import math
import re
import sys
import numpy as np


def parse(path):
    text = open(path).read()
    sec = {}
    order = ['vertices', 'edges', 'faces', 'bodies']
    starts = {k: re.search(r'^' + k + r'\b.*$', text, re.M) for k in order}
    for i, k in enumerate(order):
        a = starts[k].end()
        b = starts[order[i + 1]].start() if i + 1 < len(order) else re.search(r'^read', text, re.M).start()
        sec[k] = [l for l in text[a:b].splitlines() if l.strip()]
    quadratic = re.search(r'^QUADRATIC', text, re.M) is not None
    V, VC = {}, {}
    for l in sec['vertices']:
        t = re.sub(r'/\*.*?\*/', ' ', l).split()
        V[int(t[0])] = np.array([float(x) for x in t[1:4]])
        VC[int(t[0])] = set(int(x) for x in re.findall(r'constraints?((?:\s+\d+)+)', l)[0].split()) if 'constraint' in l else set()
    E, EC, EM = {}, {}, {}
    for l in sec['edges']:
        m = re.search(r'/\*midpt\*/\s*(\d+)', l)
        t = re.sub(r'/\*.*?\*/\s*\d*', ' ', l).split()
        E[int(t[0])] = (int(t[1]), int(t[2]))
        if m:
            EM[int(t[0])] = int(m.group(1))
        cs = re.findall(r'constraints?((?:\s+\d+)+)', l)
        EC[int(t[0])] = set(int(x) for x in cs[0].split()) if cs else set()
    F = {}
    for l in sec['faces']:
        t = re.sub(r'/\*.*?\*/', ' ', l).split()
        ids = []
        for x in t[1:]:
            try:
                ids.append(int(x))
            except ValueError:
                break
        F[int(t[0])] = ids
    return quadratic, V, VC, E, EC, EM, F


def ends(E, e):
    a, b = E[abs(e)]
    return (a, b) if e > 0 else (b, a)


def main():
    quadratic, V, VC, E, EC, EM, F = parse(sys.argv[1])
    walls = {}
    for arg in sys.argv[2:]:
        parts = arg.split(':')
        if parts[1] == 'S':
            c = np.array([float(x) for x in parts[2].split(',')])
            sg = float(parts[3])
            walls[int(parts[0])] = (lambda P, c=c, sg=sg: sg * (P - c) / np.linalg.norm(P - c))
        else:
            n = np.array([float(x) for x in parts[1].split(',')])
            n = n / np.linalg.norm(n)
            walls[int(parts[0])] = (lambda P, n=n: n)
    centroid = np.mean([p for p in V.values()], axis=0)
    edge_faces = {}
    for f, loop in F.items():
        for e in loop:
            edge_faces.setdefault(abs(e), []).append((f, e))
    adj = {}
    for e, (a, b) in E.items():
        adj.setdefault(a, set()).add(b)
        adj.setdefault(b, set()).add(a)
    midpoints = set(EM.values())

    def wall_dir(P, line, n):
        w = np.cross(n, line)
        w /= np.linalg.norm(w)
        toward = centroid - P
        toward -= toward.dot(n) * n
        return w if w.dot(toward) > 0 else -w

    def angle(t, line, w):
        t = t - t.dot(line) * line
        return math.degrees(math.acos(max(-1, min(1, t.dot(w) / np.linalg.norm(t)))))

    for k, nfun in walls.items():
        res = {'facet': [], 'patch': [], 'fit': []}
        contact_vertices = set()
        for e, cs in EC.items():
            if k not in cs:
                continue
            fs = edge_faces.get(e, [])
            if len(fs) != 1:
                continue
            f, se = fs[0]
            A, B = ends(E, se)
            loop = F[f]
            i = loop.index(se)
            nxt = loop[(i + 1) % 3]
            C = ends(E, nxt)[1]
            line = V[B] - V[A]
            L = np.linalg.norm(line)
            line /= L
            M = (V[A] + V[B]) / 2
            n = nfun(M)
            w = wall_dir(M, line, n)
            res['facet'].append((L, angle(V[C] - M, line, w)))
            contact_vertices.update((A, B))
            if quadratic and abs(se) in EM:
                prv = loop[(i + 2) % 3]
                mAB, mBC, mCA = EM[abs(se)], EM[abs(nxt)], EM[abs(prv)]
                dx = -V[A] / 2 - V[B] / 2 - V[C] - 2 * V[mAB] + 2 * V[mBC] + 2 * V[mCA]
                tang = V[B] - V[A]
                tang /= np.linalg.norm(tang)
                res['patch'].append((L, angle(dx, tang, wall_dir(V[mAB], tang, nfun(V[mAB])))))
        if not quadratic:
            for P in contact_vertices:
                ring = {P}
                for _ in range(2):
                    ring |= {q for p in ring for q in adj.get(p, ())}
                ring = [q for q in ring if q not in midpoints]
                line_nb = [q for q in adj[P] if k in VC.get(q, set()) and q != P]
                if len(line_nb) != 2:
                    continue
                n = nfun(V[P])
                line = V[line_nb[0]] - V[line_nb[1]]
                line -= line.dot(n) * n
                line /= np.linalg.norm(line)
                w = wall_dir(V[P], line, n)
                # first-order direction from the free neighbours
                free = [q for q in ring if k not in VC.get(q, set())]
                d = np.mean([V[q] - V[P] for q in free], axis=0)
                t0 = d - d.dot(line) * line
                t0 /= np.linalg.norm(t0)
                s0 = np.cross(line, t0)
                X = np.array([[(V[q] - V[P]).dot(t0), (V[q] - V[P]).dot(line)] for q in ring if q != P])
                y = np.array([(V[q] - V[P]).dot(s0) for q in ring if q != P])
                r, u = X[:, 0], X[:, 1]
                Amat = np.column_stack([r, u, r * r, r * u, u * u])
                coef, *_ = np.linalg.lstsq(Amat, y, rcond=None)
                t = t0 + coef[0] * s0
                res['fit'].append((1.0, angle(t, line, w)))
        for name, vals in res.items():
            if not vals:
                continue
            wsum = sum(a for a, _ in vals)
            mean = sum(a * b for a, b in vals) / wsum
            print(f"wall {k} {name:6s} n {len(vals):4d} mean {mean:.4f} min {min(b for _, b in vals):.4f} max {max(b for _, b in vals):.4f}")


main()
