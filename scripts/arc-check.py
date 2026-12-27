"""Check edge_length and the circular and spherical arc methods on single edges, spherical_area on single facets,
arc tangents by popping a vertex, and regular polygons on spheres.

py -3 scripts/arc-check.py <evolver CLI>

Energies are compared with 50-digit values, forces and Hessian eigenvalues with 50-digit central differences.
"""
from concurrent.futures import ThreadPoolExecutor
from decimal import Decimal as D, getcontext
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
os.environ.setdefault('EVOLVER_THREAD_LIMIT', '0')  # threads on small meshes, too

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evarc'))
NUMBER = r'[-+]?(?:\d[\d.]*(?:e[-+]?\d+)?|nan|inf)'
DIGITS = 50


def run(name, text, commands, threads=1):
    folder = Path(tempfile.mkdtemp(prefix=re.sub(r'[^\w.]+', '-', name) + '-', dir=work))
    (folder/'m.fe').write_text(text)
    p = subprocess.run([exe, f'-p{threads}', 'm.fe'], input='\n'.join(commands) + '\nq\nq\n', text=True, cwd=folder,
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, errors='replace')
    return p.stdout + (f'\nERROR exit {p.returncode}' if p.returncode else '')


def got(tag, text):
    return [float(x) for x in re.findall(f'@{tag}=({NUMBER})', text)]


def near(a, b, bound):
    scale = max([1.0] + [abs(x) for x in b])
    return len(a) == len(b) and all(abs(x - y) <= bound*scale for x, y in zip(a, b))


# ---- exact values ----
def dot(a, b):
    return sum((x*y for x, y in zip(a, b)), D(0))


def atan(x):
    if abs(x) > D('0.05'):
        return 2*atan(x/(1 + (1 + x*x).sqrt()))
    total, power, n = D(0), x, 1
    while abs(power) > D(10)**-(DIGITS + 5):
        total += power/n
        power *= -x*x
        n += 2
    return total


def angle_of(s, c):
    """Angle in (-pi,pi) with this sine and cosine, up to a common factor."""
    r = (s*s + c*c).sqrt()
    return 2*atan(s/(r + c)) if c > -r*D('0.999999') else D(0)


def split(p):
    return [q - r for q, r in zip(p[1], p[0])], [q - r for q, r in zip(p[2], p[1])], [q - r for q, r in zip(p[2], p[0])]


def arc_length(p):
    a, b, c = split(p)
    chord, aa, bb, ab = dot(c, c).sqrt(), dot(a, a), dot(b, b), dot(a, b)
    if not aa or not bb or not chord:
        return chord
    s = max(D(0), aa*bb - ab*ab).sqrt()
    if s < D(10)**-22*ab:                       # th/sin(th) is 1 + th^2/6
        return chord
    return chord*angle_of(s, ab)/(s/(aa*bb).sqrt())


def arc_area(p, symmetric=False):
    a, b, c = split(p)
    aa, bb, ab, s = dot(a, a), dot(b, b), dot(a, b), a[0]*b[1] - a[1]*b[0]
    base = (p[0][0]*p[2][1] - p[0][1]*p[2][0])/2 if symmetric else -c[0]*(p[2][1] + p[0][1])/2
    if not aa or not bb or not dot(c, c):
        return base
    r = (aa*bb).sqrt()
    if abs(s) < D(10)**-8*ab:                    # (th - sin cos)/sin^2 = 2/3 th + 4/45 th^3 + 4/315 th^5
        th = s/ab*(1 - (s/ab)**2/3)
        return dot(c, c)/4*(2*th/3 + 4*th**3/45) + base
    return dot(c, c)/4*(angle_of(s, ab) - s*ab/(r*r))/(s*s/(r*r)) + base


def straight(p):
    c = [q - r for q, r in zip(p[-1], p[0])]
    return dot(c, c).sqrt()


def derivatives(f, points, free):
    """Energy, gradient and Hessian by the coordinates of the free points."""
    getcontext().prec = DIGITS
    p = [[D(x) for x in q] for q in points]
    dim, h = len(p[0]), D(10)**-12
    var = [(k, i) for k in free for i in range(dim)]

    def at(*steps):
        q = [list(r) for r in p]
        for (k, i), s in steps:
            q[k][i] += s*h
        return f(q)
    e = at()
    grad = [float((at((v, 1)) - at((v, -1)))/(2*h)) for v in var]
    hess = [[float((at((v, 1), (w, 1)) - at((v, 1), (w, -1)) - at((v, -1), (w, 1)) + at((v, -1), (w, -1)))/(4*h*h))
             for w in var] for v in var]
    return float(e), grad, hess


