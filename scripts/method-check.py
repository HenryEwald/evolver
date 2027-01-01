"""Check energy methods on small models.

py -3 scripts/method-check.py <evolver> [--only GROUP|FIX ...] [--expect-fail FIX ...]

The tests, each run for every model to which it applies:
  value     a quantity or instance reads the same after value, force and Hessian passes, and equals the exact value
  force     __force matches central differences of the energy
  hessian   the Hessian matches central differences of the force (both triangles), and its right hand side the force
  modulus   twice the instance or quantity modulus doubles the contribution, zero removes it
  convert   convert_to_quantities, and the other declaration (inline or named), give the same energy and forces
  symmetry  translation, rotation and element reversal keep the energy; dilation scales it by the documented power
  reload    a dump gives the same values in a new process and after another model
  threads   -p1, -p2 and -p8 print the same digits
  passes    the force pass alone gives the values of the value pass
  derivatives  (models with an exact energy) forces and Hessian equal those of an 80-digit reference
  newton    (models that ask for it) the command hessian converges quadratically from a displaced point
  multiplier  (models that ask for it) as a fixed quantity, its Hessian is minus the Lagrange multiplier times that as an energy
Differences are taken at two step sizes. The report gives the errors e1 and e2 at the two steps and their ratio:
a right derivative has a ratio near 4 (the error of the difference), a wrong one a ratio near 1.

To add a model, append a Model(...) line to MODELS with its geometry, declarations, group and FIX number. A model
that belongs to an open entry gets fails='test' and is left out of the default run; --only and --expect-fail take it.
The group that fixes the entry removes fails. --expect-fail exits 0 only if each named model loads and gives a wrong
number in that test. Exit code 0: all selected tests pass.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
from decimal import Decimal, localcontext
import itertools
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ALL = ('value', 'force', 'hessian', 'modulus', 'convert', 'symmetry', 'reload', 'threads', 'passes', 'multiplier', 'derivatives', 'newton', 'reorder')
STEPS = (1e-3, 5e-4)
TOL_DIFF = 1e-6   # of the largest number compared, after extrapolating the two differences to step 0
TOL_SAME = 1e-11  # relative, for numbers that must agree
DILATE = 1.7
SHIFT = (0.3, -0.2, 0.5)


class Geometry:
    """Vertices, faces as loops of vertex numbers (from 1), bare edges and bodies as lists of face numbers.
    With corners, the vertices after that number are control points that a start command makes. edge_text is one text, or one for each edge."""

    def __init__(self, vertices, faces=(), edges=(), bodies=(), face_text='tension 0', body_text='', edge_text='', corners=None):
        self.vertices = [tuple(map(float, v)) for v in vertices]
        self.faces, self.edges, self.bodies = [list(f) for f in faces], [tuple(e) for e in edges], [list(b) for b in bodies]
        self.face_text, self.body_text, self.edge_text = face_text, body_text, edge_text
        self.corners = corners

    def moved(self, move):
        g = Geometry([move(v) for v in self.vertices], self.faces, self.edges, self.bodies, self.face_text, self.body_text,
                     self.edge_text, self.corners)
        return g

    def reversed(self):
        g = self.moved(lambda v: v)
        g.faces = [f[::-1] for f in self.faces]
        g.edges = [e[::-1] for e in self.edges]
        g.bodies = [[-f for f in b] for b in self.bodies]
        return g

    def text(self):
        edges, loops = list(self.edges), []
        bare = len(edges)
        for face in self.faces:
            loop = []
            for a, b in zip(face, face[1:] + face[:1]):
                if (a, b) in edges:
                    loop.append(edges.index((a, b)) + 1)
                elif (b, a) in edges:
                    loop.append(-edges.index((b, a)) - 1)
                else:
                    edges.append((a, b))
                    loop.append(len(edges))
            loops.append(loop)
        out = ['vertices'] + [f'{i} ' + ' '.join(repr(x) for x in v) for i, v in enumerate(self.vertices[:self.corners], 1)]
        if isinstance(self.edge_text, str):
            texts = [self.edge_text + (' bare' if i < bare and len(self.vertices[0]) == 3 else '') for i in range(len(edges))]
        else:
            texts = self.edge_text
        out += ['edges'] + [' '.join(map(str, (i, *e, t))) for i, (e, t) in enumerate(zip(edges, texts), 1)]
        if loops:
            out += ['faces'] + [f'{i} ' + ' '.join(map(str, f)) + ' ' + self.face_text for i, f in enumerate(loops, 1)]
        if self.bodies:
            out += ['bodies'] + [f'{i} ' + ' '.join(map(str, b)) + ' ' + self.body_text for i, b in enumerate(self.bodies, 1)]
        return '\n'.join(out) + '\n'


def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def dot(a, b): return sum(x*y for x, y in zip(a, b))
def cross(a, b): return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])


def turn(axis, angle=0.7):
    """Rotation about an axis through the origin."""
    n = [x/math.sqrt(dot(axis, axis)) for x in axis]
    c, s = math.cos(angle), math.sin(angle)
    return lambda v: tuple(c*v[i] + s*cross(n, v)[i] + (1 - c)*dot(n, v)*n[i] for i in range(3))


class Model:
    """shift and axis describe the symmetries (None: not one), reverse is the factor of the energy when all
    elements are reversed, power the exponent of dilation. exact maps a quantity, instance or 'E' to its value. head goes before
    the declarations. fixed: decl has a fixed quantity, so only its value, conversion, dump and threads are tested.
    start: commands after every load. multiplier: decl has one energy quantity, to be tested as a fixed one, too. error: the datafile must be refused with this error number.
    energy: function from the vertices, as tuples of Decimal, to the exact energy. newton: commands that displace the surface.
    reorder: reversing the facets or giving them another first vertex must not change the energy and the forces."""

    def __init__(self, name, geometry, decl, group, fix=None, alt=None, exact=None, shift=SHIFT, axis=(1, 2, 3),
                 reverse=1, power=None, skip=(), fails=None, head='', fixed=False, start=(), error=None,
                 multiplier=False, energy=None, newton=(), reorder=False):
        self.name, self.geometry, self.decl, self.group, self.fix = name, geometry, decl.strip() + '\n', group, fix
        self.alt, self.exact, self.shift, self.axis = alt, exact or {}, shift, axis
        self.reverse, self.power, self.fails = reverse, power, fails
        self.start, self.head, self.fixed, self.dim = start, head, fixed, len(geometry.vertices[0])
        if fixed:
            skip = ('force', 'hessian', 'modulus', 'symmetry', 'passes')
        elif not re.search(r'(?m)^quantity\s+\w+\s+energy\b', self.decl):
            skip = (*skip, 'passes')
        if not multiplier:
            skip = (*skip, 'multiplier')
        self.energy, self.newton = energy, newton
        skip = (*skip, *(() if energy else ('derivatives',)), *(() if newton else ('newton',)), *(() if reorder else ('reorder',)))
        self.error, self.tests = error, ['refused'] if error else [t for t in ALL if t not in skip]

    def file(self, geometry=None, decl=None):
        return f'space_dimension {self.dim}\n' + self.head + (decl or self.decl).rstrip() + '\n' + (geometry or self.geometry).text()

    def declared(self):
        """name -> (modulus, instances used if a quantity, energy?) for the quantities and instances of decl."""
        out = {}
        for kind, name, rest in re.findall(r'(?m)^(quantity|method_instance)\s+(\w+)(.*(?:\n(?![a-z_]+\s).*)*)', self.decl):
            m = re.search(r'(?<!_)\bmodulus\s+([-\d.eE]+)', rest)
            used = re.findall(r'\bmethod\s+(\w+)', rest) if kind == 'quantity' else []
            out[name] = (float(m[1]) if m else 1.0, kind, used, bool(re.search(r'\benergy\b', rest)))
        return out


# A tetrahedron with no symmetry, faces counterclockwise from outside, and an open path of three edges.
TET_V = [(0, 0, 0), (1.1, 0.2, 0.1), (0.3, 0.9, -0.2), (0.2, 0.3, 0.8)]
TET_F = [(1, 3, 2), (1, 2, 4), (2, 3, 4), (3, 1, 4)]
TET = Geometry(TET_V, TET_F)
PATH = Geometry(TET_V, edges=[(1, 2), (2, 3), (3, 4)])
BODY = Geometry(TET_V, TET_F, bodies=[[1, 2, 3, 4]], face_text='', body_text='pressure 0.7')
HEAVY = Geometry(TET_V, TET_F, bodies=[[1, 2, 3, 4]], face_text='', body_text='density 2')
HEAVY_BARE = Geometry(TET_V, TET_F, bodies=[[1, 2, 3, 4]], body_text='density 2')  # faces carry no area energy


def tet_area():
    return sum(math.sqrt(dot(n, n))/2 for f in TET_F
               for a, b, c in [[TET_V[i - 1] for i in f]] for n in [cross(sub(b, a), sub(c, a))])


def tet_volume():
    return dot(TET_V[1], cross(TET_V[2], TET_V[3]))/6


def tet_moment():  # integral of z over the tetrahedron
    return tet_volume()*sum(v[2] for v in TET_V)/4


LENGTH = sum(math.dist(PATH.vertices[a - 1], PATH.vertices[b - 1]) for a, b in PATH.edges)
SCALAR = sum(x*x + y*y + z*z for x, y, z in TET_V)

THREE = Geometry([(0, 0, 0), (1, 2, 2)], edges=[(1, 2)])  # an edge of length 3

# Two parallel unit edges with midpoints (0,0,0) and (1,1,0), as in FIX-536.
PARALLEL = Geometry([(-0.5, 0, 0), (0.5, 0, 0), (0.5, 1, 0), (1.5, 1, 0)], edges=[(1, 2), (3, 4)])

# Skewed cells. A fixed volume is taken to the period nearest its target, after volconst moved it by whole periods.
CELL = 'torus_filled\nperiods\n1.3 0 0\n0.4 1.1 0\n-0.3 0.2 0.9\n'
CELL_VOLUME = 1.3*1.1*0.9
PERIODS2 = ((2, 0), (0.5, 3))
CELL2 = 'torus\nperiods\n2 0\n0.5 3\n'
TORUS_TET = Geometry(TET_V, TET_F, edge_text='* * *')


def torus_volume(method, periods, quantity=1.0, instance=1.0):
    value = quantity*instance*tet_volume()
    volconst = periods*instance*CELL_VOLUME
    rest = f'fixed = {value!r} modulus {quantity} volconst {volconst!r}'
    return Model(f'{method}-periods{periods:+}-moduli-{quantity}-{instance}', TORUS_TET,
                 f'quantity vol {rest} method {method} modulus {instance} global', 10,
                 fix=523 if (quantity, instance) != (1, 1) else 522, head=CELL, fixed=True, exact={'vol': value},
                 alt=f'method_instance part method {method} global modulus {instance}\nquantity vol {rest} method part')


TORUS_VOLUMES = [torus_volume(method, *case) for method in ('facet_volume', 'facet_torus_volume')
                 for case in ((-1,), (1,), (-2,), (0,), (1, 2.0), (-1, 2.0), (1, 0.5), (1, 1.0, 2.0), (-1, 1.0, 2.0), (-1, -0.5, 3.0))]


def flat(order, wraps):
    """A triangle of area 0.575 in the plane, with order - 1 control points inside each edge.
    wraps: how each edge crosses the cell; its end is then in another cell."""
    corners, points, edges = [(0, 0), (1.1, 0.7), (0.4, 1.3)], [(0, 0), (1.1, 0.7), (0.4, 1.3)], []
    for i in range(3):
        turns = [{'*': 0, '+': 1, '-': -1}[w] for w in wraps[i].split()]
        a = corners[i]
        b = tuple(x + sum(n*p[k] for n, p in zip(turns, PERIODS2)) for k, x in enumerate(corners[(i + 1) % 3]))
        inner = [tuple(p + (q - p)*k/order for p, q in zip(a, b)) for k in range(1, order)]
        edges.append((i + 1, (i + 1) % 3 + 1))
        points += inner
    return Geometry(points, edges=edges, edge_text=[w + ' tension 0' for w in wraps], corners=3)


def curved(order, shape='path', orient='', dim=3):
    """The path, or two triangles, with order - 1 control points on each edge (order 1 or 2), moved off the straight line.
    orient: text for each edge of the path or each triangle."""
    points = [v + tuple(0.4 - 0.3*i + 0.2*k*i*i for k in range(dim - 3)) for i, v in enumerate(TET_V)]
    edges, faces = ([(1, 2), (2, 3), (3, 4)], []) if shape == 'path' else ([(1, 3), (3, 2), (2, 1), (2, 4), (4, 1)], [(1, 3, 2), (1, 2, 4)])
    middle = [tuple((p + q)/2 + 0.05*(i + k) for k, (p, q) in enumerate(zip(points[a - 1], points[b - 1])))
              for i, (a, b) in enumerate(edges)] if order == 2 else []
    return Geometry(points + middle, faces, edges, face_text='tension 0 ' + orient, corners=4,
                    edge_text=[orient if shape == 'path' else '']*len(edges))


# Integrals of a function of position, tangent or normal, and a vertex attribute. The attribute differs at every vertex.
TRACER = 'define vertex attribute tracer real\n'
MODES = (('linear', 1, ()), ('quadratic', 2, ('quadratic',)), ('lagrange1', 1, ('lagrange 1',)), ('lagrange2', 2, ('lagrange 2',)))


def integral(method, shape, integrand, tag, fix, mode, sign, **more):
    name, order, start = mode
    orient = f'orientation {sign}' if sign < 0 else ''
    head = TRACER if 'tracer' in integrand else ''
    if head:
        start = (*start, 'set vertex tracer 0.3 + 0.7*id - 0.11*id^2')
    more = {'shift': None, 'axis': None, 'reverse': None, **more}
    geometry = curved(order, shape, orient, more.pop('dim', 3))
    if order == 2:  # the start command makes straight edges, and the symmetry test cannot move them with the corners
        start = (*start, *(f'vertex[{i}].x[{k}] := {x!r}' for i, v in enumerate(geometry.vertices[4:], 5) for k, x in enumerate(v, 1)))
        more['skip'] = (*more.get('skip', ()), 'symmetry')
    return Model(f'{method}-{tag}-{name}{sign:+}', geometry,
                 f'quantity part energy method {method} global\n{integrand}', 12, fix=fix, head=head, start=start, **more)


INTEGRALS = [integral(*case, mode, sign, **more) for mode in MODES for sign in (1, -1) for *case, more in (
    ('edge_scalar_integral', 'path', 'scalar_integrand: (x + z^2)*tracer', 'tracer', 632, {'reverse': 1}),
    ('edge_vector_integral', 'path', 'vector_integrand:\nq1: y*tracer\nq2: tracer^2\nq3: x*z*tracer', 'tracer', 632, {'reverse': -1}),
    ('edge_general_integral', 'path', 'scalar_integrand: tracer*sqrt(x4^2 + 2*x5^2 + x6^2) + x1*tracer*x5', 'tracer', 632, {}),
    ('edge_general_integral', 'path', 'scalar_integrand: sqrt(x4^2 + x5^2 + x6^2)', 'length', 633,
     {'shift': SHIFT, 'axis': (1, 2, 3), 'reverse': 1, 'power': 1}),
    ('edge_general_integral', 'path', 'scalar_integrand: x1*x4 + x2^2*x6 + x3*sqrt(x4^2 + x5^2 + x6^2)', 'mixed', 633, {}),
    ('facet_scalar_integral', 'faces', 'scalar_integrand: (x + z^2)*tracer', 'tracer', 632, {'reverse': 1}),
    ('facet_vector_integral', 'faces', 'vector_integrand:\nq1: y*tracer\nq2: tracer^2\nq3: x*z*tracer', 'tracer', 632, {'reverse': -1}),
    ('facet_general_integral', 'faces', 'scalar_integrand: tracer*sqrt(x4^2 + 2*x5^2 + x6^2) + x1*tracer*x5', 'tracer', 632, {}),
    ('facet_general_integral', 'faces', 'scalar_integrand: x1*x4 + x3*sqrt(x4^2 + x5^2 + x6^2)', 'mixed', 637, {}))]
FORM4 = 'form_integrand:\nq1: x2\nq2: x1*x4\nq3: x4\nq4: 1\nq5: x3^2\nq6: x3*x2'
SQUARES = [integral('facet_2form_sq_integral', 'faces', FORM4, '4d', 640, MODES[0], sign, dim=4, reverse=1, skip=('hessian',))
           for sign in (1, -1)]


def exact_tracer(method, integrand, value, mode, sign):
    """The attribute equals x + 2*y at every vertex, so also inside an edge from 0 to 1 or a right triangle."""
    name, order, start = mode
    corners, loop = [(0, 0, 0), (1, 0, 0), (0, 1, 0)], [(1, 2), (2, 3), (3, 1)]
    edge, orient = method.startswith('edge'), f'orientation {sign}'
    edges = loop[:1] if edge else loop
    middle = [tuple((p + q)/2 for p, q in zip(corners[a - 1], corners[b - 1])) for a, b in edges] if order == 2 else []
    corners = corners[:2] if edge else corners
    geometry = Geometry(corners + middle, [] if edge else [(1, 2, 3)], edges, face_text='tension 0 ' + orient,
                        edge_text=[orient if edge else '']*len(edges), corners=len(corners))
    return Model(f'{method}-exact-{name}{sign:+}', geometry, f'integral_order_1d 3\nintegral_order_2d 3\n'
                 f'quantity part energy method {method} global\n{integrand}', 12, fix=632, head=TRACER,
                 start=(*start, 'set vertex tracer x + 2*y'), exact={'part': value}, shift=None, axis=None, reverse=None)


# "orientation -1" turns the tangent or normal of vector and general integrands; scalar integrals do not have one.
EXACT_TRACERS = [exact_tracer(*case, value*(sign if turns else 1), mode, sign) for mode in MODES for sign in (1, -1)
                 for *case, value, turns in (
                     ('edge_scalar_integral', 'scalar_integrand: x*tracer', 1/3, False),
                     ('edge_vector_integral', 'vector_integrand:\nq1: x*tracer\nq2: 0\nq3: 0', 1/3, True),
                     ('edge_general_integral', 'scalar_integrand: x1*tracer*x4', 1/3, True),
                     ('facet_scalar_integral', 'scalar_integrand: y*tracer', 5/24, False),
                     ('facet_vector_integral', 'vector_integrand:\nq1: 0\nq2: 0\nq3: y*tracer', 5/24, True),
                     ('facet_general_integral', 'scalar_integrand: x2*tracer*x6', 5/24, True))]


# facet_general_hi_d_integral: the integrand has the position and the components 12, 13, ... of the oriented facet 2-vector.
K_VECTORS = 'k_vector_order 1\nvector_integrand:\nq1: 1\nq2: x\nq3: z\nq4: y\nq5: 1\nq6: x'


def k_vector(mode, sign):
    """Their cross product G is of degree 2, so 2 Gauss points give the integral of G along a segment exactly."""
    # the linear model has no Hessian (ERROR 1554)
    model = integral('edge_k_vector_integral', 'path', K_VECTORS, 'k', 704, mode, sign, reverse=-1,
                     skip=('hessian', 'threads') if mode[0] == 'linear' else ())
    if mode[0] == 'linear':
        g = lambda p: (p[0]*p[0] - p[2], p[2]*p[1] - p[0], 1 - p[0]*p[1])
        total = 0.0
        geometry = curved(1, 'path')
        for tail, head in geometry.edges:
            a, b = geometry.vertices[tail - 1], geometry.vertices[head - 1]
            middle = tuple((x + y)/2 for x, y in zip(a, b))
            total += sum((y - x)*(p + 4*q + r)/6 for x, y, p, q, r in zip(a, b, g(a), g(middle), g(b)))
        model.exact = {'part': sign*total}
    return model


K_VECTOR = [k_vector(mode, sign) for mode in MODES if mode[0] != 'quadratic' for sign in (1, -1)]
# Facets in 4D, whose integrand has two rows. Then an edge that cannot span 2 directions.
K_VECTOR += [integral('simplex_k_vector_integral', 'faces',
                      'k_vector_order 2\nvector_integrand:\nq1: 1\nq2: x\nq3: x4\nq4: y\nq5: y\nq6: 1\nq7: x\nq8: z', 'k', 704,
                      MODES[2], sign, dim=4, reverse=-1) for sign in (1, -1)]
K_VECTOR += [Model('edge_k_vector_integral-order2', curved(1, 'path'),
                   'quantity part energy method edge_k_vector_integral global\n' + K_VECTORS[:K_VECTORS.index('q4')]
                   .replace('order 1', 'order 2'), 12, fix=704, error='5919')]


def classic(tag, shape, decl, mode, tracer='0.3 + 0.7*id - 0.11*id^2', **more):
    """A classic constraint integrand that reads a vertex attribute. Conversion must keep the energy."""
    name, order, start = mode
    start = (*start, 'set vertex tracer ' + tracer)
    if order == 2:
        start = (*start, *(f'vertex[{i}].x[{k}] := {x!r}' for i, v in enumerate(curved(order, shape).vertices[4:], 5)
                           for k, x in enumerate(v, 1)))
    geometry = curved(order, shape)
    if shape == 'path':
        geometry.edge_text = ['constraint 1']*len(geometry.edges)
    return Model(f'classic-{tag}-{name}', geometry, decl, 12, fix=721, head=TRACER, start=start, shift=None, axis=None,
                 reverse=None, skip=('symmetry', 'modulus', 'reload', 'threads', 'passes'), **more)


CONSTRAINT = 'constraint 1 nonnegative\nformula: 1\nenergy:\ne1: tracer*y\ne2: tracer^2\ne3: x*tracer'
CLASSIC = [classic('constraint', 'path', CONSTRAINT, mode=mode) for mode in MODES[:2]]
# A metric must stay positive: the midpoints of a quadratic model have large id numbers.
CLASSIC += [classic(tag, 'faces', decl, mode=mode, tracer='0.3 + 0.2*id - 0.01*id^2') for mode in MODES[:2] for tag, decl in
            (('conformal', 'conformal_metric\n1 + tracer'), ('metric', 'metric\n1 + tracer 0 0\n0 2 0\n0 0 1 + x^2'))]


# A reversed facet keeps the value of a volume integral; a body already follows the reversal.
VOLUMES = [Model('facet_volume-global-reversed', TET, 'quantity vo energy method facet_volume global', 12, fix=726,
                 reorder=True, reverse=-1, shift=None, axis=None)]
VOLUMES += [Model(f'body-{tag}-reversed', BODY, '', 12, fix=726, reorder=True, reverse=None, shift=None, axis=None,
                  head=head, start=('convert_to_quantities',), skip=('symmetry', 'modulus', 'reload', 'threads', 'passes', 'convert'))
            for tag, head in (('volume', ''), ('symmetric-content', 'symmetric_content\n'))]


# A facet too thin for the determinant of the dot products of its sides still has its area, before and after
# conversion.  (One force component is then below the rounding of the other, so only the values are compared.)
THIN = [Model(f'thin-facet-{tag}{state}', Geometry([(0, 0, 0), (1024, 0, 0), (1024*x, 2.0**-20, 0)], [(1, 2, 3)], face_text=''),
              '', 12, fix=727, exact={'E': 2.0**-11}, shift=None, axis=None, reverse=1, start=start,
              skip=('force', 'hessian', 'modulus', 'reload', 'threads', 'passes', 'convert'))
        for tag, x in (('upright', 1), ('sheared', 0)) for state, start in (('', ()), ('-converted', ('convert_to_quantities',)))]


def components(dim): return range(dim + 1, dim*(dim + 1)//2 + 1)


def high(dim, tag, integrand, fix, mode, sign, **more):
    return integral('facet_general_hi_d_integral', 'faces', 'scalar_integrand: ' + integrand, f'{dim}d-{tag}', fix, mode, sign, dim=dim, **more)


def high_cases(dim, mode, sign):
    c = components(dim)
    root = 'sqrt(' + ' + '.join(f'{k}*x{n}^2' for k, n in enumerate(c, 1)) + ')'
    return [high(dim, 'area', 'sqrt(' + ' + '.join(f'x{n}^2' for n in c) + ')', 634, mode, sign,
                 shift=tuple(0.1*k + 0.2 for k in range(dim)), reverse=1, power=2),
            high(dim, 'first', f'x{c[0]}', 638, mode, sign, reverse=-1, power=2),
            high(dim, 'mixed', f'x1*x{c[0]} + x{dim}^2*x{c[-1]} + x2*{root} + x{c[1]}*x{c[-1]}*x3', 635, mode, sign),
            high(dim, 'tracer', f'tracer*{root} + x{dim}*tracer*x{c[1]} + tracer^2*x{c[0]}*x{c[-1]}', 636, mode, sign)]


def high_exact(dim, last, mode, sign):
    """A right triangle in the plane of the first two or the last two axes. The attribute is x + 2*y there, so its integral is 1/2."""
    name, order, start = mode
    a, b = (dim - 1, dim) if last else (1, 2)
    unit = lambda k: tuple(float(i == k) for i in range(1, dim + 1))
    corners, loop = [(0.0,)*dim, unit(a), unit(b)], [(1, 2), (2, 3), (3, 1)]
    middle = [tuple((p + q)/2 for p, q in zip(corners[i - 1], corners[j - 1])) for i, j in loop] if order == 2 else []
    c = components(dim)[-1 if last else 0]
    return Model(f'facet_general_hi_d_integral-exact-{dim}d-{"last" if last else "first"}-{name}{sign:+}',
                 Geometry(corners + middle, [(1, 2, 3)], loop, face_text=f'tension 0 orientation {sign}', edge_text=['']*3, corners=3),
                 f'integral_order_2d 3\nquantity part energy method facet_general_hi_d_integral global\nscalar_integrand: tracer*x{c}\n'
                 f'quantity plain energy method facet_general_hi_d_integral global\nscalar_integrand: x{c}\n'
                 f'quantity square energy method facet_general_hi_d_integral global\nscalar_integrand: x{a}*tracer*x{c}^2', 12, fix=636, head=TRACER,
                 start=(*start, f'set vertex tracer x[{a}] + 2*x[{b}]'), exact={'part': sign/2, 'plain': sign/2, 'square': 1/12 + 2/24},
                 shift=None, axis=None, reverse=None)


HIGH = [m for mode in MODES[:2] for sign in (1, -1) for dim in (3, 4, 5, 6) for m in high_cases(dim, mode, sign)]
HIGH_EXACT = [high_exact(dim, last, mode, sign) for mode in MODES[:2] for sign in (1, -1) for dim in (3, 4, 5, 6) for last in (0, 1)]
UNIT4 = Geometry([(0, 0, 0, 0), (1, 0, 0, 0), (0, 1, 0, 0)], [(1, 2, 3)])


MODELS = [
    # Group 1: methods without open entries, which show that this script is right.
    Model('edge_length', PATH, 'quantity len energy method edge_length global', 1,
          alt='method_instance part method edge_length global\nquantity len energy method part\n',
          exact={'len': LENGTH, 'E': LENGTH}, power=1),
    Model('edge_length-named', PATH, '''
method_instance part method edge_length global modulus 3
quantity len energy modulus 0.5 method part
quantity rep info_only method edge_length global''', 1,
          exact={'part': 3*LENGTH, 'len': 1.5*LENGTH, 'rep': LENGTH, 'E': 1.5*LENGTH}, power=1),
    Model('facet_area', TET, 'quantity surf energy method facet_area global', 1,
          alt='method_instance part method facet_area global\nquantity surf energy method part\n',
          exact={'surf': tet_area(), 'E': tet_area()}, power=2),
    Model('gravity_method', HEAVY_BARE, 'gravity_constant 0\nquantity grav energy method gravity_method global', 1,
          exact={'grav': 2*tet_moment(), 'E': 2*tet_moment()}, shift=(0.3, -0.2, 0), axis=(0, 0, 1), power=4),
    Model('vertex_scalar', TET, '''
quantity vs energy method vertex_scalar_integral global
scalar_integrand: x^2 + y^2 + z^2''', 1,
          alt='method_instance part method vertex_scalar_integral global\nscalar_integrand: x^2 + y^2 + z^2\n'
              'quantity vs energy method part\n',
          exact={'vs': SCALAR, 'E': SCALAR}, shift=None, power=2),
    Model('body-pressure', BODY, '', 1, exact={'E': tet_area() - 0.7*tet_volume()}, skip=('modulus',)),
    Model('body-gravity', HEAVY, 'gravity_constant 3', 1, exact={'E': tet_area() + 6*tet_moment()},
          shift=(0.3, -0.2, 0), axis=(0, 0, 1), skip=('modulus',)),
    # Entries that are open.
    Model('info_only-shares-method', PATH, '''
method_instance part method edge_length global
quantity len energy method part
quantity rep info_only modulus 7 method part''', 8, fix=516,
          exact={'part': LENGTH, 'len': LENGTH, 'rep': 7*LENGTH, 'E': LENGTH}, power=1),
    Model('energies-share-method', PATH, '''
method_instance part method edge_length global
quantity len energy method part
quantity more energy modulus 7 method part''', 8, fix=516,
          exact={'part': LENGTH, 'len': LENGTH, 'more': 7*LENGTH, 'E': 8*LENGTH}, power=1),
    Model('instance-modulus-zero', PATH, '''
method_instance part method edge_length global
quantity len energy method part''', 8, fix=517, exact={'part': LENGTH, 'len': LENGTH}, power=1),
    Model('full_gravity', HEAVY_BARE, 'gravity_constant 3\nquantity grav energy method full_gravity_method global', 8, fix=513,
          alt='gravity_constant 3\nmethod_instance part method full_gravity_method global\n'
              'quantity grav energy method part\n',
          exact={'grav': 6*tet_moment(), 'E': 12*tet_moment()}, shift=(0.3, -0.2, 0), axis=(0, 0, 1), power=4),
    Model('full_gravity-instance', HEAVY_BARE, '''
gravity_constant 3
method_instance part method full_gravity_method global modulus 0.5
quantity grav info_only method part''', 8, fix=514,
          exact={'part': 3*tet_moment(), 'grav': 3*tet_moment(), 'E': 6*tet_moment()},
          shift=(0.3, -0.2, 0), axis=(0, 0, 1), power=4),
    Model('named-gravity', HEAVY_BARE, 'gravity_constant 0\nquantity grav energy method gravity_method global', 8,
          fix=515, shift=(0.3, -0.2, 0), axis=(0, 0, 1), power=4,
          alt='gravity_constant 0\nmethod_instance part method gravity_method global\nquantity grav energy method part\n'),
    *[Model('named-gravity-'+label, Geometry(TET_V, TET_F, bodies=[[1, 2, 3, 4]], body_text=density),
            'gravity_constant 0\nmethod_instance part method gravity_method global\nquantity grav energy method part',
            8, fix=515, exact={'grav': factor*tet_moment()}, shift=(0.3, -0.2, 0), axis=(0, 0, 1),
            reverse=-1 if not density else 1, power=4)
      for label, density, factor in [('unit', '', 1), ('zero', 'density 0', 0), ('specified', 'density 2', 2)]],
    Model('named-gravity-runtime', Geometry(TET_V, TET_F, bodies=[[1, 2, 3, 4]]).reversed(),
          'gravity_constant 0\nmethod_instance part method gravity_method global\nquantity grav energy method part',
          8, fix=515, start=('set body density 1', 'recalc'), exact={'grav': tet_moment()},
          shift=(0.3, -0.2, 0), axis=(0, 0, 1), power=4),
    Model('volconst', THREE, 'quantity len energy modulus 2 volconst 5 method edge_length global', 9, fix=521,
          alt='method_instance part method edge_length global\nquantity len energy modulus 2 volconst 5 method part\n',
          exact={'len': 16, 'E': 16}),
    Model('volconst-modulus-one', THREE, 'quantity len energy volconst 5 method edge_length global', 9,
          exact={'len': 8, 'E': 8}),
    Model('volconst-function', THREE, '''
method_instance part method edge_length global
quantity len energy modulus 2 volconst 5 function part.value^2''', 9, fix=521, skip=('modulus',),
          exact={'part': 3, 'len': 28, 'E': 28}),
    *TORUS_VOLUMES,
    *[Model(f'edge_area-torus-{name}{wrapped}', geometry, 'quantity surf energy method edge_area global', 10, fix=fix,
            head='string\n' + CELL2, start=start, exact=exact,
            skip=('symmetry', 'reload') if start else ('symmetry',))  # FIX-713: a Lagrange dump of a plane string crashes
      for name, count, start, fix in (('linear', 1, (), None), ('quadratic', 2, ('quadratic',), None),
                                      ('lagrange2', 2, ('lagrange 2',), 524), ('lagrange4', 4, ('lagrange 4',), 524))
      for wrapped, geometry, exact in (('', flat(count, ['* *']*3), {'surf': 0.575, 'E': 0.575}),
                                       ('-wrapped', flat(count, ['+ -', '* +', '- *']), {}))],
    Model('johndust', Geometry([(1, 0, 0), (0.5, 0.75**0.5, 0)]), 'quantity jms energy method johndust global', 10, fix=525,
          exact={'jms': 5*math.pi/6, 'E': 5*math.pi/6}, skip=('hessian',)),
    Model('johndust-antipodes', Geometry([(1, 0, 0), (0.5, 0.75**0.5, 0), (-1, 0, 0)]),
          'quantity jms energy method johndust global', 10, fix=525, exact={'jms': math.pi*(13/12 + 2/27**0.5)},
          skip=('hessian', 'force', 'symmetry')),  # not smooth at distance 2
    Model('edge_scalar', PATH, 'quantity es energy method edge_scalar_integral global\nscalar_integrand: x^2 + y*z', 10,
          shift=None, axis=None, power=3),
    Model('edge_scalar-zero-length', Geometry([(0, 0, 0), (0, 0, 0)], edges=[(1, 2)]),
          'quantity es energy method edge_scalar_integral global\nscalar_integrand: x^2', 10, fix=527,
          exact={'es': 0, 'E': 0}, shift=None, axis=None, power=3, skip=('hessian',)),
    *INTEGRALS, *K_VECTOR, *CLASSIC, *VOLUMES, *THIN, *SQUARES,
    *EXACT_TRACERS, *HIGH, *HIGH_EXACT,
    Model('2form_sq-cancels', UNIT4, """
