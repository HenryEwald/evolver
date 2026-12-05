"""Finite-volume Ritz trial for template 17's wall drop. Requires NumPy and SciPy.

Usage: python elliptic_drop_ritz.py angle_deg polynomial_order [quadrature_order]

Use reflections in y and z, covering the quarter drop with 0<v<1 and
0<t<pi/2. The wall is (a cos(phi), b sin(phi), L sin(t)); the free surface
is displaced in -x by h. The contact line v=1 has h=0. Set phi=v*w(t).
The volume fixes the amplitude of h exactly for the quadrature used.
The area integrands are the norms of the respective tangent cross products.
Report the smallest curvature within this finite-dimensional trial space.
"""
import sys
from math import pi
import numpy as np
from numpy.polynomial.legendre import leggauss
from scipy.optimize import minimize

a, b, volume, sigma = 1.2970467848202889, 0.64852339241014445, 0.2, 72.75
theta = float(sys.argv[1])
order = int(sys.argv[2])
points, weights = leggauss(int(sys.argv[3]) if len(sys.argv) > 3 else 32)
v = (points[:, None] + 1)/2
t = (points[None, :] + 1)*pi/4
weight = weights[:, None]*weights[None, :]*pi/8
c, s = np.cos(t), np.sin(t)
X, Z = (v*c)**2, s**2
powers = [(i, n-i) for n in range(1,order+1) for i in range(n+1)]

def evaluate(params, details=False):
    length = np.exp(params[0])
    shape = sum(params[i+1]*Z**i for i in range(order+1))
    shape_t = sum(i*params[i+1]*Z**(i-1)*2*s*c for i in range(1,order+1))
    width = c*np.exp(shape)
    width_t = np.exp(shape)*(-s+c*shape_t)
    phi = v*width
    phi_t = v*width_t
    log_h = np.zeros_like(X, dtype=params.dtype)
    log_hv = log_h.copy()
    log_ht = log_h.copy()
    for coeff,(i,j) in zip(params[order+2:], powers):
        term = coeff*X**i*Z**j
        log_h += term
        log_hv += 2*i*term/v
        log_ht += term*(-2*i*s/c + 2*j*c/s)
    raw = np.exp(log_h)
    h = raw*(1-v*v)*c*c
    hv = h*log_hv - 2*v*c*c*raw
    ht = h*log_ht - 2*(1-v*v)*s*c*raw
    zt = length*c
    bx = b*np.cos(phi)
    ax = -a*np.sin(phi)
    jac = bx*width*zt
    height = volume/(4*np.sum(weight*jac*h))
    hv, ht = height*hv, height*ht
    area = np.sqrt(zt**2*((ax*width-hv)**2+(bx*width)**2) +
                   bx**2*(width*ht-phi_t*hv)**2)
    wet = np.sqrt(ax**2+bx**2)*width*zt
    energy = 4*sigma*np.sum(weight*(area - np.cos(np.deg2rad(theta))*wet))
    if details:
        return energy, 2*length, np.max(width), height
    return energy

initial = np.zeros(order+2+len(powers))
initial[1] = -0.3
res=minimize(evaluate,initial,jac='cs',method='L-BFGS-B',
             bounds=[(-1.5,1.5),(-2,0.4)]+[(-4,4)]*(len(initial)-2),
             options={'ftol':1e-14,'gtol':1e-8,'maxiter':2000,'maxls':40})
if not res.success:
    raise RuntimeError(res.message)
energy, span, max_angle, height = evaluate(res.x, True)
if max_angle >= pi/2:
    raise ValueError("Footprint exceeds the single-valued x(y,z) chart")
if any(min(x-lo, hi-x) < 1e-5 for x,(lo,hi) in
       zip(res.x, [(-1.5,1.5),(-2,0.4)]+[(-4,4)]*(len(initial)-2))):
    raise ValueError("A coefficient hit its search bound")


def gradient(x):
    return np.array([evaluate(x + 1j*1e-20*d).imag/1e-20 for d in np.eye(len(x))])


delta = 1e-5
hessian = np.array([(gradient(res.x+delta*d)-gradient(res.x-delta*d))/(2*delta)
                    for d in np.eye(len(res.x))])
curvature = np.linalg.eigvalsh((hessian+hessian.T)/2)[0]
print(f"theta {theta:g} order {order} E {energy:.10f} span {span:.9f} "
      f"gradient_inf {np.max(abs(res.jac)):.3g} min_curvature {curvature:.6g}")
