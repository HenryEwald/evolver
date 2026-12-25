"""Check the simplex model: its facet reader, and reverse_orientation on vertex lists.

py -3 scripts/simplex-check.py <evolver CLI>

Dumps give the vertex lists. A fresh load of a dump gives independent areas, volumes and integrals.
"""
from concurrent.futures import ThreadPoolExecutor
from itertools import product
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evsimplex'))

# The boundary of a triangle's cone, and of a 4-simplex. The volumes are 1/6 and 1/24.
TETRA = '''simplex_representation
space_dimension 3
surface_dimension 2
vertices
1 0 0 0
2 1 0 0
3 0 1 0
4 0 0 1
faces
1 1 3 2
2 1 2 4
3 1 4 3
4 2 3 4
bodies
1 1 2 3 4
'''
CELL = '''simplex_representation
space_dimension 4
surface_dimension 3
vertices
1 0 0 0 0
2 1 0 0 0
3 0 1 0 0
4 0 0 1 0
5 0 0 0 1
faces
1 2 3 4 5
2 3 4 5 1
3 4 5 1 2
4 5 1 2 3
5 1 2 3 4
bodies
1 1 2 3 4 5
'''
# An oriented integral, which exists for triangles in the Lagrange model.
FLUX = '''quantity flux info_only method facet_vector_integral global
vector_integrand:
q1: x*z+y
q2: y^2
q3: x+z^2
'''
FILM = '''vertices
1 0 0 0
2 1 0 0
3 0 1 0
edges
1 1 2
2 2 3
3 3 1
faces
1 1 2 3
'''
BEND = {2: 'foreach vertex vv do { vv.x += .03*sin(5*vv.y+vv.z) }',
        3: 'foreach vertex vv do { vv.w += .03*sin(5*vv.y+vv.z) }'}


def run(folder, model, commands=()):
    p = subprocess.run([exe, '-p1', model], input='\n'.join(commands) + '\nq\nq\n', text=True, cwd=folder, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20, errors='replace')
    return p.returncode, p.stdout


def fresh(name):
    folder = work/re.sub(r'\W+', '-', name)
    folder.mkdir()
    return folder


ITEMS = ['total_area', 'body[1].volume']


def show(mark, items=ITEMS):
    return ['recalc'] + [f'printf "@{mark}=%.15g\\n",{i}' for i in items]


def live(text, mark):
    return [float(x) for x in re.findall(f'@{mark}=([-+.\\deinfa]+)$', text, re.M)]


def near(a, b, count=len(ITEMS), area=1e-12):
    return len(a) == len(b) == count and all(abs(x - y) < (1e-12 if i else area)*max(1, abs(x))
                                             for i, (x, y) in enumerate(zip(a, b)))


def rows(path, section):
    """Elements of a dump as {id: (leading integers, rest of the line)}."""
    text = re.sub(r'\\\n', ' ', path.read_text())
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', text)
    found = re.search(r'^' + section + r'\b[^\n]*\n(.*?)(?=^(?:vertices|edges|faces|bodies|read)\b|\Z)', text, re.S | re.M)
    out = {}
    for line in (found.group(1) if found else '').splitlines():
        m = re.match(r'\s*(\d+)((?:\s+-?\d+(?![.\d]))*)(.*)', line)
        if m:
            out[int(m[1])] = [int(x) for x in m[2].split()], ' '.join(m[3].split())
    return out


def points(dim, order):
    """Barycentric indices in the order of a vertex list: corner 0 first, the last coordinate most significant."""
    return sorted((p for p in product(range(order + 1), repeat=dim + 1) if sum(p) == order), key=lambda p: p[::-1])


def reversed_list(v, dim, order):
    at = dict(zip(points(dim, order), v))
    return [at[(p[1], p[0], *p[2:])] for p in points(dim, order)]