integral_order_2d 2
quantity part energy method facet_2form_sq_integral global
form_integrand:
q1: x1 - x2\nq2: 0\nq3: 0\nq4: 0\nq5: 0\nq6: 0""", 12, fix=640, exact={'part': 0}, shift=None, axis=None, skip=('hessian',)),
    Model('2form_sq-constant', UNIT4, """
quantity part energy method facet_2form_sq_integral global
form_integrand:
q1: 3\nq2: 0\nq3: 0\nq4: 0\nq5: 0\nq6: 0""", 12, fix=640, exact={'part': 2.25}, axis=None, shift=(0.3, -0.2, 0.5, 0.1),
          power=4, skip=('hessian',)),
    Model('general-4d', UNIT4, 'quantity part energy method facet_general_integral global\nscalar_integrand: x4*x7', 12, fix=637,
          error='5904'),
]

# Knot energies of vertices. Every pair of vertices counts twice.
SQUARE = Geometry([(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)], edges=[(1, 2), (2, 3), (3, 4), (4, 1)])
TRIANGLE = Geometry([(0, 0, 0), (1, 0, 0), (0.5, 0.75**0.5, 0)], edges=[(1, 2), (2, 3), (3, 1)])
PENTAGON = Geometry([(math.cos(0.4*math.pi*i), math.sin(0.4*math.pi*i), 0) for i in range(5)],
                    edges=[(i + 1, (i + 1) % 5 + 1) for i in range(5)])
class KnotSelection(Geometry):
    def __init__(self, selected):
        square = [(0, 0, 0), (2, 0, 0), (2, 2, 0), (0, 2, 0)]
        edges = [(1, 2), (2, 3), (3, 4), (4, 1)]
        super().__init__(square + [(x+5, y, z) for x, y, z in square],
                         edges=edges + [(a+4, b+4) for a, b in edges], edge_text='tension 0')
        self.selected = selected

    def text(self):
        lines = super().text().splitlines()
        for i in self.selected:
            lines[i] += ' knot'
        return '\n'.join(lines) + '\n'


MODELS += [Model('uniform-selection-'+str(ids[0]), KnotSelection(ids),
                 'quantity knot energy method uniform_knot_energy', 13, fix=739,
                 error=5937 if len(ids)==1 else None, exact={'knot': 40}, skip=('hessian', 'symmetry'))
           for ids in [(1,), (3,), (5, 6, 7, 8)]]

LOOP = Geometry([(0, 0, 0), (1.1, 0.2, 0.1), (1.4, 1.3, -0.2), (0.2, 0.7, 0.8)], edges=[(1, 2), (2, 3), (3, 4), (4, 1)])
STAR = Geometry(TET_V, edges=[(1, 2), (1, 3), (1, 4)])
TWO = Geometry([(0, 0, 0), (2, 0, 0)], edges=[(1, 2)])


def pairs(geometry, power, weighted=False):
    """The sum over ordered pairs, with weight 1 or the length of the edges at each vertex."""
    v = geometry.vertices
    w = [sum(math.dist(v[a - 1], v[b - 1]) for a, b in geometry.edges if i in (a, b)) if weighted else 1
         for i in range(1, len(v) + 1)]
    return sum(w[i]*w[j]/math.dist(v[i], v[j])**power for i in range(len(v)) for j in range(len(v)) if i != j)


def knot(name, geometry, power, method='knot_energy', rest='', factor=1, **more):
    weighted = method == 'uniform_knot_energy'
    x = factor*pairs(geometry, power, weighted)
    more = {'skip': ('hessian',) if weighted else (), 'multiplier': not weighted and power > 0,
            'power': 2*weighted - power,
            'exact': {'knot': x, 'E': x}, **more}
    return Model(f'{method}-{name}-{power}', geometry, f'parameter knot_power = {power}\nquantity knot energy {rest}method {method} global', 13, **more)


KNOTS = [
    *[knot('two', TWO, p, fix=529) for p in (0, 0.5, 1, 1.5, 2, 3, 4, 6, 8)],
    *[knot(name, g, p, fix=529) for name, g in (('square', SQUARE), ('pentagon', PENTAGON), ('separate', PARALLEL), ('loop', LOOP))
      for p in (1, 2, 3)],
    knot('modulus', TWO, 2, rest='modulus 3 ', factor=3, fix=530),
    Model('knot_energy-moduli', LOOP, '''
method_instance part method knot_energy modulus 0.5 global
quantity knot energy modulus 3 method part''', 13, fix=531, multiplier=True, power=-2,
          exact={'part': pairs(LOOP, 2)/2, 'knot': 1.5*pairs(LOOP, 2)}),
    Model('knot_energy-info-first', LOOP, '''
method_instance part method knot_energy global
quantity info info_only modulus 5 method part
quantity knot energy modulus 3 method part''', 13, fix=530, exact={'E': 3*pairs(LOOP, 2)}),
    Model('knot_energy-function', LOOP, '''
method_instance part method knot_energy modulus 0.5 global
method_instance len method edge_length global
quantity knot energy modulus 3 function part.value^2/len.value''', 13, fix=530, power=-5, skip=('modulus',)),
    knot('charges', LOOP, 2, fix=530, start=('define vertex attribute node_charge real', 'set vertex node_charge id'),
         exact={'knot': sum(2*(i + 1)*(j + 1)/math.dist(LOOP.vertices[i], LOOP.vertices[j])**2 for j in range(4) for i in range(j))}),
    Model('edge_length-multiplier', PATH, 'quantity len energy modulus 2 method edge_length global', 1, multiplier=True),
    *[knot(name, g, p, 'uniform_knot_energy', fix=532)
      for name, g in (('triangle', TRIANGLE), ('square', SQUARE), ('pentagon', PENTAGON), ('loop', LOOP), ('separate', PARALLEL),
                      ('star', STAR)) for p in (1, 2, 3)],
    knot('modulus', LOOP, 2, 'uniform_knot_energy', rest='modulus 3 ', factor=3, fix=532),
]


HEPTAGON = Geometry([(0, 0, 0), (1.1, 0.1, 0.1), (1.8, 0.9, -0.2), (1.5, 1.9, 0.3), (0.6, 2.2, -0.1), (-0.3, 1.6, 0.4),
                     (-0.6, 0.7, -0.3)], edges=[(i + 1, (i + 1) % 7 + 1) for i in range(7)])


def thickness(geometry, power):
    """knot_thickness_p2: every vertex sees the circle through another vertex and the two neighbors of a third"""
    v = geometry.vertices
    near = [[b - 1 if a - 1 == i else a - 1 for a, b in geometry.edges if i in (a - 1, b - 1)] for i in range(len(v))]
    star = [sum(math.dist(v[i], v[j]) for j in near[i]) for i in range(len(v))]
    total = 0
    for w, (j, k) in enumerate(near):
        for u in range(len(v)):
            if u not in (w, j, k):
                a, b, c = math.dist(v[u], v[j]), math.dist(v[j], v[k]), math.dist(v[k], v[u])
                area2 = (a + b + c)*(b + c - a)*(c + a - b)*(a + b - c)/16
                total += star[u]*star[w]*(4*math.sqrt(area2)/(a*b*c))**power
    return total


def hooke(geometry):
    v = geometry.vertices
    out = 0
    for i in range(1, len(v) + 1):
        a, b = (math.dist(v[p - 1], v[q - 1]) for p, q in geometry.edges if i in (p, q))
        out += ((a - b)/(a + b))**2
    return out


KNOTS += [
    *[Model(f'knot_thickness_p2-{p}', HEPTAGON, f'parameter knot_power = {p}\nquantity knot energy method knot_thickness_p2 global',
            13, fix=716, skip=('hessian',), power=2 - p, exact={'knot': thickness(HEPTAGON, p), 'E': thickness(HEPTAGON, p)})
      for p in (2, 3)],
    *[Model(f'local_hooke-{name}', Geometry(LOOP.vertices, edges=LOOP.edges, edge_text='tension 0'), 'quantity knot energy method local_hooke_energy global', 13, fix=717, head=head,
            skip=('hessian',), power=0, exact={'knot': hooke(LOOP), 'E': hooke(LOOP)})
      for name, head in (('film', ''), ('string', 'string\n'))],
    # only the vertices 1 and 2, or 2 to 4, of the quantity repel each other
    *[Model(f'knot_energy-part-{first}', LOOP, 'quantity knot energy method knot_energy', 13, fix=724, skip=('hessian',) if first > 1 else (),
            start=(f'set vertex quantity knot where id >= {first} and id <= {last}',), power=-2,
            exact={'knot': x, 'E': x})
      for first, last in ((1, 2), (2, 4))
      for x in [sum(1/math.dist(LOOP.vertices[i], LOOP.vertices[j])**2
                    for i in range(first - 1, last) for j in range(first - 1, last) if i != j)]],
    Model('knot_energy-charge', LOOP, '''
define vertex attribute charge real
method_instance part method knot_energy element_modulus charge global
quantity knot energy method part''', 13, fix=724, start=('set vertex charge id',), power=-2,
          exact={'knot': sum(2*(i + 1)*(j + 1)/math.dist(LOOP.vertices[i], LOOP.vertices[j])**2 for j in range(4) for i in range(j))}),
    Model('stress_integral-coordinate', TET, 'quantity qstr info_only global_method stress_integral scalar_integrand: x', 13,
          fix=705, error='5920'),
]
MODELS += KNOTS


# Knot energies of pairs of edges and of facets.
def middle(points): return tuple(sum(x)/len(points) for x in zip(*points))
def scaled(a, x): return tuple(a*y for y in x)


def ends(geometry): return [[geometry.vertices[i - 1] for i in e] for e in geometry.edges]


def projected(geometry, power):
    """The sum over ordered pairs of both projected terms; the sines come from cross products."""
    total = 0
    for a, b in itertools.permutations(ends(geometry), 2):
        r = sub(middle(b), middle(a))
        far, u, v = math.hypot(*r), sub(a[1], a[0]), sub(b[1], b[0])
        total += sum(math.hypot(*u)*math.hypot(*v)/far**power*(math.hypot(*cross(w, r))/math.hypot(*w)/far)**power for w in (u, v))
    return total


def proj(name, geometry, power, fix=536, rest='', factor=1, **more):
    x = factor*projected(geometry, power)
    return Model(f'proj_knot_energy-{name}-{power}', geometry, f'parameter knot_power = {power}\nquantity knot energy {rest}method proj_knot_energy global',
                 13, fix=fix, **{'power': 2 - power, 'skip': ('hessian',), 'exact': {'knot': x, 'E': x}, **more})


def near(a, b):
    """Least distance of two segments by nested search; the distance is convex."""
    def least(f):
        lo, hi = 0.0, 1.0
        for _ in range(80):
            p, q = lo + (hi - lo)/3, hi - (hi - lo)/3
            lo, hi = (lo, q) if f(p) <= f(q) else (p, hi)
        return min(f(0.0), f(1.0), f((lo + hi)/2))
    def at(e, s): return tuple(x + s*(y - x) for x, y in zip(*e))
    return least(lambda s: least(lambda t: math.dist(at(a, s), at(b, t))))


def closest(name, points, chain, want, fix=538):
    """Two edges, in all four orientations. want: the squared distance, or None for no pair."""
    out = []
    for flip in range(4):
        edges = [e[::-1] if flip >> i & 1 else e for i, e in enumerate(chain)]
        g = Geometry(points, edges=edges)
        a, b = ends(g)
        if want is not None and abs(near(a, b)**2 - want) > 1e-7:
            raise SystemExit(f'closest {name}: wrong expected value')
        x = 0.0 if want is None else 2*math.dist(*a)*math.dist(*b)/want
        for label, shape in (('', g), ('-turned', g.moved(turn((1, 2, 3))))):
            out.append(Model(f'edge_min_knot_energy-{name}-{flip}{label}', shape, 'quantity knot info_only method edge_min_knot_energy global', 13,
                             fix=fix, exact={'knot': x}, skip=('force', 'hessian'), reverse=None, shift=None, axis=None))
    return out


def corners(geometry): return [[geometry.vertices[i - 1] for i in f] for f in geometry.faces]


def spheres(geometry, far_power, angle_power):
    """The sum over ordered pairs of facets. The normal of one facet, reflected in the plane normal to r, is the normal at
    the other midpoint of the sphere that is tangent to the first facet."""
    total = 0
    for f, g in itertools.permutations(corners(geometry), 2):
        r = sub(middle(g), middle(f))
        m, n = (scaled(0.5, cross(sub(x[1], x[0]), sub(x[2], x[0]))) for x in (f, g))
        areas = math.hypot(*m)*math.hypot(*n)
        cosine = dot(m, sub(n, scaled(2*dot(n, r)/dot(r, r), r)))/areas
        total += areas/math.hypot(*r)**far_power*(max(1 - cosine, 0)**angle_power if angle_power else 1)
    return total


def sphere(name, geometry, far_power=None, angle_power=None, fix=542, **more):
    p, q = 4 if far_power is None else far_power, 1 if angle_power is None else angle_power
    head = ('' if far_power is None else f'parameter surface_knot_power = {p}\n') + ('' if angle_power is None else f'parameter surface_cos_power = {q}\n')
    x = spheres(geometry, p, q)
    return Model(f'sphere_knot_energy-{name}-{p}-{q}', geometry, head + 'quantity ball energy method sphere_knot_energy global', 13, fix=fix,
                 **{'power': 4 - p, 'skip': ('hessian',), 'exact': {'ball': x, 'E': x}, **more})


# Charges on the vertices of films, each the area of the facets at the vertex (the length of the edges in the string model).
def area(points):
    """Of a triangle in any dimension."""
    a, b, c = points
    u, v = sub(b, a), sub(c, a)
    return math.sqrt(dot(u, u)*dot(v, v) - dot(u, v)**2)/2


def inverse(power): return lambda d: dot(d, d)**(-power/2)


def charged(geometry, f, near=False, apart=None):
    """The sum of w_i*w_j*f(x_i - x_j) over ordered pairs: all, those with an edge, or those with different values in apart."""
    v, n = geometry.vertices, len(geometry.vertices)
    if geometry.faces:
        w = [sum(area(c) for face, c in zip(geometry.faces, corners(geometry)) if i + 1 in face) for i in range(n)]
    else:
        w = [sum(math.dist(*e) for pair, e in zip(geometry.edges, ends(geometry)) if i + 1 in pair) for i in range(n)]
    joined = {frozenset(p) for face in geometry.faces for p in itertools.combinations(face, 2)} | {frozenset(e) for e in geometry.edges}
    return sum(w[i]*w[j]*f(sub(v[i], v[j])) for i in range(n) for j in range(n)
               if i != j and (not near or frozenset((i + 1, j + 1)) in joined) and (not apart or apart[i] != apart[j]))


def both(order):
    parts = {'proj': 'quantity knot energy method proj_knot_energy global\n', 'sphere': 'quantity ball energy method sphere_knot_energy global\n',
             'buck': 'quantity buck energy method buck_knot_energy global\n', 'facet': 'quantity star energy method facet_knot_energy global\n'}
    exact = {'knot': projected(PRISM, 2)} if 'proj' in order else {}
    if 'sphere' in order:
        exact['ball'] = spheres(PRISM, 4, 1)
    if 'buck' in order:
        exact['buck'] = sum((sum(math.dist(x, y) for x in a for y in b) - 2*math.dist(*a) - 2*math.dist(*b))**-2
                            for a, b in itertools.permutations(ends(PRISM), 2) if not {*a} & {*b})
    if 'facet' in order:
        exact['star'] = charged(PRISM, inverse(4))
    # facet_knot_energy reads facet areas, which fails after convert_to_quantities (FIX-723).
    return Model('exponents-' + '-'.join(order), PRISM, 'parameter knot_power = 2\nparameter surface_knot_power = 4\n' + ''.join(parts[x] for x in order), 13,
                 fix=535, exact=exact, skip=('hessian', *(('convert',) if 'facet' in order else ())))


CROSSWISE = Geometry([(-0.5, 0, 0), (0.5, 0, 0), (2, -0.5, 0), (2, 0.5, 0)], edges=[(1, 2), (3, 4)])
AXIAL = Geometry([(-0.5, 0, 0), (0.5, 0, 0), (1.5, 0, 0), (2.5, 0, 0)], edges=[(1, 2), (3, 4)])
OBLIQUE = AXIAL.moved(turn((1, 2, 3)))  # still on one line, but with rounding errors
SKEW = Geometry([(0, 0, 0), (1.1, 0.2, 0.1), (0.4, 1.3, -0.2), (0.2, 0.7, 0.8)], edges=[(1, 2), (3, 4)])
RIGHT = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
LAYERS = Geometry(RIGHT + [(x, y, 1) for x, y, _ in RIGHT], [(1, 2, 3), (4, 5, 6)])
TILTED = Geometry(RIGHT + [(0.2, 0.1, 1), (1.3, 0.2, 1.4), (0.1, 0.9, 0.8)], [(1, 2, 3), (4, 5, 6)])
PRISM = Geometry([(x, y, 3*z) for x, y, z in TILTED.vertices], TILTED.faces, edges=[(1, 2), (2, 3), (3, 1), (4, 5), (5, 6), (6, 4)])
REGULAR = Geometry([(1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)], [(1, 2, 3), (1, 4, 2), (1, 3, 4), (2, 4, 3)])  # cospherical facets

PAIRS = [
    proj('ledger', PARALLEL, 2, exact={'knot': 1.0, 'E': 1.0}),
    *[proj(name, g, p) for name, g in (('parallel', PARALLEL), ('skew', SKEW), ('loop', LOOP), ('star', STAR)) for p in (0, 0.5, 1, 2, 3, 4.5)],
    proj('modulus', LOOP, 2, rest='modulus 3 ', factor=3),
    proj('crosswise', CROSSWISE, 2, fix=537, exact={'knot': 0.5, 'E': 0.5}),
    *[proj('crosswise', CROSSWISE, p, fix=537) for p in (0, 3, 4)],
    *[proj(name, g, p, fix=537, exact={'knot': 0, 'E': 0}) for name, g in (('axial', AXIAL), ('oblique', OBLIQUE)) for p in (2, 3)],
    *[both(order) for order in (('proj', 'sphere'), ('sphere', 'proj'), ('buck', 'sphere'), ('sphere', 'buck'), ('proj', 'facet'), ('facet', 'proj'))],
    *closest('endpoints', [(0, 0, 0), (1, 0, 0), (2, 1, 0), (3, 1, 0)], [(1, 2), (3, 4)], 2),
    *closest('longer', [(0, 0, 0), (3, 0, 0), (4, 1, 0), (5, 1, 0)], [(1, 2), (3, 4)], 2),
    *closest('shorter', [(4, 1, 0), (5, 1, 0), (0, 0, 0), (3, 0, 0)], [(1, 2), (3, 4)], 2),
    *closest('overlap', [(0, 0, 0), (3, 0, 0), (2, 1, 0), (4, 1, 0)], [(1, 2), (3, 4)], 1),
    *closest('inside', [(0, 0, 0), (3, 0, 0), (1, 1, 0), (2, 1, 0)], [(1, 2), (3, 4)], 1),
    *closest('axial', [(0, 0, 0), (1, 0, 0), (3, 0, 0), (4, 0, 0)], [(1, 2), (3, 4)], 4),
    *closest('crossing', [(-1, 0, 0), (1, 0, 0), (0.5, -1, 1), (0.5, 1, 1)], [(1, 2), (3, 4)], 1),
    *closest('side', [(-1, 0, 0), (1, 0, 0), (3, -1, 0), (3, 1, 0)], [(1, 2), (3, 4)], 4),
    *closest('neighbors', [(1, 0, 0), (0, 0, 0), (0, 1, 0)], [(1, 2), (2, 3)], None, fix=539),
    *closest('straight', [(1, 0, 0), (0, 0, 0), (-1, 0, 0)], [(1, 2), (2, 3)], None, fix=539),
    *[sphere('layers', LAYERS, 4, q) for q in (0, 0.00005, -0.00005, 0.5, 1, 2)],
    *[sphere('tilted', TILTED, p, q) for p in (1, 4, 5) for q in (0, 0.00005, 0.5, 1, 3)],
    *[sphere('cospherical', REGULAR, 4, q, exact={'ball': 0, 'E': 0}) for q in (1, 2)],
    sphere('cospherical', REGULAR, 4, 0.00005, exact={'ball': 0, 'E': 0}, skip=('hessian', 'force')),  # a cusp, without differences
    sphere('defaults', TILTED, fix=543),
    sphere('manual', TILTED, 4, 1, fix=543),
]
MODELS += PAIRS


OPEN = Geometry(TET_V, [(1, 2, 3), (1, 4, 2)])                                     # a film with a boundary
BOOK = Geometry(TET_V + [(0.5, -0.9, 0.3)], [(1, 2, 3), (1, 2, 4), (1, 2, 5)])       # three facets on one edge
TOUCH = Geometry(TET_V + [(-0.8, 0.3, 0.5), (-0.6, -0.7, 0.1)], [(1, 2, 3), (1, 5, 6)])  # two films with one vertex in common
UNIT = REGULAR.moved(lambda v: scaled(8**-0.5, v))                                 # regular tetrahedron with side 1
TET4 = Geometry([(*v, w) for v, w in zip(TET_V, (0.1, 0.5, -0.3, 0.7))], TET_F)
FILMS = (('tet', TET), ('open', OPEN), ('book', BOOK), ('touch', TOUCH), ('layers', LAYERS), ('tet4d', TET4))
SPREAD = '(x1^2 + 2*x2^2 + 3*x3^2 + 0.5)'


def spread(d): return d[0]**2 + 2*d[1]**2 + 3*d[2]**2 + 0.5


def film(name, geometry, exponent=4, method='facet_knot_energy', fix=533, factor=1, rest='', **more):
    x = factor*charged(geometry, inverse(exponent), method.endswith('fix'))
    more = {'exact': {'star': x, 'E': x}, 'power': 4 - exponent, 'skip': ('hessian',),
            **({'shift': None, 'axis': None} if len(geometry.vertices[0]) != 3 else {}), **more}
    return Model(f'{method}-{name}-{exponent}', geometry, f'parameter surface_knot_power = {exponent}\nquantity star energy {rest}method {method} global', 14, fix=fix, **more)


def double(name, geometry, parts, fix, apart=None, **more):
    """bi_surface energies. parts: (name, modulus, integrand, the same as a function)"""
    exact = {n: m*charged(geometry, f, apart=apart) for n, m, _, f in parts}
    more = {'skip': ('hessian',), 'shift': None, 'axis': None, 'exact': {**exact, 'E': sum(exact.values())}, **more}
    return Model(f'bi_surface-{name}', geometry, ''.join(f'quantity {n} energy modulus {m} method bi_surface global\nscalar_integrand: {text}\n'
                                                       for n, m, text, _ in parts), 14, fix=fix, **more)


ONE, TWICE, WIDE = ('one', 1, '1', lambda d: 1), ('twice', 1, '2', lambda d: 2), ('wide', 3, SPREAD, spread)
LAST = ('last', 1, 'x4^2', lambda d: d[3]**2)
CHARGES = [
    *[film(name, g, p, method, fix) for method, fix in (('facet_knot_energy', 533), ('facet_knot_energy_fix', 544))
      for name, g in FILMS for p in (0, 1, 2, 4, 5)],
    *[film('side1', UNIT, 4, method, fix, exact={'star': 81/4, 'E': 81/4})
      for method, fix in (('facet_knot_energy', 533), ('facet_knot_energy_fix', 544))],
    *[film('modulus', TET, 4, method, fix, factor=3, rest='modulus 3 ') for method, fix in (('facet_knot_energy', 534), ('facet_knot_energy_fix', 544))],
    *[film('string', Geometry(LOOP.vertices, edges=LOOP.edges, edge_text='tension 0'), 3, method, fix, head='string\n', power=-1) for method, fix in (('facet_knot_energy', 533), ('facet_knot_energy_fix', 544))],
    *[double(f'one-{name}', g, [ONE], 534, power=4) for name, g in FILMS],
    *[double(f'wide-{name}', g, [WIDE], 534) for name, g in FILMS],
    *[double('-'.join(p[0] for p in order), TET, order, 540) for n in (2, 3) for order in itertools.permutations((ONE, TWICE, WIDE), n)],
    double('odd', TET, [('first', 1, 'x1', lambda d: d[0])], 725),
    double('uneven', TET, [('skew', 1, 'x1^2 + x2', lambda d: d[0]**2 + d[1])], 725),
    double('4d-last', TET4, [LAST], 541, power=6),
    double('4d-one-last', TET4, [ONE, LAST], 541),
    double('4d-3d', TET, [('last', 1, 'x3^2', lambda d: d[2]**2)], 534, power=6),
    double('attribute', LAYERS, [ONE, WIDE], 540, apart=[0, 0, 0, 1, 1, 1],
           start=('define vertex attribute bi_surface_attr integer', 'set vertex bi_surface_attr (id > 3) ? 1 : 0')),
    Model('facet_knot_energy-corrected', TET, '''
parameter surface_knot_power = 4
quantity far energy method facet_knot_energy global method facet_knot_energy_fix modulus -1 global''', 14, fix=544, power=0,
          exact={'far': 0, 'E': 0}, skip=('hessian',)),  # all pairs of a tetrahedron are neighbors
    Model('bi_surface-function', TET, f'''
method_instance one method bi_surface global
scalar_integrand: 1
method_instance wide method bi_surface modulus 0.5 global
scalar_integrand: {SPREAD}
quantity ratio energy function wide.value^2/one.value''', 14, fix=534, shift=None, axis=None, skip=('hessian', 'modulus'),
          exact={'E': charged(TET, spread)**2/4/charged(TET, lambda d: 1)}),
]
MODELS += CHARGES


class Simplices(Geometry):
    """The faces are given by their vertices, for the simplex model."""
    def moved(self, move):
        g = super().moved(move)
        g.__class__ = Simplices
        return g

    def text(self):
        return '\n'.join(['vertices', *(f'{i} ' + ' '.join(map(repr, v)) for i, v in enumerate(self.vertices, 1)), 'faces',
                          *(f'{i} ' + ' '.join(map(str, f)) + ' ' + self.face_text for i, f in enumerate(self.faces, 1))]) + '\n'


SIMPLEX = {'head': 'surface_dimension 2\nsimplex_representation\n'}
MODELS += [make(f'simplex-{name}', Simplices(g.vertices, g.faces), *rest, **SIMPLEX) for name, g in (('tet', TET), ('open', OPEN), ('tet4d', TET4))
           for make, *rest in ((film, 3), (double, [ONE, WIDE], 540))]


# Elastic facets. The reference is the energy of the three-dimensional material, with the thickness strain that minimizes it.
def neo_density(tr, d, lam, mu):
    if not mu:
        return Decimal(0)
    r, log = lam/mu/2, d.ln()       # x = ln(C33) solves exp(x) - 1 + r*(x + ln d) = 0
    x = max(-log, Decimal(0)) if r > 0 else Decimal(0)   # the left side is convex: Newton steps come down to the solution
    for _ in range(400):
        e = x.exp()
        step = (e - 1 + r*(x + log))/(e + r)
        x -= step
        if abs(step) < Decimal('1e-55'):
            break
    else:
        raise ArithmeticError('no plane stress state')
    log += x                        # 2*ln(J)
    return mu/2*(tr + x.exp() - 3) - mu/2*log + lam/8*log*log


def svk_density(tr, d, lam, mu, alpha, theta):
    beta = (3*lam + 2*mu)*alpha*theta
    e = (tr - 2)/2
    square = (tr*tr - 2*d - 2*tr + 2)/4      # Tr(E^2), from Tr(C^2) = tr^2 - 2*d
    e33 = (beta - lam*e)/(lam + 2*mu)
    return lam/2*(e + e33)**2 + mu*(square + e33*e33) - beta*(e + e33)


def elastic_energy(density, faces, form, coefficients, factor=1):
    s11, s12, s22 = (Decimal(x) for x in form)
    det = s11*s22 - s12*s12
    coefficients = [Decimal(x) for x in coefficients]
    def energy(vertices):
        total = Decimal(0)
        for face in faces:
            p, q, r = (vertices[i - 1] for i in face)
            a, b = sub(q, p), sub(r, p)
            f11, f12, f22 = dot(a, a), dot(a, b), dot(b, b)
            total += density((f11*s22 - 2*f12*s12 + f22*s11)/det, (f11*f22 - f12*f12)/det, *coefficients)
        return Decimal(factor)*det.sqrt()/2*total
    return energy


def exact_value(energy, vertices):
    with localcontext() as c:
        c.prec = 60
        return float(energy([tuple(map(Decimal, v)) for v in vertices]))


def linear_density(tr, d, poisson):
    return ((tr*tr - 2*d - 2*tr + 2)/4 + poisson*((tr - 2)/2)**2/(1 - poisson))/2/(1 + poisson)


def relaxed_density(tr, d, poisson):
    """stressed in both directions, in one (the larger strain counts) or in none"""
    mean, root = (tr - 2)/4, max(tr*tr/4 - d, Decimal(0)).sqrt()/2
    high, low = mean + root, mean - root
    return Decimal(0) if high <= 0 else high*high/2 if low + poisson*high <= 0 else linear_density(tr, d, poisson)


ELASTIC = {'linear': ('linear_elastic', linear_density, ('poisson_ratio',)),
           'relaxed': ('relaxed_elastic_A', relaxed_density, ('poisson_ratio',)),
           'dirichlet': ('dirichlet_elastic', lambda tr, d: tr, ()),
           'neo': ('neo_hookean', neo_density, ('neo_lambda', 'neo_mu')),
           'svk': ('SVK_elastic', svk_density, ('SVK_lambda', 'SVK_mu', 'SVK_alpha', 'SVK_theta'))}


def elastic(name, vertices, form, fix, neo=None, svk=None, linear=None, relaxed=None, dirichlet=None, order='neo svk linear relaxed dirichlet', faces=((1, 2, 3),), modulus=1, **more):
    """neo to dirichlet: the coefficients of the methods that the model uses"""
    given = {'neo': neo, 'svk': svk, 'linear': linear, 'relaxed': relaxed, 'dirichlet': dirichlet}
    used = [k for k in order.split() if given[k] is not None]
    head = 'define facet attribute form_factors real[3]\n'
    text = 'tension 0 form_factors {%r,%r,%r}' % tuple(form)
    decl, parts = '', {}
    for k in used:
        method, density, attributes = ELASTIC[k]
        head += ''.join(f'define facet attribute {a} real\n' for a in attributes)
        text += ''.join(f' {a} {x!r}' for a, x in zip(attributes, given[k]))
        decl += f'quantity {k}_q energy modulus {repr(modulus).replace("+", "")} method {method} global\n'
        parts[f'{k}_q'] = elastic_energy(density, faces, form, given[k], modulus)
    if 'error' not in more:
        exact = {n: exact_value(e, vertices) for n, e in parts.items()}
        more = {'exact': {**exact, 'E': sum(exact.values())}, 'energy': lambda v: sum(e(v) for e in parts.values()), **more}
    return Model(f'elastic-{name}', Geometry(vertices, faces, face_text=text), decl, 15, fix=fix, head=head, reverse=None, reorder=True, **more)


# Reference triangles (s11, s12, s22) and facets that are stretched, sheared, compressed and out of the plane.
FORMS = (('right', (1, 0, 1)), ('unequal', (1, 0, 4)), ('oblique', (1.3, 0.4, 0.9)), ('narrow', (1.0, -0.9, 1.1)))
BENT = [(0, 0, 0), (1.1, 0.2, 0.1), (0.3, 1.4, -0.2)]
SMALL = [(0.1, 0, 0), (0.6, 0.2, 0.1), (0.3, 0.5, -0.1)]
MATERIALS = (('even', {'neo': (2, 1)}), ('soft', {'neo': (0.0025, 1)}), ('zero', {'neo': (0, 1)}), ('auxetic', {'neo': (-0.1, 1)}),
             ('stiff', {'neo': (300, 1.5)}), ('cold', {'svk': (2, 1, 0, 0)}), ('hot', {'svk': (2, 1, 0.1, 3)}), ('shear', {'svk': (0, 1.5, 0, 0)}))
TINY = [(0, 0, 0), (1, 0, 2.0**-14), (0, 1, 0)]
VALUES = ('force', 'hessian', 'modulus', 'convert', 'symmetry')   # skipped where the numbers are too small or too large for differences
WRINKLED = [(0, 0, 0), (1.9, 0.1, 0.2), (0.1, 0.4, -0.1)]
CYCLES = ((1, 2, 3), (2, 3, 1), (3, 1, 2))
UPRIGHT = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
SHEET = [(0, 0, 0), (3, 0.2, 0), (1.2, 2.9, 0.1), (1.3, 1.1, 0)]
FAN = ((1, 2, 4), (2, 3, 4), (3, 1, 4))
MODELS += [
    *[elastic(f'{material}-{form}-{shape}', at, s, 550 if form == 'unequal' else 551 if 'neo' in m else 549, **m)
      for material, m in MATERIALS for form, s in FORMS for shape, at in (('bent', BENT), ('small', SMALL))],
    # At rest, with parameter sets of FIX-547 and with exp(2*mu/lambda) far out of range
    *[elastic(f'rest-{lam}', UPRIGHT, (1, 0, 1), 547, neo=(lam, 1)) for lam in (2, 0.0025, 1e-12, 0, -0.5)],
    elastic('rest-svk', UPRIGHT, (1, 0, 1), 549, svk=(2, 1, 0, 0)),
    elastic('rest-none', BENT, (1, 0, 1), 547, neo=(0, 0)),
    elastic('fluid', BENT, (1, 0, 1), 547, neo=(3, 0)),
    *[elastic(f'far-{scale}-{lam}', [scaled(scale, v) for v in BENT], (1, 0, 1), 547, neo=(lam, 1), modulus=min(1.0, scale**-2), skip=VALUES)
      for scale in (1e-6, 1e-2, 30, 1e6) for lam in (0.0025, 0.3, 2, 1e4)],
    elastic('collapsed', [(0, 0, 0), (1, 0, 0), (2, 0, 0)], (1, 0, 1), 547, neo=(2, 1), error='5905'),
    elastic('no-state', SMALL, (1, 0, 1), 547, neo=(-1.9, 1), error='5906'),
    # FIX-548: both methods in one model
    *[elastic(f'both-{order.replace(" ", "-")}', [(0, 0, 0), (2, 0, 0), (0, 1, 0)], (1, 0, 1), 548, neo=(4, 2), svk=(2, 1, 0, 0), order=order)
      for order in ('neo svk', 'svk neo')],
    # The examples of FIX-549 to FIX-551
    elastic('ledger-550', [(0, 0, 0), (1, 0, 0), (1, 2, 0)], (1, 0, 4), 550, svk=(2, 1, 0, 0)),
    elastic('ledger-551', [(0, 0, 0), (1, 1, 0), (0, 1, 0)], (1, 0, 1), 551, neo=(2, 1)),
    # FIX-552: the modulus makes the energy of a small strain about 1
    elastic('tiny-svk', TINY, (1, 0, 1), 552, svk=(1, 1, 0, 0), modulus=2.0**58, skip=VALUES),
    elastic('tiny-neo', TINY, (1, 0, 1), 552, neo=(1, 1), modulus=2.0**58, skip=VALUES),
    elastic('4d-neo', [(*v, w) for v, w in zip(BENT, (0, 0.3, -0.4))], (1.3, 0.4, 0.9), 551, neo=(2, 1), axis=None, shift=(0.3, -0.2, 0.5, 0.1)),
    elastic('4d-svk', [(*v, w) for v, w in zip(BENT, (0, 0.3, -0.4))], (1.3, 0.4, 0.9), 549, svk=(2, 1, 0.1, 3), axis=None, shift=(0.3, -0.2, 0.5, 0.1)),
    *[elastic(f'fan-{material}-{form}', SHEET, s, 549, faces=FAN, newton=('fix vertices where id < 4', 'hessian_normal off'), **m)
      for material, m in MATERIALS for form, s in FORMS[:3]],
    # FIX-553, and the energies of the manual (FIX-557, FIX-559)
    *[elastic(f'{method}-{form}-{shape}', at, s, 553, **{method: () if method == 'dirichlet' else (0.3,)})
      for method in ('linear', 'relaxed', 'dirichlet') for form, s in FORMS for shape, at in (('bent', BENT), ('small', SMALL), ('wrinkled', WRINKLED))],
    elastic('ledger-553', UPRIGHT, (1, 0, 1), 553, linear=(0,)),
    elastic('ledger-557', [scaled(2, v) for v in UPRIGHT], (1, 0, 1), 557, dirichlet=()),
    *[Model(f'elastic-general-{name}', Geometry(at, [(1, 2, 3)], face_text='tension 0 elastic_basis {{1.1,0.2},{-0.3,0.9}} elastic_coeff {%s}' % c),
            'quantity gen energy method general_linear_elastic global', 15, fix=553, reverse=None, reorder=True,
            head='define facet attribute elastic_basis real[2][2]\ndefine facet attribute elastic_coeff real[6]\n')
      for name, at in (('bent', BENT), ('small', SMALL)) for c in ('2,1.5,0.4,0.3,-0.2,1.7',)],
    Model('elastic-mirror', Geometry(BENT, [(1, 2, 3)], face_text='tension 0 poisson_ratio 0.3 form_factors {1.3,0.4,0.9}'),
          'quantity lin energy method linear_elastic global', 15, fix=553, start=('transform_expr "a"', 'detorus'), skip=[x for x in ALL if x != 'value'],
          exact={'E': 2*exact_value(elastic_energy(linear_density, [(1, 2, 3)], (1.3, 0.4, 0.9), (0.3,)), BENT)},
          head='view_transform_generators 1\n-1 0 0 -1\n0 1 0 0\n0 0 1 0\n0 0 0 1\ndefine facet attribute poisson_ratio real\ndefine facet attribute form_factors real[3]\n'),
    # Five dimensions: the last two coordinates are the unstrained shape
    *[Model(f'{method}-order-{k}', Geometry([(*v, *w) for v, w in zip(BENT, ((0, 0), (1.1, 0.2), (-0.3, 0.9)))], [f], face_text='tension 0 poisson_ratio 0.3'),
            f'quantity lin energy method {method} global', 15, fix=554, axis=None, shift=(0.3, -0.2, 0.5, 0.1, 0.4), reorder=True, reverse=1,
            head='define facet attribute poisson_ratio real\n', exact={'lin': exact_value(elastic_energy(density, [(1, 2, 3)], (1.25, -0.15, 0.9), (0.3,)), BENT)})
      for method, density in (('linear_elastic_B', linear_density), ('relaxed_elastic', relaxed_density)) for k, f in enumerate(CYCLES)],
    *[Model(f'{method}-collapsed-{k}-{command}', Geometry([(*v, *w) for v, w in zip(BENT, ((0, 0), (0, 0), (1, 0)))], [f], face_text='tension 0 poisson_ratio 0.3'),
            f'quantity lin energy method {method} global', 15, fix=554, error=error, start=(command,), head='define facet attribute poisson_ratio real\n')
      for method, error in (('linear_elastic_B', '2158'), ('relaxed_elastic', '2162')) for k, f in enumerate(CYCLES) for command in ('g', 'hessian')],
    # FIX-559: strains 3/2 and -3/8 (one stress), and 3/2 twice (two stresses)
    *[Model(f'relaxed-parts-{name}', Geometry([(0, 0, 0, 0, 0), (2, 0, 0, 1, 0), (0, y, 0, 0, 1)], [(1, 2, 3)], face_text='tension 0 poisson_ratio 0'),
            'quantity all_q energy method relaxed_elastic global\nquantity one_q info_only method relaxed_elastic1 global\nquantity two_q info_only method relaxed_elastic2 global',
            15, fix=559, axis=None, shift=None, reorder=True, head='define facet attribute poisson_ratio real\n', exact={'all_q': one + two, 'one_q': one, 'two_q': two})
      for name, y, one, two in (('one', 0.5, 9/16, 0), ('two', 2, 0, 9/8))],
    # FIX-555 and FIX-558. The modulus makes the integrals about 1
    *[Model(f'stress-{name}-{c}', Geometry(at, [(1, 2, 3)], face_text='tension 1'), f'quantity s_q info_only modulus {m} method stress_integral global\nscalar_integrand: {c}',
            15, fix=fix, exact={'s_q': x}, axis=(1, 2, 3) if c == 40 else None,
            skip=('force', 'hessian', 'passes', *(('convert',) if name in ('ledger', 'upright') else ())))  # a force below rounding (FIX-727)
      for name, at, m, fix, values in (
          ('unit', UPRIGHT, 1, 558, {11: 0.5, 12: 0, 33: 0, 40: 1, 10: 0.5, 30: 0, 130: 0.5, 3: 0}),
          ('ledger', [(0, 0, 0), (1, 0, 0), (1, 2.0**-30, 0)], 2**30, 555, {11: 0.5, 22: 0.5, 33: 0, 40: 1}),
          ('upright', [(0, 0, 0), (1, 0, 0), (0, 2.0**-30, 0)], 2**30, 555, {11: 0.5, 40: 1}),
          ('small', [scaled(2.0**-300, v) for v in UPRIGHT], '%s' % repr(2.0**600).replace('+', ''), 555, {11: 0.5, 40: 1}),
          ('flat', [(0, 0, 0), (1, 0, 0), (2, 0, 0)], 1, 555, {11: 0, 40: 0}))
      for c, x in values.items()],
]



def klein_length(head, tail):
    a, b, ab = (1 - dot(x, y) for x, y in ((head, head), (tail, tail), (head, tail)))
    x = ((ab*ab - a*b)/(a*b)).sqrt()
    return (x + (1 + x*x).sqrt()).ln()


def klein(name, vertices, fix, metric=True, edges=((1, 2),), tension=None, **rest):
    """A string in the Klein disk or ball, with KLEIN_METRIC and tensions, or with the named method. tension None: each
    edge has energy 1, so that relative errors of short lengths are seen."""
    with localcontext() as c:
        c.prec = 60
        at = [tuple(map(Decimal, map(float, v))) for v in vertices]
        weights = [1]*len(edges) if 'error' in rest else [Decimal(float(tension or 1/klein_length(at[a - 1], at[b - 1]))) for a, b in edges]

        def energy(v):
            return sum((w*klein_length(v[a - 1], v[b - 1]) for w, (a, b) in zip(weights, edges)), Decimal(0))
        if 'error' not in rest:
            rest.update(energy=energy, exact={'E': float(energy(at))})
    decl, head, text = '', 'string\nklein_metric\n', [f'tension {float(w)!r}' for w in weights]
    if not metric:
        decl, head, text = '\n'.join(f'quantity k{i} energy modulus {float(w)!r} method klein_length' for i, w in enumerate(weights)), 'string\n', \
            [f'tension 0 k{i}' for i in range(len(edges))]
    rest['head'] = head + rest.pop('after', '')
    return Model(f'klein-{name}-{"metric" if metric else "named"}', Geometry(vertices, edges=edges, edge_text=text), decl, 16, fix=fix,
                 shift=None, axis=rest.pop('axis', None), skip=('hessian', *(('modulus',) if metric else ()), *rest.pop('skip', ())), start=rest.pop('start', () if 'error' in rest else ('metric_conversion off',)), **rest)


def klein_edges():
    """Points at hyperbolic distance about 1e-12 to 10 from a base point, in directions along and across the radius"""
    out = []
    for place, base in (('centre', (0.0, 0.0)), ('inside', (0.3, -0.2)), ('outer', (0.6*0.9999, 0.8*0.9999)), ('edge', (0.6 - 6e-11, 0.8 - 8e-11))):
        r = math.hypot(*base)
        u = (base[0]/r, base[1]/r) if r else (1.0, 0.0)
        room = 1 - r*r
        for way in ('radial', 'across', 'oblique'):
            for size in ('1e-12', '1e-9', '1e-6', '1e-3', '0.1', '1', '10'):
                t = math.tanh(float(size))
                if way == 'radial':   # inwards: room for a length of 10
                    step = (-u[0]*t*room/(1 - r*t), -u[1]*t*room/(1 - r*t))
                elif way == 'across':
                    step = (-u[1]*t*math.sqrt(room), u[0]*t*math.sqrt(room))
                else:
                    if place != 'inside':
                        continue
                    step = (0.6*t, 0.7*t) if t < 0.9 else (0.6*0.9*t, 0.7*0.9*t)
                end = (base[0] + step[0], base[1] + step[1])
                if end != base and 1 - dot(end, end) > 1e-14:   # rounding can move others out of the disk
                    out.append((f'{place}-{way}-{size}', [base, end]))
    return out


KLEIN_PATH = [(0.1, 0.2), (0.6, -0.3), (-0.5, -0.7)]
KLEIN_BALL = [(0.1, 0.2, 0.3), (0.6, -0.3, -0.1), (-0.5, -0.4, 0.6)]
KLEIN_FACET = Geometry(KLEIN_BALL, [(1, 2, 3)], face_text='')
MODELS += [
    *[klein(name, v, 562, metric, skip=[t for t in ALL if t not in ('value', 'derivatives', 'convert')]) for name, v in klein_edges() for metric in (True, False)],
    *[klein(name, v, 560, metric, ((1, 2), (2, 3)), tension, axis=axis) for metric in (True, False) for tension in (1, 3)
      for name, v, axis in ((f'path{tension}', KLEIN_PATH, None), (f'ball{tension}', KLEIN_BALL, (1, 2, 3)))],
    klein('ledger-560', [(0, 0), (0.5, 0)], 560, tension=3),
    klein('ledger-562', [(0, 0), (2.0**-30, 0)], 562, skip=['force']),
    *[klein(f'outside-{name}', v, 561, metric, error='2087') for metric in (True, False) for name, v in (
        ('both', [(2, 0), (-2, 0)]), ('one', [(2, 0), (0, 0)]), ('other', [(0, 0), (0, -1.5)]), ('circle', [(1, 0), (0, 0)]), ('near', [(2, 0), (2, 0.1)]))],
    *[klein(f'order-{start.replace(" ", "-")}', KLEIN_PATH, 563, metric, error='5908', start=(start,)) for metric in (True, False) for start in ('quadratic', 'lagrange 1', 'lagrange 3', 'M 2')],
    *[klein(f'load-{order.replace(" ", "-")}', KLEIN_PATH, 563, metric, ((1, 3, 2),), error='5908', after=order + '\n') for metric, order in ((True, 'quadratic'), (False, 'quadratic'), (True, 'lagrange_order 2'))],   # a named one crashes with order 2 (FIX-713),
    *[Model(f'klein-facet-{start}-{len(decl)}', KLEIN_FACET, decl, 16, fix=563, head=head, start=(start,), error='5908')
      for start in ('quadratic', 'lagrange 2') for decl, head in (('', 'klein_metric\n'), ('quantity area_q info_only method klein_area global', ''))],
]

def arctan(x):
    """Decimal arc tangent: halve the angle, then the series"""
    n = 0
    while abs(x) > Decimal('0.05'):
        x = x/(1 + (1 + x*x).sqrt())
        n += 1
    total = term = x
    k = 1
    while abs(term) > abs(x)*Decimal('1e-82'):
        term = -term*x*x
        k += 2
        total += term/k
    return total*2**n


def klein_area(p, q, r):
    """From the hyperbolic cosines of the sides, by the determinant of the three points on the hyperboloid"""
    c = [(1 - dot(x, y))/((1 - dot(x, x))*(1 - dot(y, y))).sqrt() for x, y in ((q, r), (r, p), (p, q))]
    vv = 1 - c[0]**2 - c[1]**2 - c[2]**2 + 2*c[0]*c[1]*c[2]
    return 2*arctan(max(vv, Decimal(0)).sqrt()/(1 + sum(c)))


def klein_facet(name, vertices):
    """One facet with the method klein_area"""
    with localcontext() as ctx:
        ctx.prec = 80
        at = [tuple(map(Decimal, map(float, v))) for v in vertices]

        def energy(v):
            return klein_area(*v)
        exact = {'E': float(energy(at))}
    return Model(f'klein-area-{name}', Geometry(vertices, [(1, 2, 3)]), 'quantity area_e energy method klein_area global', 16, fix=728,
                 head='', shift=None, axis=None, energy=energy, exact=exact,
                 skip=[t for t in ALL if t not in ('value', 'derivatives')])


MODELS += [klein_facet(f'{place}-{s}', [o, (o[0] + s*(1 - dot(o, o)), o[1]), (o[0], o[1] + s*(1 - dot(o, o)))])
           for place, o in (('centre', (0.0, 0.0)), ('inside', (0.3, -0.2)), ('outer', (0.6*0.999, 0.8*0.999)))
           for s in (0.3, 1e-3, 1e-4, 1e-5)]
MODELS += [klein_facet(name, v) for name, v in (
    ('large', [(0.9, 0.1), (-0.5, 0.8), (-0.4, -0.9)]), ('ball', KLEIN_BALL), ('ball-small', [(0.3, 0.2, 0.1), (0.3001, 0.2, 0.1), (0.3, 0.2001, 0.10005)]),
    ('four', [(0.1, 0.2, 0.3, -0.2), (0.6, -0.3, -0.1, 0.1), (-0.5, -0.4, 0.6, 0.3)]))]

# A metric that depends on the position: the methods for edges and facets, in every model.
METRIC = 'metric\n1+x^2 0.2*x*y 0\n0.2*x*y 1+y^2/2 0.1*z\n0 0.1*z 1.5+0.3*x\n'


def metric(method, shape, fix, mode, **more):
    m = integral(method, shape, '', f'metric-{shape}', fix, mode, 1, reverse=1, **more)
    m.head, m.group = METRIC + m.head, 16
    return m


MODELS += [metric(*case, mode) for mode in MODES for case in (
    ('metric_edge_length', 'path', 578), ('metric_edge_length', 'faces', 579), ('metric_facet_area', 'faces', 566))]

# A model that sets much of the state, loaded before a dump of another model.
# Group 19: string curvature. Every method of a vertex gets the same list of neighbors. The last model has four edges at one vertex.
MARK = 'define edge attribute sqcurve_string_mark integer\ndefine edge attribute sq_torsion_mark integer\n'
CHAINS = {'path': (TET_V, [(1, 2), (2, 3), (3, 4)]), 'path-back': (TET_V, [(4, 3), (3, 2), (2, 1)]), 'path-mixed': (TET_V, [(2, 3), (4, 3), (1, 2)]),
          'loop': (TET_V, [(3, 4), (1, 2), (4, 1), (2, 3)]), 'cross': ([*TET_V, (-0.8, 0.1, 0.5)], [(1, 2), (3, 1), (1, 4), (1, 5)])}


def chain(name, shape, decl, fix, marks='1111', dim=3, tags='', **more):
    points, edges = CHAINS[shape]
    return Model(f'string-{name}-{shape}', Geometry([p[:dim] for p in points], edges=edges, edge_text=[f'tension 0 sqcurve_string_mark {m} sq_torsion_mark {m}{tags}' for m in marks[:len(edges)]]),
                 decl, 19, fix=fix, head='string\n' + MARK, **more)


BOTH_MARKS = 'quantity aq energy method sqcurve_string global\nquantity mq energy method sqcurve_string_marked global'
MODELS += [m for shape in CHAINS for m in (
    chain('pair', shape, 'quantity aq energy method sqcurve_string global\nquantity tq energy method sqcurve3_string global', 590, power=-1),
    chain('power', shape, 'quantity aq energy method sqcurve_string global parameter_1 1.5', 590, power=-0.5, skip=('hessian',)),
    chain('marks', shape, 'quantity aq energy method sqcurve_string global\nquantity tq energy method sqcurve3_string global\n'
          'quantity mq energy method sqcurve_string_marked global parameter_2 1\nquantity nq energy method sqcurve_string_marked global parameter_2 2',
          592, marks='1221' if shape == 'cross' else '3333', power=-1),
    chain('function', shape, 'method_instance ai method sqcurve_string global\nmethod_instance mi method sqcurve_string_marked global parameter_2 1\n'
          'quantity fq energy function ai.value*mi.value + sin(mi.value)', 592, marks='1221' if shape == 'cross' else '1111', skip=('modulus',)))]  # a modulus does not act as a factor here
MODELS += [chain('plane', shape, 'quantity sq energy method sqcurve2_string global\nquantity aq energy method sqcurve_string global', 590, dim=2,
                 skip=('hessian',), power=-1, axis=None) for shape in ('path', 'path-back', 'path-mixed', 'loop')]

# An edge with its two neighbors. The loop is closed, so that every edge has both.
MODELS += [chain(name, 'loop', decl, fix, marks='3333', skip=('hessian', *skip), **more) for name, decl, fix, skip, more in (
    ('torsion', 'quantity tq energy method sq_torsion global', 601, (), {'power': -1}),
    ('torsion-mask', 'quantity tq energy method sq_torsion global parameter_2 1\nquantity uq energy method sq_torsion global parameter_2 2', 605, (), {'power': -1}),
    ('third', 'quantity dq energy method ddd_gamma_sq global', 598, (), {'power': -3}),
    ('chains', 'quantity tq energy method sq_torsion global\nquantity dq energy method ddd_gamma_sq global\nquantity aq energy method sqcurve_string global', 598, (), {}),
    ('chains-function', 'method_instance ti method sq_torsion global\nmethod_instance di method ddd_gamma_sq global\nquantity fq energy function ti.value*di.value + sin(ti.value)', 598, ('modulus',), {}))]


OTHER = ('space_dimension 3\ngravity_constant 5\nparameter knot_power = 3\n'
         'method_instance part method facet_area global modulus 4\nquantity len energy modulus 9 method part\n'
         + HEAVY.text())


class Wrong(Exception):
    """A number that does not agree."""


class Broken(Exception):
    """No number at all: the model did not load or a command failed."""



# Group 17: crystalline integrands
def wulff(shape, name, geometry, named, tension=1, **rest):
    """named: the faces give a part of the energy, and the method, which takes their tension 1/2, the rest"""
    def energy(v):
        total = Decimal(0)
        for f in geometry.faces:
            a, b, c = (v[i - 1] for i in f)
            n = cross(sub(b, a), sub(c, a))
            flat, size = (n[0]*n[0] + n[1]*n[1]).sqrt(), dot(n, n).sqrt()
            if shape == 'hemisphere':
                total += size if n[2] > 0 else flat
            else:
                total += size - abs(n[2])/2 if flat*flat < 3*n[2]*n[2] else flat*Decimal('0.75').sqrt()
        return total*Decimal(tension)/2
    g = Geometry(geometry.vertices, geometry.faces, face_text=f'tension {0.5 if named else tension}')
    decl = f'quantity wq energy modulus {2*tension - 1} method wulff_energy global' if named else ''
    with localcontext() as c:
        c.prec = 60
        exact = float(energy([tuple(map(Decimal, v)) for v in geometry.vertices]))
    return Model(f'wulff-{shape}-{name}-{"named" if named else "classic"}-{tension}', g, decl, 17, head=f'wulff "{shape}"\n', axis=(0, 0, 1),
                 reverse=1 if shape == 'lens' else None, power=2, energy=energy, exact={'E': exact},
                 skip=('hessian', *(() if named else ('modulus',))), **rest)


# Facets with normals up, down, near the plane, and more than 60 degrees from the axis on both sides
WULFF_FACETS = Geometry([(0, 0, 0), (1, 0.1, 0.2), (0.2, 1, -0.1), (2, 0, 0), (2.2, 1, 0.3), (3, 0.1, -0.2), (0, 3, 0), (1, 3.2, 0.1), (0.1, 3.1, 1.2),
                         (4, 0, 0), (4.1, 0.2, 1), (4.3, 1.1, 0.2)], [(1, 2, 3), (4, 5, 6), (7, 8, 9), (10, 11, 12)])
MODELS += [wulff(shape, name, g, named, tension, fix=fix) for shape, fix in (('lens', 569), ('hemisphere', None)) for named in (True, False)
           for name, g in (('tet', TET), ('facets', WULFF_FACETS)) for tension in (1, 3)]
MODELS += [Model(f'wulff-{start}-{len(decl)}', TET if decl else Geometry(TET_V, TET_F, face_text=''), decl, 17, fix=574, head='wulff "lens"\n', start=(start,), error='2859')
           for start in ('quadratic', 'lagrange 1', 'lagrange 2') for decl in ('', 'quantity wq info_only method wulff_energy global')]


class Runner:
    def __init__(self, exe, model, folder):
        self.exe, self.model, self.folder = exe, model, folder
        self.names = list(model.declared())
        self.base = self.write('m.fe', model.file())

    def write(self, name, text):
        (self.folder/name).write_text(text, encoding='ascii')
        return name

    def run(self, datafile, commands, threads=1, error=None, start=None):
        """Returns [(label, {key: [numbers]})] in the order printed. error: the number of the one error that must come.
        start: commands to use in place of the start commands of the model."""
        env = dict(os.environ, EVOLVER_THREAD_LIMIT='0', EVOLVERPATH=str(Path(__file__).resolve().parents[1]/'doc'))
        try:
            done = subprocess.run([self.exe, *([] if error else ['-x']), f'-p{threads}', datafile], input='\n'.join([*(self.model.start if start is None else start), *commands, 'q', 'q', '']),
                                  text=True, cwd=self.folder, env=env, capture_output=True, timeout=60, errors='replace')
        except subprocess.TimeoutExpired:
            raise Broken(f'{datafile}: more than 60 s') from None
        text = done.stdout + done.stderr
        errors = [m[0].strip() for m in re.finditer(r'^.*(ERROR|Cannot open).*$', text, re.M)]
        if error and len(errors) == 1 and f'ERROR {error}' in errors[0]:
            errors = []
        elif error and not errors:
            raise Broken(f'{datafile}: no ERROR {error}')
        if errors or done.returncode:
            raise Broken(f'{datafile}: ' + (errors[0] if errors else f'exit code {done.returncode}'))
        blocks = [('', {})]
        for label, key, numbers in re.findall(r'@(?:@ (\S+)|(\S+) ([^\n]*))', text):
            if label:
                blocks.append((label, {}))
            else:
                blocks[-1][1][key] = [float(x.strip('()')) for x in numbers.split()]
        return blocks

    # commands
    def energy(self, label):
        return [f'printf "@@ {label}\\n"', 'recalc', 'printf "@E %.17g\\n", total_energy'] + [
            f'printf "@{n} %.17g\\n", {n}.value' for n in self.names]

    def forces(self):
        n = self.model.dim
        return ['m 0; g', f'foreach vertex vv do printf "@F%d{" %.17g"*n}\\n", id, '
                + ', '.join(f'__force[{k + 1}]' for k in range(n))]

    # With function_quantity_sparse on, part of the Hessian of a function is kept outside the matrix that is written.
    HESSIAN = ['function_quantity_sparse off', 'hessian_normal off', 'hessian_menu', '1', '8', 'h.txt', '2', 'D', 'd', 'q']

    def state(self, datafile, before=(), label='s', threads=1):
        """Values and forces of a datafile, as one dictionary."""
        blocks = self.run(datafile, [*before, *self.energy(label), *self.forces()], threads)
        got = dict(blocks)[label] if label in dict(blocks) else {}
        if 'E' not in got or any(n not in got for n in self.names) or not any(k.startswith('F') for k in got):
            raise Broken(f'{datafile}: numbers are missing')
        return got

    def hessian(self, datafile, threads=1):
        """(matrix as {(vertex, k, vertex, k): x}, right hand side as {(vertex, k): x}, text of both files)"""
        for f in ('h.txt', 'd_rhs.dat'):
            (self.folder/f).unlink(missing_ok=True)
        self.run(datafile, self.HESSIAN, threads)
        try:
            text = (self.folder/'h.txt').read_text(encoding='ascii')
            rhs_text = (self.folder/'d_rhs.dat').read_text(encoding='ascii')
        except OSError:
            raise Broken('no Hessian was written') from None
        lines = [line.split() for line in text.splitlines()]
        rows, count = int(lines[1][0]), int(lines[2][0])
        where = []
        for line in lines[6:6 + rows]:
            n = self.model.dim
            x, direction = [float(c) for c in line[1:n + 1]], [float(c) for c in line[n + 1:2*n + 1]]
            v = min(range(len(self.model.geometry.vertices)),
                    key=lambda i: math.dist(x, self.model.geometry.vertices[i]))
            k = max(range(n), key=lambda i: abs(direction[i]))
            if math.dist(x, self.model.geometry.vertices[v]) > 1e-9 or direction[k] != 1:
                raise Broken(f'unknown Hessian row {line}')
            where.append((v, k))
        matrix = {}
        for i, j, value in lines[6 + rows:6 + rows + count]:
            a, b = where[int(i)], where[int(j)]
            matrix[a + b] = matrix[b + a] = float(value)
        rhs = [float(x) for x in rhs_text.split()]
        if len(rhs) != rows:
            raise Broken('right hand side has a wrong length')
        return matrix, dict(zip(where, rhs)), text + rhs_text


def same(what, got, want, scale=None):
    scale = max(abs(want), 1.0) if scale is None else scale
    if not abs(got - want) <= TOL_SAME*scale:
        raise Wrong(f'{what}: {got!r}, expected {want!r}')


def same_state(what, got, want):
    scale = max([1.0] + [abs(x) for k, v in want.items() if k.startswith('F') for x in v])
    for key, numbers in want.items():
        for i, x in enumerate(numbers):
            same(f'{what} {key}[{i}]', got[key][i], x, scale if key.startswith('F') else None)


def differences(what, pairs):
    """pairs: (name, derivative given, difference at STEPS[0], at STEPS[1])"""
    scale = max([1.0] + [abs(p[1]) for p in pairs])
    e1 = max(abs(d1 - x) for _, x, d1, _ in pairs)
    e2 = max(abs(d2 - x) for _, x, _, d2 in pairs)
    worst = max(pairs, key=lambda p: abs((4*p[3] - p[2])/3 - p[1]))
    name, x, d1, d2 = worst
    if not abs((4*d2 - d1)/3 - x) <= TOL_DIFF*scale:
        raise Wrong(f'{what} {name}: {x:.10g}, differences give {(4*d2 - d1)/3:.10g}; '
                    f'e1 {e1:.2e} e2 {e2:.2e} ratio {e1/e2 if e2 else math.inf:.2f}')


def moved(r):
    """Energy and forces with each coordinate moved by +-h: {(vertex, k, h, sign): (E, {(vertex, k): F})}"""
    keys, commands = [], []
    for v, x in enumerate(r.model.geometry.vertices):
        for k in range(r.model.dim):
            for h in STEPS:
                for sign in (1, -1):
                    keys.append((v, k, h, sign))
                    at = f'vertex[{v + 1}].x[{k + 1}]'
                    commands += [f'{at} := {x[k] + sign*h!r}', *r.energy('p'), *r.forces()]
            commands.append(f'{at} := {x[k]!r}')
    blocks = [b for label, b in r.run(r.base, commands) if label == 'p']
    if len(blocks) != len(keys):
        raise Broken('numbers are missing')
    n = len(r.model.geometry.vertices)
    try:
        return {key: (b['E'][0], {(v, k): b[f'F{v + 1}'][k] for v in range(n) for k in range(r.model.dim)})
                for key, b in zip(keys, blocks)}
    except KeyError as missing:
        raise Broken(f'no {missing} printed') from None


def test_value(r):
    commands = [*r.energy('value'), *r.forces(), *r.energy('force')]
    show = ['printf "@E %.17g\\n", total_energy'] + [f'printf "@{n} %.17g\\n", {n}.value' for n in r.names]
    if 'hessian' in r.model.tests or r.model.fixed:  # eigenprobe ends with a Hessian pass, so this shows the values of that pass
        commands += [*([] if r.model.fixed else r.HESSIAN), *r.energy('hessian'), 'eigenprobe 1', 'printf "@@ eigenprobe\\n"', *show]
    commands += [*r.forces(), 'printf "@@ print\\n"', *show]
    blocks = dict(r.run(r.base, commands))
    first = blocks.get('value', {})
    missing = [n for n in ['E', *r.names] if n not in first]
    if missing:
        raise Broken(f'no value of {missing}')
    for label, got in blocks.items():
        for name, x in first.items():
            if label and name in got and not name.startswith('F'):
                same(f'{name} after the {label} pass', got[name][0], x[0])
    for name, x in r.model.exact.items():
        same(f'{name} against the exact value', first[name][0], x)


def test_refused(r):
    r.run(r.base, [], error=r.model.error)


def test_force(r):
    base = r.state(r.base)
    at = moved(r)
    pairs = []
    for v in range(len(r.model.geometry.vertices)):
        for k in range(r.model.dim):
            d = [(at[v, k, h, 1][0] - at[v, k, h, -1][0])/(2*h) for h in STEPS]
            pairs.append((f'on vertex {v + 1} {"xyzwuv"[k]}', base[f'F{v + 1}'][k], -d[0], -d[1]))
    differences('force', pairs)


def test_hessian(r):
    base = r.state(r.base)
    matrix, rhs, _ = r.hessian(r.base)
    at = moved(r)
    pairs = []
    for col in rhs:
        for row in rhs:
            d = [(at[(*col, h, -1)][1][row] - at[(*col, h, 1)][1][row])/(2*h) for h in STEPS]
            pairs.append((f'({row[0] + 1}{"xyzwuv"[row[1]]}, {col[0] + 1}{"xyzwuv"[col[1]]})', matrix.get(row + col, 0.0), *d))
    differences('matrix', pairs)
    scale = max([1.0] + [abs(x) for x in rhs.values()])
    for (v, k), x in rhs.items():
        same(f'right hand side of vertex {v + 1} {"xyzwuv"[k]} against __force', x, base[f'F{v + 1}'][k], scale*10)


def test_modulus(r):
    names = r.model.declared()
    if not names:
        raise Broken('no quantity to test')
    commands = [*r.energy('base')]
    for n, (modulus, *_) in names.items():
        commands += [f'{n}.modulus := {2*modulus!r}', *r.energy(f'2:{n}')]
        commands += [f'{n}.modulus := 0', *r.energy(f'0:{n}'), f'{n}.modulus := {modulus!r}']
    blocks = dict(r.run(r.base, commands))
    base = blocks.get('base', {})
    for n, (_, kind, _, energy) in names.items():
        if kind == 'quantity':
            part = base[n][0] if energy else 0.0
        else:
            part = base[n][0]*sum(m*used.count(n) for m, k, used, e in names.values() if k == 'quantity' and e)
        for factor, label in ((2, 'twice'), (0, 'zero')):
            got = blocks.get(f'{factor}:{n}')
            if not got:
                raise Broken(f'numbers are missing with {label} modulus of {n}')
            same(f'{label} modulus of {n}, its value', got[n][0], factor*base[n][0])
            same(f'{label} modulus of {n}, energy', got['E'][0], base['E'][0] + (factor - 1)*part)


def test_convert(r):
    want = r.state(r.base)
    same_state('after convert_to_quantities', r.state(r.base, before=['convert_to_quantities']), want)
    if r.model.alt:
        got = r.run(r.write('alt.fe', r.model.file(decl=r.model.alt)), [*r.energy('s'), *r.forces()])
        got = dict(got).get('s', {})
        keys = {k for k in want if k == 'E' or k.startswith('F') or k in got}
        if 'E' not in got or not keys <= got.keys():
            raise Broken('numbers are missing from the other declaration')
        same_state('other declaration', got, {k: v for k, v in want.items() if k in keys})


def test_symmetry(r):
    m = r.model
    want = r.state(r.base)['E'][0]
    cases = []
    if m.shift:
        cases.append(('translation', m.geometry.moved(lambda v: tuple(a + b for a, b in zip(v, m.shift))), 1))
    if m.axis:
        cases.append(('rotation', m.geometry.moved(turn(m.axis)), 1))
    if m.reverse is not None:
        cases.append(('reversal', m.geometry.reversed(), m.reverse))
    if m.power is not None:
        cases.append(('dilation', m.geometry.moved(lambda v: tuple(DILATE*a for a in v)), DILATE**m.power))
    for name, geometry, factor in cases:
        got = r.state(r.write(f'{name}.fe', m.file(geometry)))['E'][0]
        same(f'energy after {name}', got, factor*want)


def test_reload(r):
    dumped = dict(r.run(r.base, [*r.energy('s'), 'dump "x.dmp"']))
    want = dumped.get('s', {})
    if 'E' not in want:
        raise Broken('numbers are missing')
    r.write('other.fe', OTHER)
    for what, datafile, before in (('in a new process', 'x.dmp', []), ('after another model', 'other.fe', ['load "x.dmp"'])):
        got = dict(r.run(datafile, [*before, *r.energy('s')], start=())).get('s', {})
        if not want.keys() <= got.keys():
            raise Broken(f'numbers are missing {what}')
        same_state(f'reload {what}', got, want)


def test_threads(r):
    results = []
    for p in (1, 2, 8):
        state = r.state(r.base, threads=p)
        results.append((state, r.hessian(r.base, threads=p)[2] if 'hessian' in r.model.tests else ''))
        if results[-1] != results[0]:
            key = next((k for k in state if state[k] != results[0][0].get(k)), 'the Hessian')
            raise Wrong(f'-p{p} differs from -p1 in {key}')


def test_passes(r):
    """The step stops with ERROR 3005 between its force pass and the next value pass, so the values are of the force pass."""
    dud = 'quantity dud_q fixed = -1 method vertex_scalar_integral global\nscalar_integrand: 1\n'
    blocks = dict(r.run(r.write('passes.fe', r.model.file(decl=dud + r.model.decl)),
                        [*r.energy('s'), 'm 0', 'g', 'printf "@@ g\\n"'] +
                        [f'printf "@{n} %.17g\\n", {n}.value' for n in r.names], error='3005'))
    for name in r.names:
        same(f'{name} after the force pass alone', blocks['g'][name][0], blocks['s'][name][0])


def test_multiplier(r):
    want = r.hessian(r.base)[0]
    for p in (0, 1, -0.6):
        decl = re.sub(r'(?m)^(quantity\s+\w+) energy\b', rf'\1 fixed = 1 lagrange_multiplier {p}', r.model.decl)
        got = r.hessian(r.write('fixed.fe', r.model.file(decl=decl)))[0]
        scale = max([1.0] + [abs(x) for x in want.values()])
        for key in sorted(want.keys() | got.keys()):
            same(f'matrix entry {key} at multiplier {p}', got.get(key, 0.0), -p*want.get(key, 0.0), scale)


def test_derivatives(r):
    """The step is far below the length of the shortest edges, 1e-14."""
    with localcontext() as c:
        c.prec = 80
        h = Decimal('1e-26')
        start = [tuple(map(Decimal, v)) for v in r.model.geometry.vertices]
        keys = [(v, k) for v in range(len(start)) for k in range(r.model.dim)]
        seen = {}

        def energy(*moves):
            """moves: ((vertex, k), number of steps); a move by the same coordinate adds up"""
            total = {}
            for key, n in moves:
                total[key] = total.get(key, 0) + n
            total = tuple(sorted((k, n) for k, n in total.items() if n))
            if total not in seen:
                at = [list(v) for v in start]
                for (v, k), n in total:
                    at[v][k] += n*h
                seen[total] = r.model.energy([tuple(v) for v in at])
            return seen[total]
        force = {a: float((energy((a, -1)) - energy((a, 1)))/(2*h)) for a in keys}
        matrix = {a + b: float((energy((a, 1), (b, 1)) - energy((a, 1), (b, -1)) - energy((a, -1), (b, 1)) + energy((a, -1), (b, -1)))/(4*h*h))
                  for i, a in enumerate(keys) for b in keys[i:]}
    base = r.state(r.base)
    scale = max([1.0] + [abs(x) for x in force.values()])
    for (v, k), x in force.items():
        same(f'force on vertex {v + 1} {"xyzwuv"[k]} against the exact one', base[f'F{v + 1}'][k], x, scale)
    if 'hessian' not in r.model.tests:
        return
    got = r.hessian(r.base)[0]
    scale = max([1.0] + [abs(x) for x in matrix.values()])
    for (v, k, w, l), x in matrix.items():
        same(f'matrix entry ({v + 1}{"xyzwuv"[k]}, {w + 1}{"xyzwuv"[l]}) against the exact one', got.get((v, k, w, l), 0.0), x, scale)


def test_newton(r):
    """Each step of hessian must square the force that is left, up to a factor."""
    show = ['m 0; g', 'printf "@@ n\\n@left %.17g\\n", max(vertices where not fixed, sqrt(__force[1]^2 + __force[2]^2 + __force[3]^2))']
    left = [b['left'][0] for label, b in r.run(r.base, [*r.model.newton, *show, *['hessian', *show]*9]) if label == 'n']
    text = ' '.join(f'{x:.1e}' for x in left)
    if len(left) != 10:
        raise Broken('forces are missing')
    if not left[-1] <= 1e-11*max(1.0, left[0]):
        raise Wrong(f'the forces after each hessian do not vanish: {text}')
    for a, b in zip(left, left[1:]):
        if a < 0.1 and not b <= 100*a*a + 1e-13*max(1.0, left[0]):
            raise Wrong(f'the forces after each hessian do not fall quadratically: {text}')


def test_reorder(r):
    """The C command makes an axial point the first vertex of its facets. After it the order is v2 v3 v1 or v3 v1 v2."""
    first = [f[0] for f in r.model.geometry.faces]
    turns = [[f'set vertex[{f[k]}] axial_point' for f in r.model.geometry.faces] + ['C', 'unset vertices axial_point'] for k in (1, 2)] if len(set(first)) == 1 == len(first) else []
    changes = [['reverse_orientation facets'], ['reverse_orientation facets']*2, *turns, *[[*x, 'reverse_orientation facets'] for x in turns]]
    want = r.state(r.base)
    for x in changes:
        same_state(' '.join(x), r.state(r.base, before=x), want)
    r.run(r.base, [*changes[-1], 'dump "turned.dmp"'])
    same_state('reload of the last one', r.state('turned.dmp'), want)


def check(exe, model, work):
    """{test: None or the exception}"""
    folder = work/model.name
    folder.mkdir()
    r = Runner(exe, model, folder)
    out = {}
    for test in model.tests:
        try:
            globals()[f'test_{test}'](r)
            out[test] = None
        except (Wrong, Broken) as failure:
            out[test] = failure
    return out


def check_number(exe, index, work):
    """For a worker process, which has its own MODELS"""
    return check(exe, MODELS[index], Path(work))


def number(text):
    return int(re.fullmatch(r'(?i)(FIX-)?(\d+)', text)[2])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('evolver')
    parser.add_argument('--only', nargs='+', type=number, help='group (below 100) or FIX numbers')
    parser.add_argument('--expect-fail', nargs='+', type=number, metavar='FIX')
    options = parser.parse_args()
    exe = str(Path(options.evolver).resolve(strict=True))
    wanted = options.expect_fail or options.only
    if wanted:
        models = [m for m in MODELS if m.fix in wanted or (not options.expect_fail and m.group in wanted)]
        unknown = [n for n in wanted if not any(n in (m.group, m.fix) for m in models)]
        if unknown:
            parser.error(f'no model for {unknown}')
    else:
        models = [m for m in MODELS if not m.fails]
    with tempfile.TemporaryDirectory(prefix='evmethod') as work, ProcessPoolExecutor(8) as pool:
        # processes, since the exact elastic energies are computed in Python
        places = {id(m): i for i, m in enumerate(MODELS)}
        results = [f.result() for f in [pool.submit(check_number, exe, places[id(m)], work) for m in models]]
    bad = 0
    for model, result in zip(models, results):
        failed = {t: e for t, e in result.items() if e}
        title = f'{model.name} (group {model.group}{f", FIX-{model.fix}" if model.fix else ""})'
        if options.expect_fail:
            good = isinstance(result.get(model.fails), Wrong)
            title += f': {"fails" if good else "DOES NOT FAIL"} in {model.fails} as expected'
        else:
            good = not failed
        bad += not good
        print('  ' if good else 'X ', title, '' if failed else 'passes ' + ' '.join(result))
        for test, failure in failed.items():
            print(f'      {test}: {"" if isinstance(failure, Wrong) else "no result: "}{failure}')
    print(f'{len(models)} models, {bad} {"do not fail as expected" if options.expect_fail else "fail"}')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