def eigen(m):
    """Eigenvalues of a symmetric matrix by Jacobi rotations."""
    m, n = [list(r) for r in m], len(m)
    for _ in range(60):
        for i in range(n):
            for j in range(i):
                if abs(m[i][j]) > 1e-300:
                    t = 0.5*math.atan2(2*m[i][j], m[j][j] - m[i][i])
                    c, s = math.cos(t), math.sin(t)
                    for k in range(n):
                        m[k][i], m[k][j] = c*m[k][i] - s*m[k][j], s*m[k][i] + c*m[k][j]
                    for k in range(n):
                        m[i][k], m[j][k] = c*m[i][k] - s*m[j][k], s*m[i][k] + c*m[j][k]
    return sorted(m[i][i] for i in range(n))


# ---- datafiles: point 1 is the tail, 2 the head, 3 the midpoint ----
def model(method, points, free, head='', line='', kind='energy', quadratic=True):
    """points are tail, midpoint, head, or tail, head in the linear model."""
    order = (0, 2, 1) if len(points) == 3 else (0, 1)
    text = f'STRING\nspace_dimension {len(points[0])}\n' + ('quadratic\n' if quadratic else '') + head
    text += f'quantity arc {kind} method {method} global {line}\nvertices\n'
    for n, k in enumerate(order, 1):
        text += f'{n} {" ".join(str(x) for x in points[k])} {"" if k in free else "fixed"}\n'
    return text + f'edges\n1 1 2 {"3" if len(points) == 3 else ""} tension 0\n'


cases = {}


def exact(name, method, f, points, free, head='', bound=1e-7, factor=1, line='', quadratic=True):
    def check():
        e, grad, hess = derivatives(f, points, free)
        ids = {0: 1, 1: 3, 2: 2} if len(points) == 3 else {0: 1, 1: 2}
        n, dim = len(grad), len(points[0])
        text = run(name, model(method, points, free, head, line, quadratic=quadratic),
                   ['printf "@e=%.17g\\n",arc.value', 'hessian_normal off', f'ritz(-1000.5,{n})', 'm 0', 'g 1']
                   + [f'printf "@f=%.15g\\n",vertex[{ids[k]}].__force[{i + 1}]' for k in free for i in range(dim)])
        eig = sorted(float(x) for x in re.findall(rf'^\s+\d+\.\s+({NUMBER})\s*$', text, re.M))
        good = 'ERROR' not in text and near(got('e', text), [factor*e], 1e-13) \
            and near(got('f', text), [-factor*x for x in grad], 1e-9) \
            and near(eig, [factor*x for x in eigen(hess)], bound)
        return good, f'want {e} {[-x for x in grad]} {eigen(hess)}, got {got("e", text)} {got("f", text)} {eig} {text[-300:]}'
    cases[name] = check


def says(name, text, commands, values, errors=(), bound=1e-13, threads=1):
    """The printed @e values, and exactly these error numbers."""
    def check():
        out = run(name, text, commands, threads)
        found = re.findall(r'ERROR (\w+)', out)
        return near(got('e', out), list(values), bound) and set(errors) == set(found) - {'1325'}, out[-900:]
    cases[name] = check


# FIX-291: length in any dimension, from nearly straight to nearly closed arcs
def bent(angle, r=1.0, middle=0.5):
    """Tail, midpoint, head of an arc that turns by this angle, in the plane."""
    return [(round(r*math.sin(t*angle), 15), round(r*(1 - math.cos(t*angle)), 15)) for t in (0, middle, 1)]


def lift(points, dim):
    """The same shape in a tilted plane."""
    if dim == 2:
        return points
    u, v = ((0.6, 0, 0.8), (-0.48, 0.8, 0.36)) if dim == 3 else ((0.5, 0.5, 0.5, 0.5), (0.5, -0.5, 0.5, -0.5))
    return [tuple(round(x*p + y*q, 15) for p, q in zip(u, v)) for x, y in points]


ALL = (0, 1, 2)
for dim in (2, 3, 4):
    for angle in (0.2, 1.5, 1.98, 2.2, 3.5, 5.5):
        for middle in (0.5, 0.3):
            exact(f'arc length {dim}D turn {angle:g} middle {middle:g}', 'circular_arc_length', arc_length,
                  lift(bent(angle, 1.0, middle), dim), ALL)