def reader(name, model, order, film=False):
    """One control point fewer or more is refused at its line. The exact list loads."""
    def check():
        folder = fresh(name)
        (folder/'m.fe').write_text(model)
        setup = [f'lagrange {order}'] if order else []
        run(folder, 'm.fe', [*setup, 'dump "a.dmp"'])
        text = (folder/'a.dmp').read_text()
        head, tail = re.split(r'(?m)^(?=faces)', text, maxsplit=1)
        line = re.search(r'(?m)^\s*1 .*$', tail).group(0)
        listed = re.match(r'(.*vertices\s+|\s*1\s+)((?:\d+\s+)+)', line)
        v = listed.group(2).split()
        good, report = [], []
        for change in (0, -1, 1, 7):
            w = v[:change] if change < 0 else v + (v*7)[:change]
            new = line.replace(listed.group(0), listed.group(1) + ' '.join(w) + ' ', 1)
            (folder/'b.fe').write_text(head + tail.replace(line, new, 1))
            code, out = run(folder, 'b.fe', ['printf "@loaded=%d\\n",1'])
            number = {0: None, -1: 1163 if film else 1155}.get(change, 1161 if film else 1153)
            where = (head + tail)[:len(head) + tail.index(line)].count('\n') + 1
            report.append((change, code, re.findall(r'(?:ERROR|WARNING) .*', out)))
            errors = [int(n) for n in re.findall(r'ERROR (\d+)', out)]
            if change == 0:
                good.append(code == 0 and not errors and live(out, 'loaded') == [1])
            else:
                near_line = re.search(r'b\.fe Line (\d+):\s*DATAFILE ERROR ' + str(number), out)
                # The short list is known to be short at the next line.
                good.append(code == 0 and errors[0] == number and set(errors) <= {number, 1325} and
                            not live(out, 'loaded') and
                            bool(near_line) and int(near_line.group(1)) - where in ((0, 1, 2) if change < 0 else (0,)))
        return all(good), (good, report)
    return check


def facets(name, model, dim, order, which):
    def check():
        folder = fresh(name)
        flux = dim == 2 and order > 1
        items = ITEMS + ['flux.value']*flux
        n = len(items)
        # The rule for curved tetrahedra is not symmetric in the corners. Their area is no polynomial, so it changes a
        # little with the order of the corners. The volume is a polynomial and the rule is exact.
        turn = 1e-8 if dim == 3 and order > 1 else 1e-12
        (folder/'m.fe').write_text(model.replace('vertices\n', FLUX*flux + 'vertices\n', 1))
        command = f'reverse_orientation {which}'
        setup = [f'lagrange {order}'] if order > 1 else ['r']
        code, out = run(folder, 'm.fe', [*setup, BEND[dim], *show('a', items), 'dump "a.dmp"', command, *show('b', items),
                        'dump "b.dmp"', 'C', command, *show('c', items), 'dump "c.dmp"', 'C', command,
                        *(['r'] if order == 1 else []), *show('d', items),
                        'dump "d.dmp"', 'C'])
        a, b, c, d = (live(out, k) for k in 'abcd')
        A, B, C = (rows(folder/f'{k}.dmp', 'faces') for k in 'abc')
        bodies = [sorted(rows(folder/f'{k}.dmp', 'bodies')[1][0]) for k in 'abc']
        turned = set(A) if which == 'facets' else {1}
        loads = [live(run(folder, f'{k}.dmp', show('v', items))[1], 'v') for k in 'abd']
        good = [code == 0, 'ERROR' not in out, out.count('Checks completed.') == 3, 'nternal' not in out,
                near(a, b, n, turn), near(a, c, n), near(a, loads[0], n), near(b, loads[1], n), near(d, loads[2], n), A == C,
                not flux or abs(a[2]) > 1e-3,
                all(B[f][0] == (reversed_list(A[f][0], dim, order) if f in turned else A[f][0]) for f in A),
                bodies[0] == bodies[2] == sorted(A), bodies[1] == sorted(-f if f in turned else f for f in A)]
        return all(good), (good, a, b, c, d, loads, out[-600:])
    return check


