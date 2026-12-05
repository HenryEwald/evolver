#!/usr/bin/env python3
"""Axisymmetric reference for template 10 (two-layer): a water drop on the
floor z = 0 (Young angle thw) carrying an oil lens on top, in the generated
file's scaled units (water-air tension 1, water Bond 1, gravity along -z).

The generated "box tank" never touches the liquid: only the floor is a
contact surface, so the equilibrium is a sessile water drop whose top is
capped by an oil lens meeting it at a triple ring.

Meridian curves, each started at its own end with tangent angle phi from +r:
  WA  water-air,  from the floor contact (rc, 0), phi0 = 180 - thw
  WO  water-oil,  from the axis (0, zwo), phi0 = 0
  OA  oil-air,    from the axis (0, zoa), phi0 = 0
with dr/ds = cos phi, dz/ds = sin phi and
  sigma (dphi/ds + sin phi / r) = P_left(z) - P_right(z),
left being the side the normal (-sin phi, cos phi) points into.  Fluid
pressures are P_w = pw - rho_w z, P_o = po - rho_o z, air 0.
Unknowns pw, po, rc, zwo, zoa and the three arc lengths; conditions: the
three curve ends meet (4), Neumann balance at the ring (2), both volumes (2).
Energy, in the generator's convention:
  E = s_wa A_wa + s_oa A_oa + s_wo A_wo - s_wa cos(thw) pi rc^2
      + rho_w Int_water z dV + rho_o Int_oil z dV.
usage: lens_drop_ref.py Vw Vo [pw po rc zwo zoa s_wa s_wo s_oa]"""
import sys
import numpy as np
from scipy.integrate import solve_ivp
from scipy.optimize import fsolve

s_wa, s_oa, s_wo = 1.0, 0.41237113402061859, 0.68728522336769771
rho_w, rho_o = 1.0, 0.85134492671057138
thw = np.radians(60.0)
Vw, Vo = float(sys.argv[1]), float(sys.argv[2])


def curve(r0, z0, phi0, s_end, left, right, sigma, full=False):
    """left/right: (p0, rho) of the fluids on each side; air is (0, 0)."""
    def rhs(s, y):
        r, z, phi, area, vol, grav = y
        dp = (left[0] - left[1] * z) - (right[0] - right[1] * z)
        az = np.sin(phi) / r if r > 1e-9 else dp / (2 * sigma)
        k = dp / sigma - az
        return [np.cos(phi), np.sin(phi), k, 2 * np.pi * r, np.pi * r * r * np.sin(phi),
                np.pi * r * r * z * np.sin(phi)]
    y0 = [r0, z0, phi0, 0, 0, 0]
    if r0 == 0:
        k0 = ((left[0] - left[1] * z0) - (right[0] - right[1] * z0)) / (2 * sigma)
        e = 1e-6
        y0 = [e, z0 + k0 * e * e / 2, k0 * e, np.pi * e * e, 0, 0]
        start = e
    else:
        start = 0.0
    sol = solve_ivp(rhs, [start, s_end], y0, rtol=1e-12, atol=1e-14, max_step=0.002)
    return sol.y if full else sol.y[:, -1]


def state(x, full=False):
    pw, po, rc, zwo, zoa, swa, swo, soa = x
    water, oil, air = (pw, rho_w), (po, rho_o), (0.0, 0.0)
    wa = curve(rc, 0.0, np.pi - thw, swa, water, air, s_wa, full)
    wo = curve(0.0, zwo, 0.0, swo, oil, water, s_wo, full)
    oa = curve(0.0, zoa, 0.0, soa, air, oil, s_oa, full)
    return wa, wo, oa


def residual(x):
    pw, po, rc, zwo, zoa, swa, swo, soa = x
    if min(rc, swa, swo, soa) <= 0:
        return [10] * 8
    wa, wo, oa = state(x)
    t = lambda y: np.array([np.cos(y[2]), np.sin(y[2])])
    force = s_wa * t(wa) + s_wo * t(wo) + s_oa * t(oa)
    # closed meridian loops, counter-clockwise: Int pi r^2 dz
    vw = wa[4] - wo[4]
    vo = wo[4] - oa[4]
    return [wa[0] - wo[0], wa[1] - wo[1], oa[0] - wo[0], oa[1] - wo[1],
            force[0], force[1], vw - Vw, vo - Vo]


x0 = np.array([float(v) for v in sys.argv[3:11]]) if len(sys.argv) > 3 else \
    np.array([1.2, 1.0, 0.75, 0.35, 0.55, 0.5, 0.6, 0.8])
x, info, ier, msg = fsolve(residual, x0, xtol=1e-13, full_output=True)
if ier != 1:
    sys.exit(f"no convergence: {msg} residual {residual(x)}")
wa, wo, oa = state(x)
pw, po, rc, zwo, zoa = x[:5]
gw = wa[5] - wo[5]
go = wo[5] - oa[5]
E = s_wa * wa[3] + s_oa * oa[3] + s_wo * wo[3] - s_wa * np.cos(thw) * np.pi * rc * rc + rho_w * gw + rho_o * go


def ang(a, b):
    return np.degrees(np.arccos(np.clip(np.cos(a - b), -1, 1)))


# angles at the ring between the outward tangents (pointing back along each curve)
ow, oo, oa_ = wa[2] + np.pi, wo[2] + np.pi, oa[2] + np.pi
print(f"pw {pw:.12g} po {po:.12g} floor_r {rc:.12g} apex_wo {zwo:.12g} apex_oa {zoa:.12g}")
print(f"ring r {wo[0]:.12g} z {wo[1]:.12g}  angles water {ang(ow, oo):.6f} oil {ang(oo, oa_):.6f} air {ang(oa_, ow):.6f}")
print(f"A_wa {wa[3]:.12g} A_wo {wo[3]:.12g} A_oa {oa[3]:.12g} wet {np.pi*rc*rc:.12g} G_w {gw:.12g} G_o {go:.12g}")
print(f"energy {E:.12g} residual {np.max(np.abs(residual(x))):.2e}")
# profile sanity: extents, and the closest approach of two curves away from the ring
fw = state(x, full=True)
ring = np.array([wo[0], wo[1]])
for name, c in zip(("WA", "WO", "OA"), fw):
    print(f"{name} r {c[0].min():.6f}..{c[0].max():.6f} z {c[1].min():.6f}..{c[1].max():.6f} points {c.shape[1]}")
names = ("WA", "WO", "OA")
for i in range(3):
    for j in range(i + 1, 3):
        a = fw[i][:2].T
        b = fw[j][:2].T
        a = a[np.linalg.norm(a - ring, axis=1) > 0.05]
        b = b[np.linalg.norm(b - ring, axis=1) > 0.05]
        d = np.min(np.linalg.norm(a[:, None, :] - b[None, :, :], axis=2))
        print(f"min distance {names[i]}-{names[j]} beyond 0.05 of the ring {d:.4f}")