exact('arc length vertical', 'circular_arc_length', arc_length, [(1, 2, 0), (1, 2, .5), (1, 2, 2)], ALL)
exact('arc length xz half circle', 'circular_arc_length', arc_length, [(-1, 0, 0), (0, 0, 1), (1, 0, 0)], ALL)
exact('arc length straight', 'circular_arc_length', arc_length, [(0, 0), (.3, .4), (1.2, 1.6)], ALL)
exact('arc length nearly straight', 'circular_arc_length', arc_length, [(0, 0, 0), (1, 1e-7, 0), (2, 0, 0)], ALL)
exact('arc length density', 'circular_arc_length', arc_length, lift(bent(1.5), 3), ALL, factor=3, line='modulus 3')
exact('arc length 1D', 'circular_arc_length', arc_length, [(0,), (1,), (3,)], ALL)

# Area, in the plane
for angle in (0.05, 0.19, 0.21, 1.5, 3.5, 5.5):
    for middle in (0.5, 0.3):
        exact(f'arc area turn {angle:g} middle {middle:g}', 'circular_arc_area', arc_area, bent(angle, 1.0, middle), ALL)
        exact(f'arc area symmetric turn {angle:g} middle {middle:g}', 'circular_arc_area',
              lambda p: arc_area(p, True), bent(-angle, 1.0, middle), ALL, head='symmetric_content\n')

# Coincident points: with the midpoint on an end the edge is its chord
SHOW = ['printf "@e=%.17g\\n",arc.value']
STEP = ['m 0', 'g 1']
FORCES = [f'printf "@e=%.15g @e=%.15g\\n",vertex[{k}].__force[1],vertex[{k}].__force[2]' for k in (1, 2, 3)]
RITZ = ['hessian_normal off', 'ritz(-1000.5,2)']


def finite(name, text, commands, values, threads=1):
    """Values, no error and no nan anywhere, also in the Hessian."""
    def check():
        out = run(name, text, commands + RITZ, threads)
        return near(got('e', out), list(values), 1e-13) and not re.search(r'(?i)\bnan\b|\binf\b|ERROR|\b2548\b', out), out[-900:]
    cases[name] = check


END = [(0, 1), (0, 1), (3, 5)]
finite('arc length midpoint on tail', model('circular_arc_length', END, ALL), SHOW + STEP + FORCES,
       (5, .6, .8, -.6, -.8, 0, 0))
finite('arc area midpoint on tail', model('circular_arc_area', END, ALL), SHOW + STEP + FORCES,
       (-9, -3, 1.5, 3, 1.5, 0, 0))
for m in ('circular_arc_length', 'circular_arc_area', 'edge_length', 'spherical_arc_length'):
    finite(f'{m} all coincide', model(m, [(0, 0)]*3, ALL), SHOW + STEP + FORCES, [0]*7)
finite('arc length closed', model('circular_arc_length', [(0, 0), (1, 0), (0, 0)], ALL), SHOW + STEP + FORCES, [0]*7)
finite('arc area closed', model('circular_arc_area', [(0, 2), (1, 0), (0, 2)], ALL), SHOW + STEP + FORCES,
       (0, -2, 0, 2, 0, 0, 0))
FOLD = model('circular_arc_length', [(0, 0), (3, 0), (2, 0)], ALL)
for what, commands in (('force', STEP), ('hessian', RITZ)):
    says(f'arc length folded, {what}', FOLD, commands, (), ['8764'])

# FIX-290: a linear or Lagrange edge of length 0 has no force and no stiffness
for lagrange in ('', 'lagrange 2', 'lagrange 4'):
    for m in ('edge_length', 'circular_arc_length') if not lagrange else ('edge_length',):
        text = model(m, [(0, 0), (0, 0)], (0, 1), quadratic=False)
        finite(f'{m} {lagrange} zero length', text, [lagrange] + SHOW + STEP + FORCES[:2], [0]*5)
finite('string zero length', 'STRING\nspace_dimension 2\nvertices\n1 0 0\n2 0 0\n3 1 0 fixed\nedges\n1 1 2\n2 2 3\n',
       RITZ + ['m 0.1', 'g 1', 'printf "@e=%.15g @e=%.15g @e=%.15g\\n",total_length,vertex[1].x,vertex[2].x'], (1, 0, .1))
for p in ([(0, 0, 1), (.6, 0, .2)], [(1, 2), (4, 6)]):
    exact(f'edge length {len(p[0])}D', 'edge_length', straight, p, (0, 1), quadratic=False)

