"""Finite-volume Ritz trial for template 17's wall drop. Requires NumPy and SciPy.

Usage: python elliptic_drop_ritz.py angle_deg polynomial_order [quadrature_order]

The wall is (a cos(phi), b sin(phi), L sin(t)). The free surface is displaced
in -x by h, with h=0 along the footprint. Use phi=center(t)+v*width(t) on
-1<v<1, -pi/2<t<pi/2. Volume fixes the amplitude of h. Minimize on a quarter
drop by reflection, then test additional symmetry-breaking directions on the
whole drop. Axial translation is omitted by centering the two tips about z=0.
"""
import sys
from math import pi

import numpy as np
from numpy.polynomial.legendre import leggauss
from scipy.optimize import minimize

a, b, volume, sigma = 1.2970467848202889, 0.64852339241014445, 0.2, 72.75
theta = float(sys.argv[1])
order = int(sys.argv[2])
quadrature = int(sys.argv[3]) if len(sys.argv) > 3 else 32
powers = [(i, n-i) for n in range(1, order+1) for i in range(n+1)]
odd_powers = [(i, j) for i in range(4) for j in range(4-i) if i % 2 or j % 2]


def functional(whole):
    nodes, weights = leggauss(2*quadrature if whole else quadrature)
    v = nodes[:, None] if whole else (1+nodes[:, None])/2
    t = nodes[None, :]*pi/2 if whole else (1+nodes[None, :])*pi/4
    # Includes all four quadrants, either directly or by reflection.
    weight = weights[:, None]*weights[None, :]*pi/2
    c, s = np.cos(t), np.sin(t)
    lateral, axial = v*c, s
    X, Z = lateral**2, axial**2

    def evaluate(params, odd=None, details=False):
        length = np.exp(params[0])
        shape = sum(params[i+1]*Z**i for i in range(order+1))
        shape_t = sum(i*params[i+1]*Z**(i-1)*2*s*c for i in range(1, order+1))
        center = center_t = 0
        log_h = np.zeros_like(X, dtype=np.result_type(params, odd if whole else 0.0))
        log_hv, log_ht = log_h.copy(), log_h.copy()
        for coeff, (i, j) in zip(params[order+2:], powers):
            term = coeff*X**i*Z**j
            log_h += term
            log_hv += 2*i*term/v
            log_ht += term*(-2*i*s/c + 2*j*c/s)
        if whole:
            center = odd[0] + odd[1]*s + odd[2]*s**2
            center_t = (odd[1] + 2*odd[2]*s)*c
            shape = shape + odd[3]*s + odd[4]*s**3
            shape_t = shape_t + (odd[3] + 3*odd[4]*s**2)*c
            for coeff, (i, j) in zip(odd[5:], odd_powers):
                term = coeff*lateral**i*axial**j
                log_h += term
                log_hv += i*term/v
                log_ht += term*(-i*s/c + j*c/s)

        width = c*np.exp(shape)
        width_t = np.exp(shape)*(-s+c*shape_t)
        phi = center + v*width
        phi_t = center_t + v*width_t
        raw = np.exp(log_h)
        h = raw*(1-v*v)*c*c
        hv = h*log_hv - 2*v*c*c*raw
        ht = h*log_ht - 2*(1-v*v)*s*c*raw
        zt = length*c
        dx_dphi, dy_dphi = -a*np.sin(phi), b*np.cos(phi)
        height = volume/np.sum(weight*dy_dphi*width*zt*h)
        hv, ht = height*hv, height*ht
        # Norm of the surface tangent cross product in (v,t) coordinates.
        area = np.sqrt(zt**2*((dx_dphi*width-hv)**2 + (dy_dphi*width)**2)
                       + dy_dphi**2*(width*ht-phi_t*hv)**2)
        wet = np.sqrt(dx_dphi**2+dy_dphi**2)*width*zt
        energy = sigma*np.sum(weight*(area-np.cos(np.deg2rad(theta))*wet))
        if details:
            return energy, 2*length, np.max(np.abs(center)+width)
        return energy

    return evaluate


def curvature(energy, x):
    directions = np.eye(len(x))

    def gradient(point):
        return np.array([energy(point+1j*1e-20*d).imag/1e-20 for d in directions])

    h = 1e-5
    hessian = np.array([(gradient(x+h*d)-gradient(x-h*d))/(2*h) for d in directions])
    return np.max(np.abs(gradient(x))), np.linalg.eigvalsh((hessian+hessian.T)/2)[0]


quarter = functional(False)
initial = np.zeros(order+2+len(powers))
initial[1] = -0.3
bounds = [(-1.5, 1.5), (-2, 0.4)] + [(-4, 4)]*(len(initial)-2)
res = minimize(quarter, initial, jac='cs', method='L-BFGS-B', bounds=bounds,
               options={'ftol': 1e-14, 'gtol': 1e-8, 'maxiter': 2000, 'maxls': 40})
if not res.success:
    raise RuntimeError(res.message)
energy, span, max_angle = quarter(res.x, details=True)
if max_angle >= pi/2 or any(min(x-lo, hi-x) < 1e-5 for x, (lo, hi) in zip(res.x, bounds)):
    raise ValueError("Optimum is outside the chart or at a search bound")

grad, smallest = curvature(quarter, res.x)
whole = functional(True)
zeros = np.zeros(5+len(odd_powers))
if abs(whole(res.x, zeros)-energy) > 1e-7:
    raise ValueError("Whole-drop quadrature disagrees with quarter-drop energy")
odd_grad, odd_smallest = curvature(lambda odd: whole(res.x, odd), zeros)
print(f"theta {theta:g} order {order} E {energy:.10f} span {span:.9f} "
      f"gradient_inf {grad:.3g} min_curvature {smallest:.6g} "
      f"odd_modes {len(zeros)} odd_gradient_inf {odd_grad:.3g} "
      f"odd_min_curvature {odd_smallest:.6g}")