def edges(name, dim, order):
    """The side of the first facet as an edge element. It loads as written (FIX-419). Its list turns, and turns back."""
    def check():
        folder = fresh(name)
        model = {2: TETRA, 3: CELL}[dim]
        (folder/'m.fe').write_text(model)
        run(folder, 'm.fe', [*([f'lagrange {order}'] if order > 1 else []), 'dump "s.dmp"'])
        text = (folder/'s.dmp').read_text()
        whole = rows(folder/'s.dmp', 'faces')[1][0]
        side = [v for v, p in zip(whole, points(dim, order)) if p[-1] == 0]
        text = re.sub(r'(?m)^edges[^\n]*\n', '', text)
        text = re.sub(r'(?m)^(?=faces)', f'edges\n1 {" ".join(map(str, side))}\n\n', text, count=1)
        (folder/'e.fe').write_text(text)
        code, out = run(folder, 'e.fe', [*show('a'), 'dump "a.dmp"', 'reverse_orientation edges', *show('b'),
                        'dump "b.dmp"', 'C', 'reverse_orientation edges', *show('c'), 'dump "c.dmp"', 'C'])
        a, b, c = (live(out, k) for k in 'abc')
        A, B, C = (rows(folder/f'{k}.dmp', 'edges') for k in 'abc')
        good = [code == 0, 'ERROR' not in out and 'nternal' not in out, out.count('Checks completed.') == 2,
                near(a, b), near(a, c), len(A) == 1 and A == C, A[1][0] == side,
                B[1][0] == reversed_list(A[1][0], dim - 1, order),
                rows(folder/'a.dmp', 'faces') == rows(folder/'b.dmp', 'faces')]
        return all(good), (good, side, A, B, C, out[-600:])
    return check


def integral(name, model, dim, fields, exact):
    """simplex_vector_integral on a closed surface against the divergence theorem, and its force and Hessian against
    differences (FIX-420)."""
    def check():
        folder = fresh(name)
        lines = ''.join(f'q{i + 1}: {f}\n' for i, f in enumerate(fields))
        quantity = f'quantity flux energy method simplex_vector_integral global\nvector_integrand:\n{lines}'
        plain = re.sub(r'(?m)^(faces\n(?:.+\n)*?)(?=bodies)',
                                  lambda m: re.sub(r'(?m)^(\d.*)$', r'\1 tension 0', m.group(1)),
                       model.replace('vertices\n', quantity + 'vertices\n', 1))
        (folder/'m.fe').write_text(plain)
        axes = 'xyzw'[:dim + 1]
        # total_energy at shifted vertices, then the force and the Hessian the engine gives
        h, probes = 1e-4, []
        spots = [(v, a) for v in range(1, dim + 3) for a in axes]
        force = [f'printf "@F=%.15g\\n",vertex[{v}].__force[{axes.index(a) + 1}]' for v, a in spots]
        commands = [*show('E', ['flux.value']), 'autorecalc off', 'm 0', 'g 1', *force]  # g finds the forces
        for v, a in spots:
            probes += [f'vertex[{v}].{a} += {h}', 'recalc', 'g 1', 'printf "@D=%.15g\\n",flux.value', *force,
                       f'vertex[{v}].{a} -= {2*h}', 'recalc', 'g 1', 'printf "@D=%.15g\\n",flux.value', *force,
                       f'vertex[{v}].{a} += {h}']
        code, out = run(folder, 'm.fe', [*commands, *probes, 'recalc', 'hessian_normal off', f'ritz(-1000,{len(spots)})'])
        value, forces, shifted = live(out, 'E'), live(out, 'F'), live(out, 'D')
        n = len(spots)
        if code or len(value) != 1 or len(forces) != n*(1 + 2*n) or len(shifted) != 2*n:
            return False, (code, value, len(forces), len(shifted), out[-600:])
        slope = [(shifted[2*i] - shifted[2*i + 1])/(2*h) for i in range(n)]
        gradient = max(abs(s + f) for s, f in zip(slope, forces))
        at = lambda k: forces[n*(k + 1):n*(k + 2)]
        matrix = [[(q - p)/(2*h) for p, q in zip(at(2*i), at(2*i + 1))] for i in range(n)]
        modes = [float(x) for x in re.findall(r'^\s*\d+\.?\s+(-?\d+\.\d+(?:e[-+]\d+)?)\s*$', out, re.M)]
        trace, square = sum(matrix[i][i] for i in range(n)), sum(x*x for row in matrix for x in row)
        good = [abs(value[0] - exact) < 1e-12, gradient < 1e-7, max(map(abs, slope)) > 1e-3, len(modes) == n,
                abs(sum(modes) - trace) < 1e-6, abs(sum(m*m for m in modes) - square) < 1e-6]
        return all(good), (good, value, exact, gradient, trace, sum(modes), square, sum(m*m for m in modes), out[-300:])
    return check