# FIX-292
for kind in ('energy', 'fixed = 0', 'info_only'):
    says(f'arc area 3D {kind}', model('circular_arc_area', lift(bent(1.5), 3), ALL, kind=kind), ['recalc'], (), ['8765'])
says('arc area 3D linear', model('circular_arc_area', [(0, 1, 5), (3, 5, 7)], (0, 1), quadratic=False), SHOW, (-9,))
says('arc area 3D made quadratic', model('circular_arc_area', [(0, 1, 5), (3, 5, 7)], (0, 1), quadratic=False),
     ['quadratic', 'recalc'], (), ['8765'])

# FIX-293: measuring moves nothing, and a step centers only free midpoints
OFF = [(-1, 0), (.6, .8), (1, 0)]
WHERE = ['printf "@e=%.17g @e=%.17g\\n",vertex[3].x,vertex[3].y']
MEASURE = ['recalc', *SHOW, 'recalc', *WHERE]
for kind in ('energy', 'info_only', 'fixed = 3'):
    for free in ((), (1,)):
        says(f'measure {kind} midpoint {"free" if free else "fixed"}', model('circular_arc_length', OFF, free, kind=kind),
             MEASURE, (math.pi, .6, .8))
says('step, midpoint fixed', model('circular_arc_length', OFF, (0,)), ['m 0', 'g 3'] + WHERE, (.6, .8))
says('step, midpoint free', model('circular_arc_length', OFF, (1,)), ['m 0', 'g 1'] + SHOW + WHERE, (math.pi, 0, 1), bound=1e-12)
says('step, only measured', model('circular_arc_length', OFF, (1,), kind='info_only'), ['m 0', 'g 1'] + WHERE, (.6, .8))
LINE = 'constraint 1\nformula: x = 0.6\n'
says('step, midpoint on a constraint', model('circular_arc_length', OFF, (1,), head=LINE).replace('0.8 \n', '0.8 constraint 1\n'),
     ['m 0', 'g 1'] + WHERE, (.6, .8))
tilted = lift([(-1, 0), (.6, .8), (1, 0)], 3)
says('step, midpoint free 3D', model('circular_arc_length', tilted, (1,)), ['m 0', 'g 1', *SHOW,
     'printf "@e=%.17g @e=%.17g @e=%.17g\\n",vertex[3].x,vertex[3].y,vertex[3].z'], (math.pi, *lift([(0, 1)], 3)[0]), bound=1e-12)
says('torus step', 'STRING\ntorus\nspace_dimension 2\nperiods\n4 0\n0 4\nquadratic\n'
     'quantity arc energy method circular_arc_length global\nvertices\n1 3 1 fixed\n2 1 1 fixed\n3 4.6 1.8\n'
     'edges\n1 1 2 3 + * tension 0\n', ['m 0', 'g 1'] + SHOW + WHERE, (math.pi, 4, 2), bound=1e-12)

# FIX-294: outside the linear model the value is the plain length, also as the default length
for threads in (1, 2):
    for order in ('quadratic', 'lagrange 3'):
        def compare(order=order, threads=threads):
            values = []
            for m in ('spherical_arc_length', 'edge_length'):
                text = 'STRING\nspace_dimension 3\nlength_method_name "%s"\nvertices\n1 1 0 0\n2 0 1 0\nedges\n1 1 2\n' % m
                out = run(f'spherical {order} {m}', text, [order, 'set vertex y y+0.1 where id == 3', 'recalc',
                          'printf "@e=%.15g @e=%.15g @e=%.15g\\n",total_length,total_energy,edge[1].length'], threads)
                values.append(got('e', out))
            return len(values[0]) == 3 and values[0][0] > 1 and values[0] == values[1], str(values)
        cases[f'spherical length {order} -p{threads}'] = compare

# ---- spherical arcs, linear model: derivatives along the sphere centered at the origin ----
def unit(a):
    r = dot(a, a).sqrt()
    return [x/r for x in a]


def tangents(a):
    """Orthonormal directions across a, in any dimension."""
    basis, start = [unit(a)], sorted(range(len(a)), key=lambda i: abs(a[i]))[:-1]
    for i in start:
        e = [D(int(i == j)) for j in range(len(a))]
        for b in basis:
            c = dot(e, b)
            e = [x - c*y for x, y in zip(e, b)]
        basis.append(unit(e))
    return basis[1:]


def sphere_length(p):
    a, b = p
    chord, total = [y - x for x, y in zip(a, b)], [y + x for x, y in zip(a, b)]
    return 2*dot(a, a).sqrt()*angle_of(dot(chord, chord).sqrt(), dot(total, total).sqrt())


