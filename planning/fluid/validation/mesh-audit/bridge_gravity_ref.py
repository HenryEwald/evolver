#!/usr/bin/env python3
"""Axisymmetric liquid bridge between two horizontal planes z=0 and z=H with
gravity along -z (Bond c = drho*g*L0^2/sigma) and Young angles thb (bottom),
tht (top), both measured through the liquid.
usage: bridge_gravity_ref.py H V thb tht c
Energy matches the Design generator's convention:
  E = A_free - cos(thb) A_bottom - cos(tht) A_top + c * Integral z dV.
Profile: arc length s from the bottom contact line, tangent angle b from +z
toward +r: dr/ds = sin b, dz/ds = cos b, db/ds = cos b / r - (P0 - c z)."""
import sys
import numpy as np
from scipy.integrate import solve_ivp
from scipy.optimize import brentq

H, V, thb, tht, c = map(float, sys.argv[1:6])
cb, ct = np.cos(np.radians(thb)), np.cos(np.radians(tht))
b0 = -np.arcsin(cb)          # bottom: cos(thb) = -sin(b)
btop = np.arcsin(ct)         # top:    cos(tht) = +sin(b)


def shoot(r0, P0):
    def rhs(s, y):
        r, z, b, vol, area, mom = y
        dz = np.cos(b)
        return [np.sin(b), dz, np.cos(b) / r - (P0 - c * z), np.pi * r * r * dz, 2 * np.pi * r, np.pi * r * r * z * dz]

    def top(s, y):
        return y[1] - H
    top.terminal = True
    top.direction = 1

    def neck(s, y):
        return y[0] - 1e-4
    neck.terminal = True
    sol = solve_ivp(rhs, [0, 20], [r0, 0, b0, 0, 0, 0], events=[top, neck], rtol=1e-12, atol=1e-14, max_step=0.01)
    if sol.status != 1 or len(sol.t_events[0]) == 0:
        return None
    r, z, b, vol, area, mom = sol.y_events[0][0]
    return dict(rt=r, bt=b, V=vol, A=area, M=mom)


def residual(x):
    r0, P0 = x
    sol = shoot(r0, P0)
    if sol is None:
        return [10.0, 10.0]
    return [sol['bt'] - btop, sol['V'] - V]


# Start from the zero-gravity cylinder-like guess and continue in gravity.
from scipy.optimize import fsolve
r0 = np.sqrt(V / (np.pi * H)); P0 = 1.0 / r0
x = np.array([r0, P0])
for cc in np.linspace(0.0, c, 6)[1:] if c != 0 else [0.0]:
    globals()['c'] = cc
    x, info, ier, msg = fsolve(residual, x, xtol=1e-13, full_output=True)
    if ier != 1:
        sys.exit("no convergence at c=%g: %s" % (cc, msg))
r0s, P = x
s = shoot(r0s, P)
Ab, At = np.pi * r0s ** 2, np.pi * s['rt'] ** 2
E = s['A'] - cb * Ab - ct * At + c * s['M']
print(f"r_bottom {r0s:.12g} r_top {s['rt']:.12g} P0 {P:.12g} volume {s['V']:.12g} "
      f"A_free {s['A']:.12g} A_bottom {Ab:.12g} A_top {At:.12g} potential {s['M']:.12g} energy {E:.12g} residual {residual(x)}")
