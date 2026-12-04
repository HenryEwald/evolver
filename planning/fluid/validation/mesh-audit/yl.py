#!/usr/bin/env python3
"""Axisymmetric Young-Laplace references for sessile and pendant drops.

Units: lengths in model units, tension 1, Bond parameter c = drho*g*L0^2/sigma
(the Design templates use bond_Water = 1, so c = 1).

Energy convention matches the Design generator:
  E = A_free - cos(theta) * A_wet + c * Integral( height above plate ) dV
for a sessile drop (gravity toward the plate), and for a pendant drop the
plate is above the liquid so height above plate is negative:
  E = A_free - cos(theta) * A_wet + c * Integral( z ) dV,  z <= 0.
"""
import sys
import numpy as np
from scipy.integrate import solve_ivp
from scipy.optimize import brentq


def profile(b, c, theta_deg, sign, smax=50.0):
    """Integrate from the apex. sign=+1 sessile (apex on top, gravity
    increases curvature with depth), sign=-1 pendant (apex at bottom).
    State: x, z (distance from apex toward plate), phi, V, A, M
    where M = Integral z * pi x^2 dz (first moment from apex)."""
    th = np.radians(theta_deg)
    # sessile: stop when phi reaches theta; pendant: stop at phi = pi - theta
    target = th if sign > 0 else np.pi - th

    def rhs(s, y):
        x, z, phi, V, A, M = y
        sp = np.sin(phi)
        k = 2.0 / b + sign * c * z - (sp / x if x > 1e-12 else 1.0 / b)
        dz = sp
        return [np.cos(phi), dz, k, np.pi * x * x * dz, 2 * np.pi * x, np.pi * x * x * z * dz]

    def ev(s, y):
        return y[2] - target
    ev.terminal = True
    ev.direction = 1
    s0 = 1e-7
    y0 = [s0, s0 * s0 / (2 * b), s0 / b, 0.0, np.pi * s0 * s0, 0.0]
    sol = solve_ivp(rhs, [s0, smax], y0, events=ev, rtol=1e-12, atol=1e-14, max_step=0.01)
    if sol.status != 1:
        return None
    x, z, phi, V, A, M = sol.y_events[0][0]
    return dict(x=x, h=z, V=V, A=A, M=M)


def solve(V, theta, c, sign):
    def f(logb):
        p = profile(np.exp(logb), c, theta, sign)
        if p is None:
            return 1e3
        return p['V'] - V
    # scan for a bracket
    grid = np.linspace(np.log(0.05), np.log(20), 200)
    vals = [f(g) for g in grid]
    for i in range(len(grid) - 1):
        if np.sign(vals[i]) != np.sign(vals[i + 1]) and abs(vals[i]) < 1e2 and abs(vals[i + 1]) < 1e2:
            lb = brentq(f, grid[i], grid[i + 1], xtol=1e-14)
            b = np.exp(lb)
            p = profile(b, c, theta, sign)
            th = np.radians(theta)
            Awet = np.pi * p['x'] ** 2
            if sign > 0:
                # height above plate = h - z;  Int (h - z) dV = h V - M
                pot = p['h'] * p['V'] - p['M']
            else:
                # pendant: apex at bottom, plate at height h above apex;
                # height above plate = z - h (negative)
                pot = p['M'] - p['h'] * p['V']
            E = p['A'] - np.cos(th) * Awet + c * pot
            # pressure inside minus outside at the plate (contact line)
            P_apex = 2.0 / b
            return dict(b=b, contact_radius=p['x'], height=p['h'], volume=p['V'],
                        A_free=p['A'], A_wet=Awet, potential=pot, energy=E, apex_pressure=P_apex)
    return None


if __name__ == '__main__':
    V = float(sys.argv[1]); theta = float(sys.argv[2]); c = float(sys.argv[3])
    sign = 1 if (len(sys.argv) < 5 or sys.argv[4] == 'sessile') else -1
    r = solve(V, theta, c, sign)
    for k, v in r.items():
        print(f"{k} {v:.12g}")