def sphere_area(pole):
    """Triangle of the edge and the pole (1 north, -1 south): tan(E/2) = a.(b x c)/(1 + a.b + b.c + c.a)."""
    def area(p):
        a, b = unit(p[0]), unit(p[1])
        return 2*dot(p[0], p[0])*angle_of(pole*(a[0]*b[1] - a[1]*b[0]), 1 + dot(a, b) + pole*(a[2] + b[2]))
    return area


def on_sphere(name, method, f, points, bound=1e-7):
    """Energy, force and Hessian of an edge with both ends free on their sphere."""
    def check():
        getcontext().prec = DIGITS
        base = [[D(x) for x in q] for q in points]
        radius, frames = dot(base[0], base[0]).sqrt(), [tangents(q) for q in base]
        n = len(base[0]) - 1

        def along(t):
            return f([[radius*x for x in unit([q + sum((t[k*n + i]*frames[k][i][j] for i in range(n)), D(0))
                                               for j, q in enumerate(base[k])])] for k in (0, 1)])
        e, h, size = f(base), D(10)**-12, 2*n

        def at(*steps):
            t = [D(0)]*size
            for i, s in steps:
                t[i] += s*h
            return along(t)
        grad = [float((at((i, 1)) - at((i, -1)))/(2*h)) for i in range(size)]
        hess = [[float((at((i, 1), (j, 1)) - at((i, 1), (j, -1)) - at((i, -1), (j, 1)) + at((i, -1), (j, -1)))/(4*h*h))
                 for j in range(size)] for i in range(size)]
        square = '+'.join(f'x{i + 1}^2' for i in range(n + 1))
        text = model(method, points, (0, 1), f'constraint 1\nformula: {square} = {float(radius)**2!r}\n', quadratic=False)
        text = re.sub(r'(?m)^([12] .*) $', r'\1 constraint 1', text)
        text = run(name, text, ['printf "@e=%.17g\\n",arc.value', 'hessian_normal off', f'ritz(-1000.5,{size})', 'm 0', 'g 1']
                   + [f'printf "@f=%.15g\\n",vertex[{k}].__force[{i + 1}]' for k in (1, 2) for i in range(n + 1)])
        eig = sorted(float(x) for x in re.findall(rf'^\s+\d+\.\s+({NUMBER})\s*$', text, re.M))
        force = got('f', text)
        if len(force) == 2*n + 2:
            force = [sum(force[k*(n + 1) + j]*float(frames[k][i][j]) for j in range(n + 1)) for k in (0, 1) for i in range(n)]
        good = 'ERROR' not in text and near(got('e', text), [float(e)], 1e-13) \
            and near(force, [-x for x in grad], 1e-9) and near(eig, eigen(hess), bound)
        return good, f'want {float(e)} {[-x for x in grad]} {eigen(hess)}, got {got("e", text)} {force} {eig} {text[-300:]}'
    cases[name] = check


def globe(r, *places):
    """Points of a sphere by longitude and latitude in degrees."""
    out = []
    for lon, lat in places:
        lon, lat = math.radians(lon), math.radians(lat)
        out.append((r*math.cos(lat)*math.cos(lon), r*math.cos(lat)*math.sin(lon), r*math.sin(lat)))
    return out


NORTH, SOUTH = ('spherical_arc_area_n', sphere_area(1)), ('spherical_arc_area_s', sphere_area(-1))
LENGTH = ('spherical_arc_length', sphere_length)

# FIX-295, FIX-296: the area and its derivatives on spheres of any radius
PLACES = {'equator': [(0, 0), (90, 0)], 'general': [(20, 35), (75, -10)], 'back': [(75, -10), (20, 35)],
          'south': [(10, -60), (130, -20)], 'far': [(0, 20), (150, 15)], 'over the pole': [(0, 60), (170, 50)],
          'short': [(20, 35), (20.01, 35.02)], 'meridian': [(40, 10), (40, 55)], 'from the north': [(0, 90), (30, 20)],
          'from the south': [(0, -90), (30, 20)], 'near opposite': [(10, 20), (189, -20)]}
for r in (0.5, 1, 2, 30):
    for place, p in PLACES.items():
        for tag, (method, f) in (('north', NORTH), ('south', SOUTH), ('length', LENGTH)):
            if place != f'from the {dict(north="south", south="north").get(tag)}':
                on_sphere(f'sphere {tag} radius {r:g} {place}', method, f,
                          [(2, 0, 0), (0, 2, 0)] if r == 2 and place == 'equator' else globe(r, *p),
                          1e-6 if place == 'near opposite' else 1e-7)
