"""RV-12. Independent zero-gravity plug oracle, using two reflected height graphs.

In L_ref units the ellipse has semi-axes sqrt(AR) and 1/sqrt(AR). On a
polygon inscribed in it, minimize one meniscus's area minus cos(theta)
times its wetted area. A vertical translation changes the volume at fixed
shape. Eliminate that translation analytically, then solve the convex
piecewise-linear graph problem by damped Newton steps. The two graphs have
positive clearance only above v_touch. No drop or sleeve is solved here.
"""
import csv
import json
import math
from pathlib import Path

import numpy as np
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import spsolve
from scipy.spatial import Delaunay
from scipy.special import ellipe, ellipeinc

PROJECT = Path(__file__).resolve().parents[1]


def graph(ar, theta, rings):
    # Triangulate in the unit disk before stretching to the ellipse.
    circles = [np.zeros((1, 2))]
    for k in range(1, rings+1):
        phi = np.arange(6*k)*math.tau/(6*k)
        circles.append(k/rings*np.column_stack((np.cos(phi), np.sin(phi))))
    xy = np.concatenate(circles)
    tri = Delaunay(xy).simplices
    xy *= [math.sqrt(ar), 1/math.sqrt(ar)]
    p, q, r = xy[tri].transpose(1, 0, 2)
    twice = (q[:, 0]-p[:, 0])*(r[:, 1]-p[:, 1]) - (q[:, 1]-p[:, 1])*(r[:, 0]-p[:, 0])
    area = twice*0.5
    if np.any(area <= 0):
        raise ValueError('Inverted triangle in the reference disk')
    # Linear basis gradients on triangles, with the centre fixed at zero
    # to remove the constant null mode during the minimization.
    dy = np.column_stack((q[:, 1]-r[:, 1], r[:, 1]-p[:, 1], p[:, 1]-q[:, 1]))
    dx = np.column_stack((r[:, 0]-q[:, 0], p[:, 0]-r[:, 0], q[:, 0]-p[:, 0]))
    ids = (np.repeat(np.arange(len(tri)), 3), tri.ravel())
    gx, gy = [coo_matrix(((d/twice[:, None]).ravel(), ids), shape=(len(tri), len(xy))).tocsr()[:, 1:]
              for d in (dy, dx)]
    mass = np.bincount(tri.ravel(), weights=np.repeat(area/3, 3))
    rim = xy[-6*rings:]
    ds = np.linalg.norm(np.roll(rim, -1, axis=0)-rim, axis=1)
    wall = np.zeros(len(xy))
    wall[-len(ds):] = (ds+np.roll(ds, 1))/2
    cosine = math.cos(math.radians(theta))
    pressure = -cosine*ds.sum()/area.sum()
    load = (cosine*wall + pressure*mass)[1:]

    def energy(z):
        return area @ np.sqrt(1+(gx@z)**2+(gy@z)**2) - load @ z

    z = np.zeros(len(load))
    for _ in range(60):
        x, y = gx@z, gy@z
        norm = np.sqrt(1+x*x+y*y)
        grad = gx.T@(area*x/norm) + gy.T@(area*y/norm) - load
        if np.max(abs(grad)) < 1e-10:
            break
        weight = area/norm**3
        cross = gx.T@diags(-weight*x*y)@gy
        hessian = gx.T@diags(weight*(1+y*y))@gx + gy.T@diags(weight*(1+x*x))@gy + cross + cross.T
        step = spsolve(hessian, -grad)
        scale = 1.
        before = energy(z)
        while energy(z+scale*step) > before + 1e-4*scale*(grad@step) + 1e-14:
            scale /= 2
            if scale < 1e-10:
                raise RuntimeError('Newton line search stalled')
        z += scale*step
    else:
        raise RuntimeError('Unconverged meniscus')
    h = np.r_[0., z]
    h -= mass@h/area.sum()
    result = dict(rings=rings, triangles=len(tri), pressure_star=float(pressure),
                energy_intercept=float(2*energy(z)), v_touch=float(-2*area.sum()*h.min()),
                max_nodal_residual=float(np.max(abs(grad))))
    return result, xy, h


