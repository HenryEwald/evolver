"""Check the Hessian of constraint energy integrands (FIX-468) against differences of the force.

py -3 scripts/integrand-check.py <evolver CLI>

A fan of facets has its outer edges on a wall with an energy integrand that is not linear. The matrix is dumped from
hessian_menu and each number compared with central differences (steps 1e-3 and 5e-4, extrapolated, 1e-6 of the largest
number) of the force along the wall. This is done as declared and after convert_to_quantities, for linear and
quadratic edges, for edges in both directions, and for several integral orders. Both matrices must agree to 1e-11.

  loose   the edges have the constraint and the vertices do not, so all directions
          are free (the midpoints of quadratic edges are on the wall)
  plane   a tilted plane
  tube    a cylinder: the matrix has the curvature of the wall, so points move along geodesics
  ring    the cylinder and a plane, both with energy: one free direction

A last part compares ritz() of the model of FIX-468 with hessian_diff. Takes a few seconds.
"""
from concurrent.futures import ThreadPoolExecutor
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

exe = str(Path(sys.argv[1]).resolve())
STEPS = (1e-3, 5e-4)
ANGLES = (0.1, 0.8, 1.7, 2.3, 3.2)
HEIGHTS = (0.3, 0.6, 0.2, 0.75, 0.5)
CURVED = 'e1: -y*z^2 + 0.3*sin(x*z)\ne2: x*z^2 + exp(0.4*x)*z\ne3: 0.2*x^2*y - cos(y)*z\n'
RING = 'e1: -y^3 + 0.2*x*z\ne2: x^2*y\ne3: x*y*z^2\n'
PLANE = 'x + 0.5*y - 0.3*z = 0.2'


def model(wall, reverse):
    points = [(math.cos(a), math.sin(a), h) for a, h in zip(ANGLES, HEIGHTS)]
    if wall == 'plane':
        points = [(0.2 - 0.5*y + 0.3*z, y, z) for _, y, z in points]
    if wall == 'ring':
        points = [(x, y, 0.0) for x, y, _ in points]
    text = f'constraint 1\nformula: {PLANE if wall == "plane" else "x^2 + y^2 = 1"}\nenergy:\n{CURVED}'
    names = 'constraint 1'
    if wall == 'ring':
        text += f'constraint 2\nformula: z = 0\nenergy:\n{RING}'
        names = 'constraints 1 2'
    text += 'vertices\n1 0.2 0.1 0.35\n'
    for i, p in enumerate(points, 2):
        text += f'{i} ' + ' '.join(map(repr, p)) + ('' if wall == 'loose' else ' ' + names) + '\n'
    n = len(points)
    text += 'edges\n' + ''.join(f'{i} 1 {i + 1}\n' for i in range(1, n + 1))
    for i in range(1, n):  # every second edge runs backwards if reverse is set
        ends = (i + 2, i + 1) if reverse and i % 2 else (i + 1, i + 2)
        text += f'{n + i} {ends[0]} {ends[1]} {names}{" orientation -1" if reverse and i % 3 == 0 else ""}\n'
    text += 'faces\n'
    for i in range(1, n):
        text += f'{i} {i} {"-" if reverse and i % 2 else ""}{n + i} -{i + 1}\n'
    return text


def run(folder, commands):
    p = subprocess.run([exe, '-x', '-p1', 'm.fe'], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=folder,
                       capture_output=True, timeout=60, errors='replace')
    out = p.stdout + p.stderr
    if 'ERROR' in out or p.returncode:
        raise RuntimeError(out[-1500:])
    return out


def vectors(out, key):
    """[{vertex: numbers}], one for each @@ line"""
    return [{int(v): [float(x) for x in rest.split()] for v, rest in re.findall(rf'(?m)^@{key}(\d+) (.*)$', part)}
            for part in re.split(r'(?m)^@@.*$', out)[1:]]


def show(key, what):
    line = f'\\n@{key}%d %.17g %.17g %.17g\\n'
    return ['printf "\\n@@\\n"', f'foreach vertex vv do printf "{line}", id, ' + ', '.join(f'{what}[{k}]' for k in (1, 2, 3))]


def matrix(folder, start):
    run(folder, [*start, 'hessian_normal off', 'hessian_menu', '1', '8', 'h.txt', 'q'])
    lines = [line.split() for line in (folder/'h.txt').read_text().splitlines()]
    rows, count = int(lines[1][0]), int(lines[2][0])
    where = [([float(x) for x in r[1:4]], [float(x) for x in r[4:7]]) for r in lines[6:6 + rows]]
    entries = {}
    for i, j, x in lines[6 + rows:6 + rows + count]:
        entries[int(i), int(j)] = entries[int(j), int(i)] = float(x)
    return where, entries


def slide(curved, p, d, s, u):
    """The point p moved by s along the wall in direction d, and the vector u carried along."""
    if not curved:
        return [a + s*b for a, b in zip(p, d)], u
    turn = s*(d[1]*p[0] - d[0]*p[1])
    c, t = math.cos(turn), math.sin(turn)
    return [c*p[0] - t*p[1], t*p[0] + c*p[1], p[2] + s*d[2]], [c*u[0] - t*u[1], t*u[0] + c*u[1], u[2]]