on_sphere('sphere length 2D', *LENGTH, [(3, 4), (-4, 3)])
on_sphere('sphere length 4D', *LENGTH, [(1, 1, 1, 1), (1, -1, 1.4, .2)])

# FIX-297: coincident ends have no length and no force, opposite ends no single arc. The energy stays.
for q in ((0, 0, 2), (.6, 0, .8), (2, 1, -2)):
    finite(f'sphere length coincident {q}', model('spherical_arc_length', [q, q], (0, 1), quadratic=False),
           SHOW + STEP + FORCES[:2], [0]*5)
for tag, (method, f) in (('north', NORTH), ('south', SOUTH)):
    on_sphere(f'sphere {tag} coincident', method, f, [(1.2, 0, 1.6)]*2)
OPPOSITE = [(.6, 0, .8), (-.6, 0, -.8)]
for what, commands in (('force', STEP), ('hessian', ['hessian_normal off', 'ritz(-1000.5,2)'])):
    for scale in (1, 2, .1):
        p = [tuple(scale*x for x in q) for q in OPPOSITE]
        says(f'sphere length opposite {scale:g}, {what}', model('spherical_arc_length', p, (0, 1), quadratic=False),
             SHOW + commands, (math.pi*scale,), ['8766'])
        says(f'sphere north opposite {scale:g}, {what}', model('spherical_arc_area_n', p, (0, 1), quadratic=False),
             commands, (), ['8766'])
    for method, z in (('spherical_arc_area_n', -2), ('spherical_arc_area_s', 2)):
        for p in ([(0, 0, z), (2, 0, 0)], [(2, 0, 0), (0, 0, z)], [(0, 0, z), (0, 0, z)]):
            says(f'{method} {p}, {what}', model(method, p, (0, 1), quadratic=False), commands, (), ['8767'])

# FIX-298: the area needs three dimensions and the linear model
for method in ('spherical_arc_area_n', 'spherical_arc_area_s'):
    for dim in (2, 4):
        for kind in ('energy', 'fixed = 0', 'info_only'):
            says(f'{method} {dim}D {kind}', model(method, [(1,) + (0,)*(dim - 1), (0, 1) + (0,)*(dim - 2)], (0, 1),
                 kind=kind, quadratic=False), ['recalc'], (), ['8768'])
    says(f'{method} made quadratic', model(method, [(1, 0, 0), (0, 1, 0)], (0, 1), quadratic=False),
         ['quadratic', 'recalc'], (), ['3944'])


# ---- spherical triangles on the unit sphere ----
def triangle(p):
    """tan(E/2) = |a.(b x c)|/(1 + a.b + b.c + c.a)"""
    a, b, c = map(unit, p)
    det = sum((a[i]*(b[(i + 1) % 3]*c[(i + 2) % 3] - b[(i + 2) % 3]*c[(i + 1) % 3]) for i in range(3)), D(0))
    return 2*angle_of(abs(det), 1 + dot(a, b) + dot(b, c) + dot(c, a))


def facet(name, points, area=None, bound=1e-12, force=True):
    """Value and force along the sphere. area: the value of a degenerate facet, which has no force there."""
    def check():
        getcontext().prec = DIGITS
        base = [unit([D(x) for x in q]) for q in points]
        frames, h = [tangents(q) for q in base], D(10)**-12
        text = 'space_dimension 3\nquantity sa energy method spherical_area global\nconstraint 1\n' \
               'formula: x^2 + y^2 + z^2 = 1\nvertices\n'
        text += ''.join(f'{k} {" ".join(repr(float(x)) for x in q)} constraint 1\n' for k, q in enumerate(base, 1))
        text += 'edges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3 tension 0\n'
        out = run(name, text, ['printf "@e=%.17g\\n",sa.value', 'm 0', 'g 1'] +
                  [f'printf "@f=%.15g\\n",vertex[{k}].__force[{i}]' for k in (1, 2, 3) for i in (1, 2, 3)])
        got_force, want = got('f', out), [0.0]*6
        if area is None:
            want = []
            for k in range(3):
                for frame in frames[k]:
                    ends = [triangle([[x + s*h*y for x, y in zip(q, frame)] if j == k else q for j, q in enumerate(base)])
                            for s in (1, -1)]
                    want.append(float(-(ends[0] - ends[1])/(2*h)))
        along = [sum(got_force[3*k + i]*float(frame[i]) for i in range(3)) for k in range(3) for frame in frames[k]] \
            if len(got_force) == 9 else []
        value = float(triangle(base)) if area is None else area
        good = near(got('e', out), [value], bound) and not re.search(r'(?i)\bnan\b|\binf\b|ERROR|WARNING \d', out) \
            and (near(along, want, 1e-9) if force else len(along) == 6)
        return good, f'want {value} {want}, got {got("e", out)} {along} {out[-300:]}'
    cases['spherical triangle ' + name] = check