def compare(points, ar, theta, line, family):
    branch = sorted((float(p['v']), float(p['energy'])) for p in points
                    if float(p['geometry']) == ar and float(p['theta']) == theta
                    and p['family'].startswith(family) and float(p['v']) >= line['v_touch'])
    if not branch:
        return dict(points=0)
    v, e = np.array(branch).T
    # The map's energy is dimensional, its v column already contains V*.
    lref = math.pi/(2*ellipe(1-1/ar**2)*math.sqrt(ar))
    delta = e/lref**2 - (line['energy_intercept'] + v*line['pressure_star'])
    crossings = []
    for i in range(1, len(v)):
        if delta[i-1]*delta[i] < 0:
            crossings.append(float(v[i-1]-delta[i-1]*(v[i]-v[i-1])/(delta[i]-delta[i-1])))
    return dict(points=len(v), v_range=[float(v.min()), float(v.max())],
                map_minus_graph_range=[float(delta.min()), float(delta.max())], crossings=crossings)


def tip_flux_witness():
    """A fixed cut suffices to disprove vertical force balance on a plug graph.

    The required flux across the interior arc is cos(theta)*(S-P*A_tip/A).
    The vertical component of surface tension per unit arc length is <= 1.
    phi is the wall parameter from the tip; alpha is the arc's half-angle.
    """
    ar, phi, alpha = 3., 0.54, 0.78
    a, b = math.sqrt(ar), 1/math.sqrt(ar)
    perimeter = 4*a*ellipe(1-1/ar**2)
    x, y = a*math.cos(phi), b*math.sin(phi)
    radius = y/math.sin(alpha)
    centre = x-radius*math.cos(alpha)
    # On this circular arc the ellipse level is a concave quadratic in
    # cos(angle). Check its maximum, including endpoints, for containment.
    peak = np.clip(centre/(radius*(ar**2-1)), math.cos(alpha), 1.)
    max_level = ((centre+radius*peak)/a)**2 + (radius/b)**2*(1-peak**2)
    if max_level > 1+1e-12:
        raise ValueError('Cut leaves the ellipse')
    wetted = 2*b*ellipeinc(phi, 1-ar**2)
    area = a*b*(phi-math.sin(phi)*math.cos(phi))-radius**2*(alpha-math.sin(alpha)*math.cos(alpha))
    length = 2*radius*alpha
    available = wetted-perimeter*area/(math.pi*a*b)
    return dict(ar=ar, phi_rad=phi, alpha_rad=alpha, max_ellipse_level=float(max_level),
                tip_area=area, wall_length=wetted, cut_length=length, tube_perimeter=perimeter,
                threshold_deg=math.degrees(math.acos(length/available)),
                flux_ratio={str(t): math.cos(math.radians(t))*available/length for t in (10, 15, 20)})


def main():
    with (PROJECT/'data/results/ellipse-map-4/points.csv').open(encoding='utf-8') as stream:
        rows = csv.reader(stream)
        head = [s.split(' [')[0] for s in next(rows)]
        points = [dict(zip(head, row)) for row in rows]
    cases = []
    for ar, theta in ((1., 60), (1.1, 20), (1.5, 10), (1.5, 60),
                      (3., 20), (3., 40), (3., 60), (3., 80)):
        meshes = [graph(ar, theta, n)[0] for n in (8, 16, 32, 64)]
        case = dict(ar=ar, theta_deg=theta, meshes=meshes)
        if ar == 1:
            # Height and volume of the gas-side spherical cap below its rim.
            radius = 1/math.cos(math.radians(theta))
            depth = radius-math.sqrt(radius**2-1)
            v_touch = 2*(math.pi*depth - math.pi*depth**2*(radius-depth/3))
            contact_energy = 4*math.pi*radius*depth - 4*math.pi*depth/radius
            case['circular_exact'] = dict(v_touch=v_touch, pressure_star=-2/radius,
                                          energy_intercept=contact_energy+2*v_touch/radius)
        else:
            case['map_plug'] = compare(points, ar, theta, meshes[-1], '8b59')
            case['map_end_drop'] = compare(points, ar, theta, meshes[-1], '2536')
        cases.append(case)
    print(json.dumps(dict(method='scripts/plug_graph_check.py', map='data/results/ellipse-map-4/points.csv',
                          cases=cases, graph_flux_witness=tip_flux_witness()), indent=2))


if __name__ == '__main__':
    main()
