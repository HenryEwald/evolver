#!/usr/bin/env python3
"""Axisymmetric reference for template 13 (spline tank): a liquid fill on a
flat floor (z = 0, Young angle 90 deg, so no floor term) inside the revolved
wall r = R(z), Young angle thw on the wall, gravity along -z with Bond c.

The generated wall formula (constraint 3 of 13-spline-tank.fe) is a
piecewise quadratic in t = 2 z / h - 1 - 2k; its three pieces are the same
polynomial, so R(z) = a + b t + c2 t^2 with t = 2 z / h - 1 on 0 <= z <= 3h.

Energy, in the generator's convention:
  E = A_free - cos(thw) A_wall + c * Integral z dV.
Meniscus profile from the apex: arc length s, tangent angle phi from +r,
  dr/ds = cos phi, dz/ds = sin phi, dphi/ds = 2 H0 + c (z - z0) - sin phi / r.
usage: spline_tank_ref.py V thw c"""
import sys
import numpy as np
from scipy.integrate import solve_ivp, quad
from scipy.optimize import fsolve

V, thw, cb = map(float, sys.argv[1:4])
h = 0.36660022309391549
a, b1, c2 = 0.38584673480634596, 0.020163012270165332, 0.00091650055773491912
zmax = 1.0998006692817464


def R(z):
    t = 2 * z / h - 1
    return a + b1 * t + c2 * t * t


def dR(z):
    t = 2 * z / h - 1
    return (b1 + 2 * c2 * t) * 2 / h


def shoot(z0, H0):
    def rhs(s, y):
        r, z, phi, area, i2, g2 = y
        cp, sp = np.cos(phi), np.sin(phi)
        return [cp, sp, 2 * H0 + cb * (z - z0) - sp / r, 2 * np.pi * r, 2 * np.pi * r * z * cp, np.pi * r * z * z * cp]

    def wall(s, y):
        return y[0] - R(y[1])
    wall.terminal = True
    wall.direction = 1
    s0 = 1e-7
    y0 = [s0, z0 + H0 * s0 * s0 / 2, H0 * s0, np.pi * s0 * s0, np.pi * s0 * s0 * z0, np.pi * s0 * s0 * z0 * z0 / 2]
    sol = solve_ivp(rhs, [s0, 5], y0, events=wall, rtol=1e-12, atol=1e-14, max_step=0.002)
    if sol.status != 1:
        return None
    r, z, phi, area, i2, g2 = sol.y_events[0][0]
    T = np.array([np.cos(phi), np.sin(phi)])
    W = np.array([dR(z), 1.0]) / np.hypot(dR(z), 1.0)
    theta = np.degrees(np.arccos(np.clip(T @ W, -1, 1)))
    vtank = quad(lambda zz: np.pi * R(zz) ** 2, 0, z, epsabs=1e-14, epsrel=1e-13)[0]
    gtank = quad(lambda zz: np.pi * R(zz) ** 2 * zz, 0, z, epsabs=1e-14, epsrel=1e-13)[0]
    awall = quad(lambda zz: 2 * np.pi * R(zz) * np.hypot(1, dR(zz)), 0, z, epsabs=1e-14, epsrel=1e-13)[0]
    vol = vtank - z * np.pi * r * r + i2
    grav = gtank - np.pi * r * r * z * z / 2 + g2
    E = area - np.cos(np.radians(thw)) * awall + cb * grav
    return dict(r=r, z=z, theta=theta, V=vol, A=area, Awall=awall, G=grav, E=E, L=2 * np.pi * r)


def res(x):
    s = shoot(*x)
    if s is None:
        return [10, 10]
    return [s['theta'] - thw, s['V'] - V]


x = np.array([0.6, 1.0])
for cc in (np.linspace(0, cb, 5) if cb else [0.0]):
    globals()['cb'] = cc
    x, info, ier, msg = fsolve(res, x, xtol=1e-13, full_output=True)
    if ier != 1:
        sys.exit(f"no convergence at c={cc}: {msg}")
s = shoot(*x)
print(f"apex z0 {x[0]:.12g} H0 {x[1]:.12g} contact r {s['r']:.12g} z {s['z']:.12g} angle {s['theta']:.10g} "
      f"volume {s['V']:.12g} A_free {s['A']:.12g} A_wall {s['Awall']:.12g} contact_length {s['L']:.12g} "
      f"potential {s['G']:.12g} energy {s['E']:.12g} residual {res(x)}")