# FIX-430
facet('general', [(1, 0, 0), (.2, 1, .3), (.1, .2, 1)])
facet('octant', [(1, 0, 0), (0, 1, 0), (0, 0, 1)])
facet('reversed', [(.1, .2, 1), (.2, 1, .3), (1, 0, 0)])
facet('small', [(1, .01, 0), (1, 0, .02), (1, -.01, .01)])
facet('over half the sphere', [(1, 0, -.2), (-.5, .8, -.3), (-.4, -.9, -.1)])
for k, p in enumerate(([(1, 0, 0), (1, 0, 0), (0, 1, 0)], [(0, 1, 0), (1, 0, 0), (1, 0, 0)], [(1, 0, 0), (0, 1, 0), (1, 0, 0)])):
    facet(f'two coincide {k + 1}', p, 0)
facet('three coincide', [(1, 0, 0)]*3, 0)
# On one great circle the area has a fold, so its force has two values and rounding decides.
facet('on a quarter circle', globe(1, (0, 0), (30, 0), (80, 0)), 0, 1e-7, False)
facet('around a great circle', globe(1, (0, 0), (120, 0), (240, 0)), 2*math.pi, 1e-7, False)


# FIX-429: popping a vertex pulls out the two edges with the closest tangents, along the sum of their directions
def popped(name, dim, arcs, pair, length=1.5):
    """arcs: (degrees of the tangent at the vertex, degrees that it turns, part before the midpoint), all of one length.
    A part of 0 puts the midpoint on the vertex, and 1 on the other end. Then the tangent is the chord."""
    def check():
        points, places, edges = [(0, 0)], [], []
        for n, (start, turn, part) in enumerate(arcs):
            a, t = math.radians(start), math.radians(turn)
            place = [(x*length/t, y*length/t) for s in (part, 1)
                     for x, y in [(math.sin(a + t*s) - math.sin(a), math.cos(a) - math.cos(a + t*s))]]
            points += place
            places.append(place)
            ends = (1, 2*n + 3) if n % 2 else (2*n + 3, 1)          # half of the edges end at the vertex
            edges.append(f'{n + 1} {ends[0]} {ends[1]} {2*n + 2}')
        points = lift(points, dim)
        text = f'STRING\nspace_dimension {dim}\nquadratic\nvertices\n'
        text += ''.join(f'{k} {" ".join(repr(x) for x in q)}\n' for k, q in enumerate(points, 1))
        text += 'edges\n' + '\n'.join(edges) + '\n'
        out = run(name, text, ['circular_arc_draw on', 'pop vertex[1]', 'foreach vertex vv where valence == 3 do printf "@n=1\\n"']
                  + [f'foreach vertex vv where valence == 3 and vv.id != 1 do printf "@e=%.17g\\n",vv.x[{i + 1}]'
                     for i in range(dim)])
        want = [0, 0]
        for k in pair:
            start, turn, part = arcs[k]
            a, b = (math.cos(math.radians(start)), math.sin(math.radians(start))) if 0 < part < 1 else places[k][1]
            r = math.hypot(a, b)
            want = [want[0] + a/r, want[1] + b/r]
        r = math.hypot(*want)
        want = lift([(want[0]/r, want[1]/r)], dim)[0]
        move = got('e', out)
        far = math.sqrt(sum(x*x for x in move)) or 1
        return len(got('n', out)) == 2 and far > 1e-7 and near([x/far for x in move], want, 1e-12) and 'ERROR' not in out, \
            f'want {want}, got {got("e", out)} {out[-500:]}'
    cases[name] = check