def crash():
    """A vertex number far past the list, in a Lagrange facet (FIX-421)."""
    folder = fresh('crash')
    (folder/'m.fe').write_text(FILM)
    run(folder, 'm.fe', ['lagrange 2', 'dump "a.dmp"'])
    text = (folder/'a.dmp').read_text()
    (folder/'b.fe').write_text(re.sub(r'(?m)^(\s*1 .*vertices\s+)\d+', r'\g<1>900000000', text, count=1))
    code, out = run(folder, 'b.fe')
    return code == 0 and 'ERROR 1162' in out and 'vertex 900000000 is not defined' in out, (code, out[-400:])


def sample():
    """The sample loads with the volume of its simplex, and one iteration is the same after reversal."""
    go = ['g 2', 'r', 'g 2', *show('v', ['total_area', 'body[1].volume'])]
    results = []
    for before in ([], ['reverse_orientation facets']):
        code, out = run(work, str(root/'fe/simplex3.fe'), [*show('s', ['body[1].volume']), *before, *go, 'C'])
        results.append((code, 'ERROR' in out, live(out, 's'), live(out, 'v')))
    p, q = results
    good = [p[:2] == q[:2] == (0, False), near(p[2], [1/24], 1), len(p[3]) == 2,
            all(abs(x - y) < 1e-9 for x, y in zip(p[3], q[3])) and len(q[3]) == 2]
    return all(good), (good, results)


cases = {'simplex3.fe': sample, 'undefined vertex, Lagrange facet': crash,
         # The first divergence is 3*z + 2*y, and its integral over the solid 5/24. In four dimensions the determinant
         # has the sides before the field, which is minus the outward flux. There the rule averages the corners: exact
         # for the linear field, whose divergence is 4. For the other one the facet 2 3 4 5 gives (1/2 + 1 + 1)/24 and the
         # facet z = 0 gives -1/24.
         'vector integral, triangles': integral('integral 2', TETRA, 2, ['x*z+y', 'y^2', 'x+z^2'], 5/24),
         'vector integral, tetrahedra': integral('integral 3', CELL, 3, ['x^2/2', 'y*z', 'x', 'w^2'], -1/16),
         'vector integral, linear field': integral('integral 4', CELL, 3, ['x+y', '2*y-z', 'x', 'w'], -4/24)}
for title, model, dim in (('triangles', TETRA, 2), ('tetrahedra', CELL, 3)):
    for order in (0, 2, 3, 4):
        name = f'{title}, order {order}' if order else f'{title}, linear'
        cases[f'reader, {name}'] = reader(f'reader, {name}', model, order)
        for which in ('facet[1]', 'facets'):
            cases[f'{which}, {name}'] = facets(f'{which}, {name}', model, dim, order or 1, which)
        cases[f'edges, {name}'] = edges(f'edges, {name}', dim, order or 1)
for order in (2, 3, 4):
    cases[f'reader, soap film, order {order}'] = reader(f'reader, film {order}', FILM, order, film=True)


def attempt(name):
    try:
        return name, *cases[name]()
    except Exception as problem:
        return name, False, f'{type(problem).__name__}: {str(problem)[:300]}'


with ThreadPoolExecutor(8) as pool:
    results = list(pool.map(attempt, cases))
for name, ok, detail in results:
    print('PASS' if ok else 'FAIL', name, '' if ok else str(detail)[:1500])
print(f'{sum(r[1] for r in results)}/{len(results)} passed; files in {work}')
sys.exit(not all(r[1] for r in results))
