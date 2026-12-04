#!/usr/bin/env python3
"""Zero-gravity symmetric liquid bridge between two equal spheres.
usage: bridge_ref.py R zc theta V
Spheres of radius R centred at (0,0,+-zc); bridge symmetric about z=0.
Energy E = A_free - cos(theta) * A_wet (tension 1)."""
import sys
import numpy as np
from scipy.integrate import solve_ivp
from scipy.optimize import brentq

R, zc, thd, V = map(float, sys.argv[1:5])
th = np.radians(thd)


def shoot(r0, P):
    def rhs(s, y):
        r, z, b, vol, area = y
        return [np.sin(b), np.cos(b), np.cos(b) / r - P, np.pi * r * r * np.cos(b), 2 * np.pi * r]

    def hit(s, y):
        r, z = y[0], y[1]
        return r * r + (z - zc) ** 2 - R * R
    hit.terminal = True
    hit.direction = -1
    sol = solve_ivp(rhs, [0, 10], [r0, 0, 0, 0, 0], events=hit, rtol=1e-12, atol=1e-14, max_step=0.005)
    if sol.status != 1:
        return None
    r, z, b, vol, area = sol.y_events[0][0]
    ni = np.array([np.cos(b), -np.sin(b)])
    ns = np.array([r, z - zc]) / R
    cos_t = ni @ ns
    hcap = z - (zc - R)
    vcap = np.pi * hcap * hcap * (3 * R - hcap) / 3
    return dict(r=r, z=z, cos=cos_t, V=2 * (vol - vcap), A=2 * area, Awet=2 * 2 * np.pi * R * hcap)


def P_for(r0):
    f = lambda P: (shoot(r0, P) or {'cos': 9})['cos'] - np.cos(th)
    grid = np.linspace(-6, 6, 241)
    vals = [f(p) for p in grid]
    roots = []
    for i in range(len(grid) - 1):
        if abs(vals[i]) < 2 and abs(vals[i + 1]) < 2 and np.sign(vals[i]) != np.sign(vals[i + 1]):
            roots.append(brentq(f, grid[i], grid[i + 1], xtol=1e-14))
    return roots


def vol_err(r0):
    roots = P_for(r0)
    if not roots:
        return None
    return shoot(r0, roots[0])['V'] - V, roots[0]


grid = np.linspace(0.1, 1.2, 45)
prev = None
for r0 in grid:
    v = vol_err(r0)
    if v is None:
        continue
    if prev is not None and np.sign(prev[1]) != np.sign(v[0]):
        r0s = brentq(lambda q: vol_err(q)[0], prev[0], r0, xtol=1e-13)
        P = P_for(r0s)[0]
        s = shoot(r0s, P)
        E = s['A'] - np.cos(th) * s['Awet']
        print(f"neck {r0s:.12g} pressure {P:.12g} volume {s['V']:.12g} A_free {s['A']:.12g} A_wet {s['Awet']:.12g} energy {E:.12g} contact_r {s['r']:.12g} contact_z {s['z']:.12g}")
        break
    prev = (r0, v[0])
