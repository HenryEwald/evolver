#!/usr/bin/env python3
"""Seed-mesh quality of Design-generated .fe files (linear, xyz vertices only;
boundary-parameter vertices are skipped). Prints edge-length spread, triangle
minimum-angle distribution, valence spread and contact/free counts."""
import math, re, sys, collections

def parse(path):
    s = open(path).read()
    sec = {}
    for name in ('vertices', 'edges', 'faces'):
        m = re.search(r'^' + name + r'\n(.*?)^// <<<', s, re.S | re.M)
        sec[name] = [l.split('//')[0].split() for l in m.group(1).splitlines() if l.strip() and not l.startswith('//')]
    V = {}
    for t in sec['vertices']:
        try:
            if 'boundary' in t:
                continue
            V[int(t[0])] = (float(t[1]), float(t[2]), float(t[3]), 'constraint' in t and any(t[i] == 'constraint' and t[i+1] in ('1','3','5','7') for i in range(len(t)-1)))
        except (ValueError, IndexError):
            pass
    E = {}
    for t in sec['edges']:
        E[int(t[0])] = (int(t[1]), int(t[2]))
    F = []
    for t in sec['faces']:
        ids = []
        for x in t[1:]:
            try:
                ids.append(int(x))
            except ValueError:
                break
        F.append(ids)
    return V, E, F

def main(path):
    V, E, F = parse(path)
    lens = []
    for a, b in E.values():
        if a in V and b in V:
            lens.append(math.dist(V[a][:3], V[b][:3]))
    angs = []
    val = collections.Counter()
    for f in F:
        vs = []
        for e in f:
            a, b = E[abs(e)]
            vs.append(a if e > 0 else b)
        if len(vs) != 3 or any(v not in V for v in vs):
            continue
        P = [V[v][:3] for v in vs]
        tri = []
        for i in range(3):
            u = [P[(i+1)%3][k]-P[i][k] for k in range(3)]; w = [P[(i+2)%3][k]-P[i][k] for k in range(3)]
            nu = math.sqrt(sum(x*x for x in u)); nw = math.sqrt(sum(x*x for x in w))
            c = sum(u[k]*w[k] for k in range(3)) / (nu*nw)
            tri.append(math.degrees(math.acos(max(-1, min(1, c)))))
        angs.append(min(tri))
    for a, b in E.values():
        val[a] += 1; val[b] += 1
    lens.sort(); angs.sort()
    q = lambda arr, p: arr[int(p*(len(arr)-1))]
    n = len(lens)
    mean = sum(lens)/n; sd = math.sqrt(sum((x-mean)**2 for x in lens)/n)
    vals = sorted(val.values())
    print(f"{path.split('/')[-1]:28s} edges {n:5d} len min/med/max {lens[0]:.3g}/{q(lens,.5):.3g}/{lens[-1]:.3g} max/min {lens[-1]/lens[0]:6.1f} cv {sd/mean:.2f} | minangle p01/p10/med {q(angs,.01):5.1f}/{q(angs,.1):5.1f}/{q(angs,.5):5.1f} <20deg {sum(a<20 for a in angs)/len(angs)*100:4.1f}% | valence max {vals[-1]}")

for p in sys.argv[1:]:
    try:
        main(p)
    except Exception as ex:
        print(p, 'skipped', ex)
