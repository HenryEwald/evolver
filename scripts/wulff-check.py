"""Check crystalline integrands (WULFF "lens", WULFF "hemisphere", WULFF with a file).

py -3 scripts/wulff-check.py <evolver>

  cap        refined meshes of spherical caps converge with order 2 to the exact energy, for both normals
  facet      single facets of many directions, tensions and declarations equal the support function of the shape
  collapsed  facets without a direction have energy 0 and finite forces; very small ones have the right energy
  area       total_area is the geometric area, the energy is that of the shape; edge tensions act on the length
  order      a change to another model is refused and leaves the surface as it was
  load       datafiles that join WULFF with another model are refused
  vectors    files of Wulff vectors: blank line, comments, line ends, 100 vectors, names that start with a special name
  sequence   a model loaded after one with more vectors has the energy of its own file
  refused    files with a wrong line, without vectors or with too many, and missing files, give an error
  prompted   the same for a name that the method wulff_energy asks for
Exit code 0: all pass. A few seconds.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import itertools
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

TRIANGLE = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
SPECIAL = ('lens-test.wlf', 'lens2', 'lens.wlf', 'hemisphere.wlf', 'hemispheres', 'hemi.wlf')   # files, not built-in shapes
FORMS = ('classic', 'converted', 'named')


class Failure(Exception):
    pass


def support(shape, n):
    """Largest dot product of n with a point of the shape. lens: unit balls around (0,0,-1/2) and (0,0,1/2), cut together."""
    flat, size = math.hypot(n[0], n[1]), math.hypot(*n)
    if shape == 'hemisphere':
        return size if n[2] > 0 else flat
    return size - abs(n[2])/2 if flat < math.sqrt(3)*abs(n[2]) else flat*math.sqrt(0.75)


def half_normal(a, b, c):
    u, v = [q - p for p, q in zip(a, b)], [q - p for p, q in zip(a, c)]
    return [(u[1]*v[2] - u[2]*v[1])/2, (u[2]*v[0] - u[0]*v[2])/2, (u[0]*v[1] - u[1]*v[0])/2]


def same(what, got, want, tol=1e-12, scale=0.0):
    if not abs(got - want) <= tol*max(abs(want), scale):   # also false for NaN
        raise Failure(f'{what}: {got!r}, not {want!r}')


class Engine:
    def __init__(self, exe, folder):
        self.exe, self.folder, self.count = exe, folder, itertools.count()

    def run(self, text, commands, errors=()):
        """Numbers of the lines that start with @; exactly these error numbers must come."""
        f = self.folder/f'm{next(self.count)}.fe'
        f.write_text(text, encoding='ascii')
        done = subprocess.run([self.exe, '-p1', f.name], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=self.folder,
                              env=dict(os.environ), capture_output=True, timeout=60, errors='replace')
        out = done.stdout + done.stderr
        found = sorted(set(re.findall(r'(?i)ERROR:? *(\d+)', out)))
        if found != sorted(errors) or done.returncode:
            raise Failure(f'errors {found}, not {sorted(errors)}; exit code {done.returncode}')
        return [[float(x) for x in re.sub(r'(?i)-?nan\(\w+\)|-?1\.#\w+', 'nan', line).split()] for line in re.findall(r'@([^\n]*)', out)]


def film(shape, vertices, faces, form='classic', tension=1.0, after='', edge=''):
    """named: half of the energy from the faces, half from the method as a quantity (it takes the facet tension, too)"""
    edges, loops = {}, []
    for f in faces:
        loop = []
        for a, b in zip(f, f[1:] + f[:1]):
            if (b, a) in edges:
                loop.append(-edges[b, a])
            else:
                loop.append(edges.setdefault((a, b), len(edges) + 1))
        loops.append(loop)
    named = 'quantity wq energy method wulff_energy global\n' if form == 'named' else ''
    face = f'tension {tension/2 if named else tension!r}'
    return (f'wulff "{shape}"\n{after}{named}vertices\n' + ''.join(f'{i} {x!r} {y!r} {z!r}\n' for i, (x, y, z) in enumerate(vertices, 1)) +
            'edges\n' + ''.join(f'{i} {a} {b} {edge}\n' for (a, b), i in edges.items()) +
            'faces\n' + ''.join(f'{i} {" ".join(map(str, l))} {face}\n' for i, l in enumerate(loops, 1)))


def start(form):
    return ['convert_to_quantities'] if form == 'converted' else []


SHOW = 'recalc; printf "@ %.17g %.17g %.17g\\n", total_energy, total_area, sum(facet,area)'
FORCE = 'm 0; g; foreach vertex vv do printf "@ %.17g %.17g %.17g\\n", __force[1], __force[2], __force[3]'


def cap_mesh(rings, top, lower, flip):
    """Cap of the unit sphere from the pole to the polar angle top, moved so that the rim is at z = 0, normals outwards"""
    at = [(0.0, 0.0, 1 - math.cos(top))]
    for r in range(1, rings + 1):
        for k in range(6*r):
            t, p = top*r/rings, 2*math.pi*k/(6*r)
            at.append((math.sin(t)*math.cos(p), math.sin(t)*math.sin(p), math.cos(t) - math.cos(top)))

    def number(r, k):
        return 1 if r == 0 else 2 + 3*r*(r - 1) + k % (6*r)
    faces = []
    for r in range(1, rings + 1):
        for s in range(6):
            for k in range(r):
                a, b = s*r + k, s*(r - 1) + k
                faces.append((number(r, a), number(r, a + 1), number(r - 1, b)))
                if k < r - 1:
                    faces.append((number(r - 1, b), number(r, a + 1), number(r - 1, b + 1)))
    if lower:
        at = [(x, y, -z) for x, y, z in at]
    if lower != flip:
        faces = [f[::-1] for f in faces]
    return at, faces


def cap(e, shape, lower, flip, form, want):
    top = math.pi/3 if shape == 'lens' else math.pi/2
    errors, values = [], []
    for rings in (4, 8, 16):
        at, faces = cap_mesh(rings, top, lower, flip)
        got = e.run(film(shape, at, faces, form), [*start(form), SHOW])[0]
        same('energy of the mesh', got[0], sum(support(shape, half_normal(*(at[i - 1] for i in f))) for f in faces))
        values.append(got[0])
        errors.append(got[0] - want)
    for a, b in zip(errors, errors[1:]):
        if not 3.5 < a/b < 4.5:
            raise Failure(f'no convergence of order 2 to {want!r}: errors {errors}')
    first = [(4*b - a)/3 for a, b in zip(values, values[1:])]
    kink = shape == 'hemisphere' and lower != flip   # the integrand has one at the pole
    same('extrapolated energy', (16*first[1] - first[0])/15, want, 1e-4 if kink else 1e-6)


def directions():
    """Facets with normals on both sides of each change of the formula"""
    out = []
    for deg in (0, 20, 59.9, 60.1, 89, 90, 91, 119.9, 120.1, 160, 180):
        t, p = math.radians(deg), 0.3 + deg
        u = (-math.sin(p), math.cos(p), 0.0)
        v = (-math.cos(t)*math.cos(p), -math.cos(t)*math.sin(p), math.sin(t))   # u x v is the normal
        out.append([(0.1, 0.2, 0.3), tuple(0.1*(i + 1) + 1.5*x for i, x in enumerate(u)), tuple(0.1*(i + 1) + 0.7*y + 0.4*x for i, (x, y) in enumerate(zip(u, v)))])
    return out


def facet(e, shape, form, tension, corners):
    n = half_normal(*corners)
    got = e.run(film(shape, corners, [(1, 2, 3)], form, tension), [*start(form), SHOW])[0]
    same('energy', got[0], tension*support(shape, n))
    for x in got[1:]:
        same('area', x, math.hypot(*n))


def ledger(e, form, flip):
    got = e.run(film('lens', TRIANGLE, [(3, 2, 1) if flip else (1, 2, 3)], form), [*start(form), SHOW])[0]
    for what, x, want in zip(('energy', 'total_area', 'area'), got, (0.25, 0.5, 0.5)):
        same(what, x, want)


def collapsed(e, shape, form, corners):
    got = e.run(film(shape, corners, [(1, 2, 3)], form), [*start(form), SHOW, FORCE])
    for x in [*got[0], *(y for line in got[1:] for y in line)]:
        same('energy, area or force', x, 0.0, 1e-15, 1.0)


def small(e, form, flip):
    """The squares of these normals are below the range of numbers."""
    s = 2.0**-300
    got = e.run(film('lens', [tuple(s*x for x in v) for v in TRIANGLE], [(3, 2, 1) if flip else (1, 2, 3)], form), [*start(form), SHOW])[0]
    same('energy', got[0], s*s/4)


def area(e, shape, form, tension):
    at, faces = cap_mesh(3, 1.2, False, False)
    at = [(x + 0.2*z*z, y - 0.3*x*z, z) for x, y, z in at]
    normals = [half_normal(*(at[i - 1] for i in f)) for f in faces]
    want, size = tension*sum(support(shape, n) for n in normals), sum(math.hypot(*n) for n in normals)
    for edge in (0, 2):
        text = film(shape, at, faces, form, tension, edge=f'tension {edge}' if edge else '')
        for got in e.run(text, [*start(form), SHOW, 'm 0; g', SHOW, 'facet[1].tension *= 2; facet[1].tension /= 2', SHOW]):
            same('total_area', got[1], size)
            same('sum of areas', got[2], size)
            if edge:
                lengths = {frozenset(p): math.dist(*(at[i - 1] for i in p)) for f in faces for p in zip(f, f[1:] + f[:1])}
                same('energy with edges', got[0], want + edge*sum(lengths.values()))
            else:
                same('energy', got[0], want)


def order(e, shape, form, change):
    got = e.run(film(shape, TRIANGLE, [(1, 2, 3)], form), [*start(form), SHOW, change, SHOW, 'printf "@ %g\\n", vertex_count', 'r', SHOW], ['2859'])
    want = [[support(shape, (0, 0, 0.5)), 0.5, 0.5]]
    if got != [want[0], want[0], [3], want[0]]:
        raise Failure(f'{got}')


def load(e, text, error):
    f = e.folder/f'l{next(e.count)}.fe'
    f.write_text(text, encoding='ascii')
    done = subprocess.run([e.exe, '-x', f.name], input='q\nq\n', text=True, cwd=e.folder, capture_output=True, timeout=60, errors='replace')
    found = re.findall(r'(?i)ERROR:? *(\d+)', done.stdout + done.stderr)
    if error not in found:
        raise Failure(f'errors {found}, not {error}')


def crystal(e, data, name=None):
    """Write a vector file; the name is new for each case unless given (then in a folder of its own)."""
    number = next(e.count)
    if name:
        (e.folder/f'd{number}').mkdir()
        name = f'd{number}/{name}'
    else:
        name = f'v{number}.wlf'
    (e.folder/name).write_bytes(data)
    return name


def vectors(e, data, want, form, name=None):
    """want: energies of the unit right triangle with normal up and down"""
    shape = crystal(e, data, name)
    for face, energy in zip([(1, 2, 3), (3, 2, 1)], want):
        same('energy', e.run(film(shape, TRIANGLE, [face], form), [*start(form), SHOW])[0][0], energy, scale=1.0)


def sequence(e, form, first, second, want):
    """Load both in one process, then the first again"""
    texts = [film(crystal(e, d) if isinstance(d, bytes) else d, TRIANGLE, [(1, 2, 3)], form) for d in (first, second)]
    names = []
    for text in texts:
        names.append(f's{next(e.count)}.fe')
        (e.folder/names[-1]).write_text(text, encoding='ascii')
    got = e.run(texts[0], [*start(form), SHOW, f'load "{names[1]}"', *start(form), SHOW, f'load "{names[0]}"', *start(form), SHOW])
    for x, energy in zip([line[0] for line in got], (want[0], want[1], want[0]), strict=True):
        same('energy', x, energy)


def refused(e, data, error, line):
    shape = crystal(e, data) if data is not None else line
    f = e.folder/f'r{next(e.count)}.fe'
    f.write_text(film(shape, TRIANGLE, [(1, 2, 3)]), encoding='ascii')
    done = subprocess.run([e.exe, f.name], input='q\nq\n', text=True, cwd=e.folder, capture_output=True, timeout=60, errors='replace')
    out = done.stdout + done.stderr
    if set(re.findall(r'(?i)ERROR:? *(\d+)', out)) != {error, '1325'} or (data is not None and f'line {line}:' not in out):
        raise Failure(f'not only error {error}, line {line}: {out[-400:]!r}')


def dumped(e, form):
    """A name of more than 60 characters is whole in the dump."""
    shape = crystal(e, b'0 0 3\n', 'a-long-name-of-a-wulff-vector-file-to-be-kept-whole-in-the-dump.wlf')
    number = next(e.count)
    got = e.run(film(shape, TRIANGLE, [(1, 2, 3)], form), [*start(form), f'dump "l{number}.dmp"', f'load "l{number}.dmp"', SHOW])
    same('energy', got[0][0], 1.5)
    if shape not in (e.folder/f'l{number}.dmp').read_text():
        raise Failure('the dump has not the whole name')


def prompted(e, data, want, errors, last=' tension 1.0'):
    """The datafile has the method and no WULFF, so the program asks for the name."""
    shape = crystal(e, data) if data is not None else 'lens-missing.wlf'
    text = 'quantity wq info_only method wulff_energy global\n' + film('lens', TRIANGLE, [(1, 2, 3)]).split('\n', 1)[1].replace(' tension 1.0\n', last + '\n')
    got = e.run(text, [shape] if errors else [shape, 'recalc; printf "@ %.17g\\n", wq.value'], errors)
    if not errors:
        same('value', got[0][0], want)


def file_cases():
    up, both = (0.5, -0.5), (0.5, 0.5)
    good = [(b'0 0 1\n', up), (b'0 0 1', up), (b'0 0 1\r\n', up), (b'0 0 1\n\n0 0 7\n', up), (b'0 0 1\r\n\r\n0 0 7\r\n', up),
            (b'0 0 1\n \t \n0 0 7\n', up), (b'0 0 1\n0 0 -1\n', both), (b'0 0 1\r\n0 0 -1', both), (b'\t0  0\t1  \n0 0 -1e0\n', both),
            (b'// crystal\n0 0 1 // top\n//\n  // next\n0 0 -1// bottom\n', both), (b'0 0 1\n\nany text 1 2\n', up),
            (b'0 0 0\n0 0 1\n', (0.5, 0.0)), (b'0 0 -3\n', (-1.5, 1.5)),
            (b'0 0 -1\n'*99 + b'0 0 5\n', (2.5, 0.5)), (b'0 0 -1\n'*99 + b'0 0 5\n\n0 0 9\n', (2.5, 0.5))]
    cases = [(vectors, (data, want, form)) for data, want in good for form in FORMS]
    cases += [(vectors, (b'0 0 2\n', (1.0, -1.0), form, name)) for form in FORMS for name in ('lens', 'plain.wlf')]
    cases += [(named_file, (form, name)) for form in FORMS for name in SPECIAL]
    long = b'0 0 -1\n0 0 5\n'
    cases += [(sequence, (form, *c)) for form in FORMS for c in ((long, b'0 0 1\n', (2.5, 0.5)), (long, b'0 0 1', (2.5, 0.5)), (b'0 0 5\n'*100, b'0 0 1\n', (2.5, 0.5)),
                                                                (long, 'lens', (2.5, 0.25)), ('lens', long, (0.25, 2.5)))]
    cases += [(refused, c) for c in ((b'0 0 1\n0 1\n0 0 7\n', '5910', 2), (b'0 0\n1\n', '5910', 1), (b'0 0 1 0 0 -1\n', '5910', 1), (b'0, 0, 1\n', '5910', 1),
                                     (b'0 0 1\n0 0 1x\n', '5910', 2), (b'0 0 1 / top\n', '5910', 1), (b'0 0 nan\n', '5910', 1), (b'0 0 1e999\n', '5910', 1),
                                     (b'', '5910', 0), (b'\n0 0 1\n', '5910', 1), (b'// nothing\n', '5910', 1), (b'0 0 1\n'*101, '5910', 101),
                                     (b'0 0 1' + b' '*2000 + b'\n', '5910', 1), (None, '1386', 'lens-missing.wlf'), (None, '1386', 'hemisphere2'))]
    cases += [(prompted, c) for c in ((b'0 0 3\n', 1.5, ()), (b'0 0\n', None, ('5910', '2857')), (None, None, ('1386', '2857')), (b'0 0 3\n', 1.5, (), ''))]
    cases += [(dumped, (form,)) for form in FORMS]
    return cases


def named_file(e, form, name):
    """The file is in the folder of the datafile, so its name starts with the special name."""
    for face, energy in (((1, 2, 3), 1.0), ((3, 2, 1), -1.0)):
        same('energy', e.run(film(name, TRIANGLE, [face], form), [*start(form), SHOW])[0][0], energy)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('evolver')
    o = parser.parse_args()
    both = (False, True)
    shapes = ('lens', 'hemisphere')
    cases = [(cap, ('lens', lower, flip, form, 5*math.pi/8)) for lower in both for flip in both for form in FORMS]
    cases += [(cap, ('hemisphere', lower, flip, form, math.pi**2/2 if lower != flip else 2*math.pi)) for lower in both for flip in both for form in FORMS]
    cases += [(facet, c) for c in itertools.product(shapes, FORMS, (1.0, 2.5), directions())]
    cases += [(ledger, c) for c in itertools.product(FORMS, both)]
    flat = [[(0, 0, 0), (1, 0, 0), (2, 0, 0)], [(0, 0, 0), (0, 0, 1), (0, 0, 3)], [(1, 1, 1)]*3, [(0, 0, 0), (0, 0, 0), (1, 2, 3)]]
    cases += [(collapsed, c) for c in itertools.product(shapes, FORMS, flat)] + [(small, c) for c in itertools.product(FORMS, both)]
    cases += [(area, c) for c in itertools.product(shapes, FORMS, (1.0, 3.0))]
    cases += [(order, c) for c in itertools.product(shapes, FORMS, ('M 2', 'quadratic', 'lagrange 1', 'lagrange 3'))]
    for form in ('classic', 'named'):
        cases += [(load, (film('lens', TRIANGLE, [(1, 2, 3)], form, after=w), '2859')) for w in ('quadratic\n',)]
    cases += [(load, ('quadratic\nwulff "lens"\nvertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\n4 0.5 0 0\n5 0.5 0.5 0\n6 0 0.5 0\n'
                      'edges\n1 1 2 4\n2 2 3 5\n3 3 1 6\nfaces\n1 1 2 3\n', '2859')),
              (load, ('wulff "lens"\nstring\nvertices\n1 0 0 0\n2 1 0 0\nedges\n1 1 2\n', '1385')),
              (load, ('wulff "lens"\nsimplex_representation\nvertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\nfaces\n1 1 2 3\n', '1385'))]
    cases += file_cases()
    with tempfile.TemporaryDirectory(prefix='evwulff') as folder:
        e = Engine(str(Path(o.evolver).resolve(strict=True)), Path(folder))
        for name in SPECIAL:
            (e.folder/name).write_bytes(b'0 0 2\n')

        def one(case):
            try:
                case[0](e, *case[1])
            except (Failure, IndexError, ValueError, ZeroDivisionError, subprocess.TimeoutExpired) as failure:
                return f'{type(failure).__name__}: {failure}'
        with ThreadPoolExecutor(8) as pool:
            results = list(zip(cases, pool.map(one, cases)))
    bad = {}
    for (f, a), failure in results:
        if failure:
            bad[f.__name__] = bad.get(f.__name__, 0) + 1
            print('X ', f.__name__, a, '\n     ', failure[:300])
    print(f'{len(results)} cases, {sum(bad.values())} fail {bad or ""}')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
