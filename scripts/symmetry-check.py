"""Check the symmetry groups of src/registry.c: composing, inverting and applying wraps.

py -3 scripts/symmetry-check.py <evolver> [--only TEXT]

  words      random a, b, c of every group: the composed wrap moves a point as c, b and a in turn do, and the edge gets the same
             wrap; (ab)c and a(bc) have the same code; a wrap and its inverse give 0 in both orders and bring the point back;
             one wrap moves a point as the manual says (dodecahedron: has no formula in the manual, so not tested)
  range      products of genus2 that have no code give WARNING 1305 and 0, those of dodecahedron WARNING 5912 and 0
  closure    wraps around a facet: a generator and its inverse close it, other wraps give WARNING 2000
  order      rotation_order must be a whole number from 1 on, in the datafile and when it is changed; other groups may use the name
  isolated   wrap_vertex moves a vertex without edges; with edges it also changes their wraps
  sequence   groups loaded one after another in one process
  forces     edges and facets across wraps of every group, in linear, quadratic and Lagrange models, as named quantities, a function of them
             and facets together with edges: forces against differences of the energy, the Hessian against differences of the forces
Exit code 0: all pass. A few seconds.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import itertools
import math
import os
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile


class Failure(Exception):
    pass


class Engine:
    def __init__(self, exe, folder):
        self.exe, self.folder, self.count = exe, folder, itertools.count()

    def run(self, text, commands, errors=(), warnings=()):
        """Numbers of the lines that start with @. Exactly these error and warning numbers must come (warnings: one entry for each)."""
        f = self.folder/f'm{next(self.count)}.fe'
        f.write_text(text, encoding='ascii')
        done = subprocess.run([self.exe, '-p1', f.name], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=self.folder,
                              env=dict(os.environ), capture_output=True, timeout=15, errors='replace')
        out = done.stdout + done.stderr
        if done.returncode:
            raise Failure(f'exit code {done.returncode}')
        found = sorted(set(re.findall(r'ERROR:? *(\d+)', out)))
        if found != sorted(errors):
            raise Failure(f'errors {found}, not {sorted(errors)}')
        found = sorted(re.findall(r'WARNING:? *(\d+)', out))
        if found != sorted(warnings):
            raise Failure(f'{len(found)} warnings {sorted(set(found))}, not {len(warnings)} {sorted(set(warnings))}')
        return [[float(x) for x in re.sub(r'(?i)-?nan\(\w+\)|-?1\.#\w+', 'nan', line).split()] for line in re.findall(r'@([^\n]*)', out)]


def near(what, got, want, tol):
    if len(got) != len(want) or not all(abs(g - w) <= tol*max(1, abs(w)) for g, w in zip(got, want)):   # also false for NaN
        raise Failure(f'{what}: {got}, not {want}')


def equal(what, got, want):
    if got != want:
        raise Failure(f'{what}: {got}, not {want}')


# The groups as the manual describes them: head of the datafile, random code, image of a point

def field(code, i):
    n = code >> 6*i & 31
    return n - 32 if n > 15 else n


def fields(*numbers):
    return sum((n & 31) << 6*i for i, n in enumerate(numbers))


def turn(p, angle):
    c, s = math.cos(angle), math.sin(angle)
    return [c*p[0] - s*p[1], s*p[0] + c*p[1], *p[2:]]


def cube(code, p):
    p = [-x if code >> i & 1 else x for i, x in enumerate(p)]
    for _ in range(code >> 3 & 3):
        p = [p[2], p[0], p[1]]
    return [p[1], p[0], p[2]] if code & 32 else p


def cube_code(r):
    return r.randrange(8) + 8*r.randrange(3) + 32*r.randrange(2)


class Group:
    dim, tol, size = 3, 1e-9, 2.0

    def __init__(self, name, head, code, image, **more):
        self.name, self.head, self.code, self.image = name, head, code, image
        self.__dict__.update(more)

    def text(self):
        return f'string\nspace_dimension {self.dim}\nsymmetry_group "{self.name}"\n{self.head}'

    def point(self, r):
        return [r.uniform(-1, 1)*self.size/math.sqrt(self.dim) for _ in range(self.dim)]

    def triples(self, r, count):
        return [(self.code(r), self.code(r), self.code(r)) for _ in range(count)]


def torus(dim):
    r = random.Random(dim)
    periods = [[(i == j)*2 + r.randrange(-3, 4)/8 for j in range(dim)] for i in range(dim)]
    return Group('torus', 'periods\n' + ''.join(' '.join(map(str, p)) + '\n' for p in periods), lambda r: fields(*(r.randint(-5, 5) for _ in range(dim))),
                 lambda w, p: [x + sum(field(w, i)*periods[i][j] for i in range(dim)) for j, x in enumerate(p)], dim=dim)


def rotation(name, order, power):
    def image(w, p):
        p = turn(p, -2*math.pi*power/order*w)
        return [p[0], p[1], -p[2] if name == 'flip_rotate' and w % 2 else p[2]]
    return Group(name, f'parameter rotation_order = {order}\nparameter generator_power = {power}\n', lambda r: r.randint(-3*order, 3*order), image)


def screw(head, height, angle):
    def image(w, p):
        x, y, z = turn(p, math.radians(angle)*w)
        return [x, y, z + height*w]
    return Group('screw_symmetry', head, lambda r: r.randint(-40, 40), image)


def quarter(period):
    def image(w, p):
        x, y, z = p[0] + field(w, 0), p[1] + field(w, 1), p[2] + period*field(w, 2)
        for _ in range(field(w, 2) % 4):
            x, y = -y, x
        return [x, y, z]
    return Group('quarter_turn', f'parameter quarter_turn_period = {period}\n', lambda r: fields(*(r.randint(-5, 5) for _ in range(3))), image)


class Genus2(Group):
    """Codes: a string of neighbors g, g+1, .., h-1 around a vertex is g + 16 h, all numbers modulo 8. Seven of them are the
    inverse of the missing one and have its code, so there are 49 elements."""
    dim, size, tol = 2, 0.6, 1e-7     # the matrices in the source have 12 digits
    codes = [0] + [g + 16*((g + n) % 8) for g in range(8) for n in range(1, 7)]

    def __init__(self):
        super().__init__('genus2', '', None, lambda w, p: self.move(self.matrix(w), p))
        c, s, q = 1 + math.sqrt(2), math.sqrt(2 + 2*math.sqrt(2)), math.sqrt(0.5)
        unit = [[float(i == j) for j in range(3)] for i in range(3)]
        shift, rot = [[c, s, 0], [s, c, 0], [0, 0, 1]], [[1, 0, 0], [0, -q, q], [0, -q, -q]]
        self.near = []
        for g in range(8):
            m = unit
            for step in [rot]*g + [shift]*2 + [rot]*(8 - g):
                m = self.times(step, m)
            self.near.append(m)
        self.elements = {}
        for w in self.codes:
            m = unit
            g, h = w & 7, w >> 4 & 7
            for i in range(g, h + 8*(h < g)):
                m = self.times(m, self.near[i % 8])
            self.elements[w] = m

    def matrix(self, w):
        return self.elements[w]

    @staticmethod
    def times(a, b):
        return [[sum(a[i][k]*b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]

    @staticmethod
    def move(m, p):
        t, x, y = [row[0] + row[1]*p[0] + row[2]*p[1] for row in m]
        return [x/t, y/t]

    def product(self, a, b):
        """Code of the product, None if it has none"""
        m = self.times(self.elements[a], self.elements[b])
        for w, e in self.elements.items():
            if all(abs(x - y) < 1e-6*(1 + abs(y)) for p, q in zip(m, e) for x, y in zip(p, q)):
                return w
        return None

    def triples(self, r, count):
        found = []
        table = {(a, b): self.product(a, b) for a in self.codes for b in self.codes}
        for (a, b), ab in table.items():
            if ab is not None:
                found += [(a, b, c) for c in self.codes if table[ab, c] is not None and table[b, c] is not None]
        return r.sample(found, min(count, len(found)))


class Dodecahedron(Group):
    """Codes: number of generators + 8 (g1 + 32 g2 + ..), the first one acts first; g and g+16 are inverse."""
    size, tol = 0.3, 2e-3    # the matrices in the source have 5 to 6 digits

    def __init__(self):
        super().__init__('dodecahedron', '', lambda r: self.word([r.randrange(32) for _ in range(r.randrange(3))]), None)

    @staticmethod
    def word(generators):
        reduced = []
        for g in generators:
            if reduced and reduced[-1] ^ g == 16:
                reduced.pop()
            else:
                reduced.append(g)
        return len(reduced) + 8*sum(g << 5*i for i, g in enumerate(reduced))

    def triples(self, r, count):
        found = []
        while len(found) < count:
            a, b, c = ([r.randrange(32) for _ in range(r.randrange(6))] for _ in range(3))
            if r.randrange(2):       # join words that cancel in part
                b = [g ^ 16 for g in reversed(a)][:r.randrange(6)] + b[:2]
            words = a, b, c, b + a, c + b, c + b + a
            if all((self.word(w) & 7) <= 5 and self.word(w) >> 28 == 0 and len(w) <= 15 for w in words) and max(self.size_of(w) for w in words) <= 5:
                found.append(tuple(self.word(w) for w in (a, b, c)))
        return found

    def size_of(self, generators):
        reduced = []
        for g in generators:
            if reduced and reduced[-1] ^ g == 16:
                reduced.pop()
            else:
                reduced.append(g)
        return len(reduced)


def groups():
    return [torus(2), torus(3), torus(4), Genus2(), Dodecahedron(),
            Group('xyz', '', lambda r: r.randint(-7, 7), lambda w, p: [p[(i - w) % 3] for i in range(3)]),
            *(rotation('rotate', n, k) for n, k in ((1, 1), (2, 1), (3, 1), (4, 1), (5, 2), (6, 1), (7, 3), (12, 5))),
            Group('rotate', '', lambda r: r.randint(-9, 9), lambda w, p: turn(p, -math.pi/2*w)),
            Group('cubocta', '', cube_code, cube),
            Group('cubelat', '', lambda r: cube_code(r) + 64*fields(*(r.randint(-5, 5) for _ in range(3))),
                  lambda w, p: [x + field(w >> 6, i) for i, x in enumerate(cube(w & 63, p))]),
            *(rotation('flip_rotate', n, k) for n, k in ((2, 1), (4, 1), (6, 1), (6, 5))),
            Group('central_symmetry', '', lambda r: r.randrange(2), lambda w, p: [-x for x in p] if w else p),
            screw('', 4, 0), screw('parameter screw_height = 1\n', 1, 0), screw('parameter screw_height = 0.75\nparameter screw_angle = 50\n', 0.75, 50),
            quarter(1), quarter(0.7)]


def words_model(g, cases):
    """For each case an edge from each of four equal points to a fifth one; commands and expected values"""
    vertices, edges, commands = [], [], []
    for n, (a, b, c, p, q) in enumerate(cases):
        v = 5*n + 1
        vertices += [f'{v + i} ' + ' '.join(map(repr, p if i < 4 else q)) for i in range(5)]
        edges += [f'{4*n + i + 1} {v + i} {v + 4}' for i in range(4)]
        xs = lambda i: [f'vertex[{v + i}].x[{j + 1}]' for j in range(g.dim)]
        out = lambda items: 'printf "@' + ' '.join(['%1.17g']*len(items)) + '\\n",' + ','.join(items)
        commands += [f'wa := {a}; wb := {b}; wc := {c}; ab := wrap_compose(wa,wb); bc := wrap_compose(wb,wc); ia := wrap_inverse(wa)',
                     f'wrap_vertex({v},wc); wrap_vertex({v},wb); wrap_vertex({v},wa)', f'wl := wrap_compose(ab,wc); wrap_vertex({v + 1},wl)',
                     f'wrap_vertex({v + 2},wa)', f'wrap_vertex({v + 3},wa); wrap_vertex({v + 3},ia)',
                     out(['ab', 'wl', 'wrap_compose(wa,bc)', 'wrap_compose(wa,ia)', 'wrap_compose(ia,wa)']),
                     out([f'edge[{4*n + i}].wrap' for i in (1, 2, 4)]), *(out(xs(i)) for i in range(4))]
    return g.text() + 'vertices\n' + '\n'.join(vertices) + '\nedges\n' + ''.join(f'{e} wrap 0\n' for e in edges), commands


def words(e, g, seed):
    r = random.Random(seed)
    cases = [(*t, g.point(r), g.point(r)) for t in g.triples(r, 60)]
    if g.name == 'quarter_turn' and seed == 0:
        cases += [(w, v, 0, g.point(r), g.point(r)) for w, v in ((4096, 31*4096), (31*4096, 4096), (4*4096, 0), (0, 4*4096), (15*4096, 17*4096), (17*4096, 15*4096))]
    if g.name == 'cubocta' and seed == 0:
        cases += [(1, 8, 0, [1, 2, 3], [0, 0, 0]), (8, 1, 0, [1, 2, 3], [0, 0, 0])]
    lines = e.run(*words_model(g, cases))
    compare_words(g, cases, lines)


def compare_words(g, cases, lines):
    equal('number of lines', len(lines), 6*len(cases))
    for n, (a, b, c, p, _) in enumerate(cases):
        codes, wraps, turned, composed, image, back = lines[6*n:6*n + 6]
        at = f'a={a} b={b} c={c}: '
        near(at + 'c, b, a in turn and abc', composed, turned, g.tol)
        equal(at + '(ab)c and a(bc)', codes[1], codes[2])
        equal(at + 'a with its inverse', codes[3:], [0, 0])
        near(at + 'point after a and its inverse', back, p, g.tol)
        equal(at + 'edge wraps', [w % 2**32 for w in wraps], [codes[1] % 2**32]*2 + [0])
        if g.image:
            near(at + 'image under a', image, g.image(a, p), g.tol)
            near(at + 'image under abc', composed, g.image(a, g.image(b, g.image(c, p))), g.tol)


def genus_table(e):
    """All products of two elements of genus2"""
    g = Genus2()
    pairs = [(a, b) for a in g.codes for b in g.codes]
    want = [g.product(a, b) for a, b in pairs]
    lines = e.run(g.text() + 'vertices\n1 0 0\n2 0.1 0\nedges\n1 1 2 wrap 0\n', [f'printf "@%g\\n",wrap_compose({a},{b})' for a, b in pairs],
                  warnings=['1305']*want.count(None))
    for pair, line, w in zip(pairs, lines, want):
        equal(f'product {pair}', line, [w or 0])


def long_words(e):
    """Products of more than five generators"""
    w, full, other = Dodecahedron.word, [1, 2, 3, 4, 5], [6, 7, 8, 9, 10]
    pairs = (full, [6]), (full, other), ([6, 7, 8], other), (full, [5, 20]), (full, [17]), (full, [21, 20, 19, 18, 17]), ([1, 2, 3], [4, 5])
    lines = e.run(Dodecahedron().text() + 'vertices\n1 0 0 0\n2 0.1 0 0\nedges\n1 1 2 wrap 0\n',
                  [f'printf "@%1.17g\\n",wrap_compose({a},{b})' for a, b in ((w(a), w(b)) for a, b in pairs)],
                  warnings=['5912']*4)
    equal('products', lines, [[0]]*4 + [[w([2, 3, 4, 5])], [0], [w([4, 5, 1, 2, 3])]])


def closure(e, name, head, wraps, closed):
    text = (f'symmetry_group "{name}"\n{head}vertices\n1 0 0 0\n2 0.1 0 0\n3 0 0.1 0\nedges\n' +
            ''.join(f'{i + 1} {i + 1} {(i + 1) % 3 + 1} wrap {w}\n' for i, w in enumerate(wraps)) + 'faces\n1 1 2 3\n')
    e.run(text, [], warnings=[] if closed else ['2000'])


EDGE = 'string\nvertices\n1 1 2 3\n2 2 0 0\nedges\n1 1 2 wrap 1\n'
WHERE = 'wrap_vertex(1,1); printf "@%1.17g %1.17g %1.17g\\n",vertex[1].x,vertex[1].y,vertex[1].z'


def order_load(e, name, value, want):
    """want: image of (1,2,3) under wrap 1, or None for a value that must be refused"""
    text = f'symmetry_group "{name}"\nparameter rotation_order = {value}\n' + EDGE
    if want is None:
        e.run(text, [], errors=['5913'])
    else:
        near('image', e.run(text, [WHERE])[0], want, 1e-9)


def order_change(e, name, value):
    """A refused change keeps the order that was used"""
    text = f'symmetry_group "{name}"\nparameter rotation_order = 4\n' + EDGE
    lines = e.run(text, [f'rotation_order := {value}', 'printf "@%g\\n",rotation_order', WHERE, 'rotation_order := 2', WHERE], errors=['5913'])
    equal('order', lines[0], [4])
    near('order 4', lines[1], [2, -1, -3 if name == 'flip_rotate' else 3], 1e-9)
    near('order 2', lines[2], [-2, 1, 3], 1e-9)


def order_other(e, value):
    """The name belongs to the model when another group, or none, is used"""
    for head in ('symmetry_group "central_symmetry"\n', ''):
        text = head + f'parameter rotation_order = {value}\n' + (EDGE if head else EDGE.replace('wrap 1', ''))
        equal('value', e.run(text, ['recalc', 'printf "@%g\\n",rotation_order']), [[float(value)]])


def isolated(e, model):
    quadratic = model == 'quadratic'
    text = ('torus\n' + ('string\n' if model == 'string' else '') + 'periods\n1 0 0\n0 1 0\n0 0 1\nvertices\n1 0.5 0.5 0.5\n2 0.1 0.1 0.1\n3 0.6 0.1 0.1\n'
            '4 0.1 0.7 0.1\nedges\n1 2 3 * * *\n2 3 4 * * *\n3 4 2 * * *\n' + ('' if model == 'string' else 'faces\n1 1 2 3\n'))
    where = ''.join(f'printf "@%1.17g %1.17g %1.17g\\n",vertex[{v}].x,vertex[{v}].y,vertex[{v}].z;' for v in (1, 2))
    lines = e.run(text, [*(['M 2'] if quadratic else []), 'printf "@%1.17g\\n",total_length', 'wrap_vertex(1,1)', 'wrap_vertex(2,64)', where, 'printf "@%g %g %g\\n",edge[1].wrap,edge[2].wrap,edge[3].wrap',
                         'recalc', 'printf "@%1.17g\\n",total_length', *(['wrap_vertex(1,31)', 'r', where] if quadratic else [])])
    near('vertex 1', lines[1], [1.5, 0.5, 0.5], 1e-12)
    near('vertex 2', lines[2], [0.1, 1.1, 0.1], 1e-12)
    equal('wraps', lines[3], [64, 0, 31*64])
    near('length', lines[4], lines[0], 1e-12)


def sequence(e):
    """Every group after every other kind in one process"""
    r = random.Random(5)
    models = [(g, [(*t, g.point(r), g.point(r)) for t in g.triples(r, 3)]) for g in groups()*2]
    r.shuffle(models)
    commands, first = [], None
    for n, (g, cases) in enumerate(models):
        text, more = words_model(g, cases)
        if n:
            (e.folder/f's{n}.fe').write_text(text, encoding='ascii')
            commands.append(f'load "s{n}.fe"')
        else:
            first = text
        commands += more
    lines = e.run(first, commands)
    for g, cases in models:
        compare_words(g, cases, lines[:6*len(cases)])
        del lines[:6*len(cases)]


# Forces and Hessians across wraps. A string is a closed curve of three edges with any wraps, and an edge from vertex 1 to itself. A film is
# a tetrahedron; the edges that leave the side from 2 to 3 have a wrap or its inverse, so that the wraps close around each facet.

KINDS = {   # name: (film, datafile lines, loop edge, whether there is a Hessian)
    'length': (False, '', True, True),
    'integral': (False, 'quantity qq energy method edge_scalar_integral scalar_integrand x^2*y+sin(x+2*y)', True, True),
    'function': (False, 'method_instance mm method edge_length\nquantity qq energy function mm.value^2+sin(mm.value)', True, True),
    'curvature': (False, 'quantity qq energy method sqcurve_string global', False, False),
    'marked': (False, 'define edge attribute sqcurve_string_mark integer\nquantity qq energy method sqcurve_string_marked global', False, False),
    'curvatures': (False, 'define edge attribute sqcurve_string_mark integer\nquantity qq energy method sqcurve_string_marked global\n'
                   'quantity q3 energy method sqcurve3_string global\nquantity q1 energy method sqcurve_string global parameter_1 1.5', False, False),
    'chains': (False, 'define edge attribute sq_torsion_mark integer\nquantity qq energy method sq_torsion global\n'
               'quantity q3 energy method ddd_gamma_sq global modulus 1e-3\nquantity q1 energy method edge_length global', False, False),
    'area': (True, '', False, True),
    'film-integral': (True, 'quantity qq energy method facet_scalar_integral scalar_integrand x^2*y+sin(x+2*y)', False, True),
    'film-function': (True, 'method_instance mm method facet_area\nquantity qq energy function mm.value^2+sin(mm.value)', False, True),
    'both': (True, 'quantity qq energy method edge_length global', False, True),
    'hinge': (True, 'quantity qq energy method dihedral_hooke global', False, False)}


def far(g, p, w, q):
    """Whether p and the image of q are apart (for dodecahedron, without a formula: always, as images leave the cell)"""
    return bool(g.image is None and w) or math.dist(p, g.image(w, q) if w else q) > 0.1*g.size


def fat(a, b, c, limit):
    """Whether a triangle is far from a straight line"""
    u, v = ([y - x for x, y in zip(a, p)] for p in (b, c))
    uu, vv, uv = (sum(x*y for x, y in zip(p, q)) for p, q in ((u, u), (v, v), (u, v)))
    return math.sqrt(max(uu*vv - uv*uv, 0)) > limit*max(uu, vv, uu + vv - 2*uv)


def wrapped_model(e, g, kind, r):
    """The datafile"""
    film, declaration, loop, _ = KINDS[kind]
    code = lambda: r.choice(g.codes[1:]) if g.code is None else g.code(r)
    uses = '' if 'global' in declaration or not declaration else ' tension 0 ' + ('mm' if 'function' in kind else 'qq')
    uses += ' sqcurve_string_mark 1' if kind in ('marked', 'curvatures') else ''
    plain = kind == 'chains' and g.name == 'genus2'     # the code of a product of two of its elements may not exist
    uses += ' sq_torsion_mark 1' if kind == 'chains' else ''
    codes = [w for w in (code() for _ in range(40)) if w]
    back = {}
    if film:
        lines = e.run(g.text() + 'vertices\n1 0 0 0\n2 0.1 0 0\nedges\n1 1 2 wrap 0\n', [f'printf "@%1.17g\\n",wrap_inverse({w})' for w in codes])
        lines = list(zip(codes, lines))
        if g.image:    # long translations make thin facets
            shift = {w: math.dist(g.image(w, p), p) for p in [g.point(r)] for w in codes}
            codes = sorted((w for w in codes if shift[w] > 0.1*g.size), key=shift.get)[:8] or codes
        back = {w: int(line[0]) for w, line in lines}
    for tries in range(10000):
        points = [g.point(r) for _ in range(4 if film else 3)]
        pairs = [(0, 1), (1, 2), (2, 0), (0, 3), (1, 3), (2, 3)] if film else [(0, 1), (1, 2), (2, 0)]
        w = r.choice(codes)
        wraps = [w, 0, back[w], 0, back[w], back[w]] if film else [w, 0, 0] if plain else [w, code(), code()]
        if loop and far(g, points[0], w, points[0]):
            pairs, wraps = pairs + [(0, 0)], wraps + [w]
        corners = [g.image(w, p) if i in (1, 2) else p for i, p in enumerate(points)] if film and g.image else []
        if all(far(g, points[a], x, points[b]) for (a, b), x in zip(pairs, wraps)) and all(fat(*c, 0.4*0.999**tries) for c in itertools.combinations(corners, 3)):
            break
    else:
        raise Failure('no points found')
    text = (g.text().replace('string\n', '') if film else g.text()) + declaration + '\nvertices\n'
    text += ''.join(f'{i + 1} ' + ' '.join(map(repr, p)) + '\n' for i, p in enumerate(points)) + 'edges\n'
    text += ''.join(f'{i + 1} {a + 1} {b + 1} wrap {x}{"" if film else uses}\n' for i, ((a, b), x) in enumerate(zip(pairs, wraps)))
    if film:
        text += 'faces\n' + ''.join(f'{i + 1} {f}{uses}\n' for i, f in enumerate(('1 2 3', '-1 4 -5', '-2 5 -6', '-3 6 -4')))
    return text


def slopes(lines, step):
    """Derivative from values at -2, -1, 1 and 2 steps"""
    return [(a - 8*b + 8*c - d)/(12*step) for a, b, c, d in zip(*lines)]


def agree(what, got, want, tol):
    scale = max([1.0] + [abs(x) for x in want])
    worst = max(range(len(want)), key=lambda i: math.inf if math.isnan(got[i]) else abs(got[i] - want[i]))
    if not abs(got[worst] - want[worst]) <= tol*scale:
        raise Failure(f'{what}, number {worst}: {got[worst]:.10g}, differences give {want[worst]:.10g}')


def forces(e, g, kind, mode, seed):
    r = random.Random(f'{g.name} {g.head} {kind} {mode} {seed}')
    text, start = wrapped_model(e, g, kind, r), [] if mode == 'linear' else ['convert_to_quantities', mode]
    numbers = ' '.join(['%1.17g']*g.dim)
    look = lambda name: f'foreach vertex vv do printf "@{numbers}\\n",' + ','.join(f'{name}[{k + 1}]' for k in range(g.dim))
    energy = 'printf "@%1.17g\\n",total_energy'
    jiggle = [f'vertex[{i}].x[{k + 1}] += {0.02*r.uniform(-1, 1)!r}' for i in range(4, 30) for k in range(g.dim)] if mode != 'linear' else []
    first = e.run(text, [*start, 'printf "@%g\\n",vertex_count'])
    count = int(first[0][0])
    start += [c for c in jiggle if int(re.search(r'\d+', c)[0]) <= count]
    points = e.run(text, [*start, look('x')])
    equal('number of vertices', len(points), count)
    hess, step = KINDS[kind][3], g.size/16000
    tol = 1e-7 if g.image else 1e-6      # the images in dodecahedron make facets of 1:30
    file = f'h{next(e.count)}.txt'
    commands = [*start, 'm 0; g', look('__force')]
    for v, p in enumerate(points):
        for k in range(g.dim):
            at = f'vertex[{v + 1}].x[{k + 1}]'
            for n in (-2, -1, 1, 2):
                commands += [f'{at} := {p[k] + n*step!r}', 'recalc', energy, *(['g', look('__force')] if hess else [])]
            commands.append(f'{at} := {p[k]!r}')
    if hess:
        commands += ['recalc', 'function_quantity_sparse off', 'hessian_normal off', 'hessian_menu', '1', '8', file, 'q']
    lines = e.run(text, commands)
    size, each = count*g.dim, 1 + count*hess
    equal('number of lines', len(lines), count + 4*size*each)
    flat = lambda rows: [x for row in rows for x in row]
    base, rest = flat(lines[:count]), lines[count:]
    found = [[rest[(4*c + n)*each:(4*c + n + 1)*each] for n in range(4)] for c in range(size)]
    agree('force', [-x for x in base], [slopes([at[0] for at in four], step)[0] for four in found], tol)
    if hess:
        want = [[-x for x in slopes([flat(at[1:]) for at in four], step)] for four in found]
        agree('Hessian', flat(read_matrix(e.folder/file, points, g.dim)), flat(want), tol)


def read_matrix(file, points, dim):
    lines = [line.split() for line in file.read_text(encoding='ascii').splitlines()]
    rows, entries, where = int(lines[1][0]), int(lines[2][0]), []
    for line in lines[6:6 + rows]:
        x, direction = ([float(c) for c in line[i:i + dim]] for i in (1, dim + 1))
        v = min(range(len(points)), key=lambda i: math.dist(x, points[i]))
        k = max(range(dim), key=lambda i: direction[i])
        if math.dist(x, points[v]) > 1e-9 or direction[k] != 1:
            raise Failure(f'unknown row {line}')
        where.append(v*dim + k)
    equal('number of rows', sorted(where), list(range(len(points)*dim)))
    matrix = [[0.0]*rows for _ in range(rows)]
    for i, j, value in lines[6 + rows:6 + rows + entries]:
        a, b = where[int(i)], where[int(j)]
        matrix[a][b] = matrix[b][a] = float(value)
    return matrix


def force_cases():
    for g in groups():
        for kind, (film, _, _, _) in KINDS.items():
            if film and g.dim != 3 or kind in ('curvature', 'marked', 'curvatures') and g.dim > 3:
                continue
            modes = ['linear'] + ([] if kind in ('curvature', 'marked', 'curvatures', 'chains', 'hinge') else ['quadratic', 'lagrange 3'])
            for mode in modes:
                for seed in range(3 if mode == 'linear' else 1):
                    yield forces, (g, kind, mode, seed)


def all_cases():
    cases = [(words, (g, seed)) for g in groups() for seed in range(3)]
    cases += [(genus_table, ()), (long_words, ()), (sequence, ())]
    period = 'parameter quarter_turn_period = 1\n'
    for name, head, wraps, closed in (
            ('dodecahedron', '', (1, 129, 0), True), ('dodecahedron', '', (129, 1, 0), True), ('dodecahedron', '', (0, 1, 129), True),
            ('dodecahedron', '', (1, 0, 0), False), ('dodecahedron', '', (1, 1, 0), False), ('dodecahedron', '', (1, 9, 129), False),
            ('quarter_turn', period, (4096, 31*4096, 0), True), ('quarter_turn', period, (31*4096, 4096, 0), True),
            ('quarter_turn', period, (4096, 0, 0), False), ('quarter_turn', period, (2*4096, 2*4096, 0), False),
            ('cubocta', '', (1, 8, 17), True), ('cubocta', '', (1, 8, 20), False),
            ('screw_symmetry', '', (3, -2, -1), True), ('screw_symmetry', '', (3, -2, 0), False),
            ('rotate', '', (1, 2, 1), True), ('rotate', '', (1, 2, 2), False)):
        cases.append((closure, (name, head, wraps, closed)))
    for name in ('rotate', 'flip_rotate'):
        cases += [(order_load, (name, v, None)) for v in ('0', '0.5', '-4', '-1', '4.5', '1e300')]
        cases += [(order_change, (name, v)) for v in ('0', '0.5', '-4', '2.5')]
        z = -3 if name == 'flip_rotate' else 3
        cases += [(order_load, (name, '4', [2, -1, z])), (order_load, (name, '2', [-1, -2, z]))]
    cases += [(order_load, ('rotate', '1', [1, 2, 3])), (order_load, ('rotate', '3*(1/3)', [1, 2, 3]))]
    cases += [(order_other, (v,)) for v in ('0', '0.5', '-4')]
    return cases + [(isolated, (m,)) for m in ('', 'string', 'quadratic')] + list(force_cases())


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('evolver')
    p.add_argument('--only', default='', help='cases whose name or arguments contain this text')
    o = p.parse_args()

    def label(case):
        return case[0].__name__ + ' ' + ' '.join(f'{a.name} {a.head.strip()!r}' if isinstance(a, Group) else repr(a) for a in case[1])
    cases = [c for c in all_cases() if o.only in label(c)]
    with tempfile.TemporaryDirectory(prefix='evsym') as folder:
        e = Engine(str(Path(o.evolver).resolve(strict=True)), Path(folder))

        def one(case):
            try:
                case[0](e, *case[1])
            except (Failure, IndexError, ValueError, subprocess.TimeoutExpired) as failure:
                return f'{type(failure).__name__}: {failure}'
        with ThreadPoolExecutor(8) as pool:
            results = list(zip(cases, pool.map(one, cases)))
    bad = [c for c, failure in results if failure]
    for c, failure in results:
        if failure:
            print('X ', label(c), '\n     ', failure[:300])
    print(f'{len(results)} cases, {len(bad)} fail')
    return 1 if bad or not results else 0


if __name__ == '__main__':
    sys.exit(main())