def check(wall, order, reverse, digits):
    name = f'{wall:5} {order:9} {"reversed" if reverse else "":8} integral_order_1d {digits}'
    folder = work/re.sub(r'\W+', '-', name)
    folder.mkdir()
    (folder/'m.fe').write_text(model(wall, reverse))
    start = [f'integral_order_1d := {digits}', order, 'm 0', 'g'] if order == 'quadratic' else [f'integral_order_1d := {digits}']
    out = []
    try:
        at = vectors(run(folder, [*start, *show('x', '__x')]), 'x')[0]
        found = [matrix(folder, [*start, *more]) for more in ([], ['convert_to_quantities'])]
        where, plain = found[0]
        if [w[1] for w in where] != [w[1] for w in found[1][0]]:
            raise RuntimeError('other rows after conversion')
        vertex = []
        for x, _ in where:
            v = min(at, key=lambda i: math.dist(at[i], x))
            if math.dist(at[v], x) > 1e-9:
                raise RuntimeError(f'unknown row {x}')
            vertex.append(v)
        curved = {v for v in vertex if vertex.count(v) < 3 and wall != 'plane'}
        # hessian converts quadratic models, and converted ones use integral_order_1d where declared ones have fixed points
        commands, n = [*start, *['convert_to_quantities']*(order == 'quadratic')], len(where)
        walls = ['constraint 1', *['constraint 2']*(wall == 'ring')]

        def put(v, x):  # a vertex on a wall would be projected after each coordinate
            free = vertex.count(v) == 3
            return [*([] if free else [f'unset vertex[{v}] {w}' for w in walls]),
                    *(f'vertex[{v}].__x[{k + 1}] := {x[k]!r}' for k in range(3)),
                    *([] if free else [f'set vertex[{v}] {w}' for w in walls])]
        for v, (_, d) in zip(vertex, where):
            for h in STEPS:
                for sign in (1, -1):
                    to, _ = slide(v in curved, at[v], d, sign*h, d)
                    commands += [*put(v, to), 'recalc', 'm 0; g', *show('f', '__force')]
            commands += put(v, at[v])
        forces = iter(vectors(run(folder, commands), 'f'))
        want = {}
        for i in range(n):
            v, d = vertex[i], where[i][1]
            slopes = []
            for h in STEPS:
                side = []
                for sign in (1, -1):
                    f = next(forces)
                    side.append([])
                    for j in range(n):
                        u = where[j][1]
                        if vertex[j] == v:
                            u = slide(v in curved, at[v], d, sign*h, u)[1]
                        side[-1].append(-sum(a*b for a, b in zip(f[vertex[j]], u)))
                slopes.append([(a - b)/(2*h) for a, b in zip(*side)])
            for j in range(n):
                want[i, j] = (4*slopes[1][j] - slopes[0][j])/3
        size = max(map(abs, want.values()))
        for title, entries in ('as declared', plain), ('converted', found[1][1]):
            error = max(abs(entries.get(k, 0.0) - x) for k, x in want.items())/size
            out.append((error < 1e-6, f'{name}  {title:11} against differences {error:.1e}'))
        error = max(abs(plain.get(k, 0.0) - found[1][1].get(k, 0.0)) for k in want)/size
        out.append((error < 1e-11, f'{name}  declared against converted {error:.1e}'))
    except (RuntimeError, OSError, IndexError, KeyError, StopIteration) as problem:
        out.append((False, f'{name}  {type(problem).__name__}: {problem}'))
    return out


def ritz():
    folder = work/'ritz'
    folder.mkdir()
    text = model('tube', False)
    (folder/'m.fe').write_text(text.replace(CURVED, 'e1: -y*z^2\ne2: x*z^2\ne3: 0\n'))
    found = []
    for more in [], ['convert_to_quantities'], ['hessian_diff on']:
        out = run(folder, ['hessian_normal off', *more, 'ritz(-1000,3)'])
        found.append([float(x) for x in re.findall(r'(?m)^ *\d+\. +(-?\d\S*)$', out)])
    good = all(len(f) == 3 for f in found)
    good = good and all(abs(a - b) < 1e-9 and abs(a - c) < 1e-4 for a, b, c in zip(*found))
    return [(good, f'ritz(-1000,3) as declared, converted and with hessian_diff: {found}')]


with tempfile.TemporaryDirectory(prefix='evintegrand') as folder:
    work = Path(folder)
    with ThreadPoolExecutor(8) as pool:
        jobs = [pool.submit(check, w, o, r, d) for w in ('loose', 'plane', 'tube', 'ring') for o in ('linear', 'quadratic')
                for r in (False, True) for d in (2, 5, 11)] + [pool.submit(ritz)]
        results = [r for job in jobs for r in job.result()]
for good, text in results:
    print('  ' if good else 'X ', text)
print(f'{sum(r[0] for r in results)} of {len(results)} checks passed')
sys.exit(0 if all(r[0] for r in results) else 1)