for dim in (2, 3, 4):
    # By chords the closest pair would be 2 and 3
    popped(f'pop arcs {dim}D', dim, [(10, -80, .5), (60, 70, .3), (150, -50, .6), (265, 40, .5)], (0, 1))
    popped(f'pop arcs {dim}D, more than half circles', dim, [(10, -200, .5), (60, 250, .6), (170, 190, .45), (265, 185, .5)], (0, 1))
    popped(f'pop arcs {dim}D, midpoint on the vertex', dim, [(10, -80, .5), (60, 70, 0), (150, -50, .6), (265, 40, .5)], (1, 2))
    popped(f'pop arcs {dim}D, midpoint on the other end', dim, [(10, -80, .5), (150, -50, .6), (60, 70, 1), (265, 40, .5)], (1, 2))

# Regular polygons on a sphere: the shortest one with n sides around a given area
def polygon(n, r, area, axis, method):
    sign = 1 if method.endswith('_n') else -1
    angle = (area/r**2 + (n - 2)*math.pi)/n
    want = 2*r*n*math.acos(math.cos(math.pi/n)/math.sin(angle/2))
    reach = math.tan(math.acos(1/math.tan(math.pi/n)/math.tan(angle/2)))    # from the axis to a corner
    text = f'STRING\nspace_dimension 3\nlength_method_name "spherical_arc_length"\nconstraint 1\nformula: x^2+y^2+z^2 = {r**2}\n'
    text += f'quantity cell fixed = {sign*area} method {method} global\nvertices\n'
    u, v, w = [[float(x) for x in q] for q in (*tangents([D(x) for x in axis]), unit([D(x) for x in axis]))]
    if sum(w[i]*(u[(i + 1) % 3]*v[(i + 2) % 3] - u[(i + 2) % 3]*v[(i + 1) % 3]) for i in range(3)) < 0:
        u, v = v, u
    for k in range(n):
        t, wide = 2*math.pi*(k + .15*math.sin(3*k + 1))/n, reach*(1 + .1*math.cos(5*k))
        p = [w[i] + wide*(math.cos(t)*u[i] + math.sin(t)*v[i]) for i in range(3)]
        size = math.sqrt(sum(x*x for x in p))
        text += f'{k + 1} {" ".join(repr(r*x/size) for x in p)} constraint 1\n'
    text += 'edges\n' + ''.join(f'{k + 1} {k + 1} {(k + 1) % n + 1}\n' for k in range(n))
    says(f'polygon {n} radius {r:g} {method} {axis}', text,
         ['hessian_normal off', 'g 200', 'hessian_seek', 'hessian_seek', 'hessian', 'hessian',
          'printf "@e=%.17g @e=%.17g\\n",total_length,cell.value'], (want, sign*area), bound=1e-12)


for r in (.5, 1, 2):
    for n in (3, 5):
        polygon(n, r, 1.2*r*r, (0, 0, 1), 'spherical_arc_area_n')
        polygon(n, r, 1.2*r*r, (0, 0, -1), 'spherical_arc_area_s')
        polygon(n, r, 1.2*r*r, (3, 1, .5), 'spherical_arc_area_n')
        polygon(n, r, 1.2*r*r, (3, 1, .5), 'spherical_arc_area_s')

# Edges made by new_edge have no facetedges, so poponest() splits their vertex (FIX-452).
# The two closest edges, to 4 and 5, go to the new vertex, 1e-6 along the sum of their directions.
wires = 'string\nspace_dimension 3\nvertices\n1 0 0 0\n2 1 .2 0 fixed\n3 2 -.4 0 fixed\n' \
        '4 -2 .4 .3 fixed\n5 -3 -.5 .2 fixed\n6 0 5 0 fixed\n7 1 5 0 fixed\nedges\n1 6 7\n'
one, two = unit((D(-2), D('.4'), D('.3'))), unit((D(-3), D('-.5'), D('.2')))
says('pop bare wires', wires,
     [f'ee := new_edge(1,{k}); set edge[ee] density {d}' for k, d in ((2, 1), (3, 2), (4, 3), (5, 5))]
     + ['pop vertex[1]', 'foreach edge ff where id > 5 do printf "@e=%.17g @e=%.17g @e=%.17g @e=%.17g\\n",'
        'ff.density,1e6*ff.vertex[2].x,1e6*ff.vertex[2].y,1e6*ff.vertex[2].z'],
     (4, *(float(a + b) for a, b in zip(one, two))), bound=1e-12)

with ThreadPoolExecutor(12) as pool:
    results = {n: pool.submit(c) for n, c in cases.items()}
failed = 0
for n, r in results.items():
    good, detail = r.result()
    failed += not good
    print('pass' if good else 'FAIL', n, '' if good else detail)
print(f'{len(cases) - failed} of {len(cases)} pass')
sys.exit(failed > 0)
