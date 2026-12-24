"""Check the smallest-angle histogram and cutoff of K, and vertex valence in values, forces and Hessians.

py -3 scripts/element-check.py <evolver CLI>

Angles come from the coordinates with the law of cosines, valences from the datafile. Takes about a second.
"""
from concurrent.futures import ThreadPoolExecutor
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evelement'))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-400:])


def run(name, text, commands):
    file = work/(name + '.fe')
    file.write_text(text)
    p = subprocess.run([exe, '-p1', str(file)], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=work, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace')
    return p.stdout


def triangles(shapes, header=''):
    """Separate triangles in the plane z=0."""
    v, e, f = [], [], []
    for n, t in enumerate(shapes):
        k = 3*n
        v += [f'{k + i + 1} {x + 10*n!r} {y!r} 0' for i, (x, y) in enumerate(t)]
        e += [f'{k + i + 1} {k + i + 1} {k + (i + 1) % 3 + 1}' for i in range(3)]
        f += [f'{n + 1} {k + 1} {k + 2} {k + 3}']
    return '\n'.join([header, 'vertices', *v, 'edges', *e, 'faces', *f, ''])


def smallest(t):
    a = sorted(math.dist(t[i], t[(i + 1) % 3]) for i in range(3))
    return math.acos(min(1, (a[1]**2 + a[2]**2 - a[0]**2)/(2*a[1]*a[2]))) if a[1] else 0.


def histogram(out):
    return [(float(a), float(b), int(n)) for a, b, n in re.findall(r'(\S+) - (\S+)\s+(\d+)\s*$', out, re.M)]


def expected(angles):
    bins = {}
    for a in angles:
        k = max(-39, math.floor(math.log2(a/math.pi)) + 1) if a else -39
        bins[k] = bins.get(k, 0) + 1
    return [(math.pi*2.**(k - 1) if k > -39 else 0., math.pi*2.**k, bins[k]) for k in sorted(bins)]


def same(got, want):
    return len(got) == len(want) and all(
        abs(g[0] - w[0]) <= 1e-5*w[1] and abs(g[1] - w[1]) <= 1e-5*w[1] and g[2] == w[2] for g, w in zip(got, want))


H = 3**.5/2
SHAPES = {
    'reported': [(0, 0), (1, 0), (1, .1)],
    'equilateral': [(0, 0), (1, 0), (.5, H)],
    'right': [(0, 0), (3, 0), (3, 4)],
    'obtuse': [(0, 0), (1, 0), (1.9, .1)],
    'thin': [(0, 0), (1, 0), (1, 1e-3)],
    'large': [(0, 0), (100, 0), (90, 30)],
    'small': [(0, 0), (.01, 0), (.007, .002)],
}


def one(name):
    t = SHAPES[name]
    out = run(name, triangles([t]), ['K', 'h'])
    check(same(histogram(out), expected([smallest(t)])), f'histogram {name}', (histogram(out), expected([smallest(t)])))


def together():
    names = list(SHAPES)
    out = run('all', triangles(SHAPES.values()), ['K', 'h'])
    want = expected([smallest(SHAPES[n]) for n in names])
    check(same(histogram(out), want), 'histogram of all shapes', (histogram(out), want))


def equal():
    # Three sides equal to the last bit, which used to index outside the side array.
    text = 'vertices\n1 1 0 0\n2 0 1 0\n3 0 0 1\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3\n'
    check(same(histogram(run('equal', text, ['K', 'h'])), expected([math.pi/3])), 'histogram, exactly equal sides')
    for cutoff, edges in ((1.0, 3), (1.1, 5)):
        out = run(f'equal{edges}', text, [f'K {cutoff}', 'printf "@n %d\\n",edge_count'])
        check(re.search(rf'@n {edges}\s', out), f'K {cutoff} on equal sides', out)


def degenerate():
    out = run('degenerate', triangles([[(0, 0), (1, 0), (1, 0)]]), ['K', 'h'])
    check(same(histogram(out), expected([0.])), 'histogram, a side of length 0', histogram(out))
    out = run('point', triangles([[(0, 0), (0, 0), (0, 0)]]), ['K', 'h'])
    check(same(histogram(out), expected([0.])), 'histogram, a point', histogram(out))


def quadratic():
    # K measures the chords of curved edges, so the histogram must too.
    t = SHAPES['reported']
    out = run('quadratic', triangles([t]), ['M 2', 'set vertex z 0.3 where id==4', 'K', 'h'])
    check(same(histogram(out), expected([smallest(t)])), 'histogram, quadratic model', histogram(out))


def cutoff(name):
    """K divides a facet only when the cutoff is above the angle that the histogram reports."""
    a = smallest(SHAPES[name])
    for factor, edges in ((.99, 3), (1.01, 5)):
        out = run(f'cut{name}{edges}', triangles([SHAPES[name]]), [f'K {a*factor!r}', 'printf "@n %d\\n",edge_count'])
        check(re.search(rf'@n {edges}\s', out), f'K {name} at {factor} of the angle', out)


# Vertex 1 of the 4-simplex boundary is in 4 faces, and of the cone in 3 faces.
CELL = '''simplex_representation
space_dimension 4
surface_dimension 3
vertices
1 0.3 0 0 0
2 1 0 0 0 fixed
3 0 1 0 0 fixed
4 0 0 1 0 fixed
5 0 0 0 1 fixed
faces
1 2 3 4 5 density 0
2 3 4 5 1 density 0
3 4 5 1 2 density 0
4 5 1 2 3 density 0
5 1 2 3 4 density 0
'''
CONE = '''simplex_representation
space_dimension 3
surface_dimension 2
vertices
1 0.3 0 0
2 1 0 0 fixed
3 0 1 0 fixed
4 0 0 1 fixed
faces
1 1 3 2 density 0
2 1 2 4 density 0
3 1 4 3 density 0
'''
# Edges 1-2, 1-3, 1-4 and 1-5, with two facets.
FILM = '''vertices
1 0.3 0 0
2 1 0 0 fixed
3 0 1 0 fixed
4 0 0 1 fixed
5 0 -1 0 fixed
edges
1 1 2
2 2 3 fixed
3 3 1
4 1 4
5 4 5 fixed
6 5 1
faces
1 1 2 3 density 0
2 4 5 6 density 0
'''
STRING = '''string
space_dimension 2
vertices
1 0.3 0
2 1 0 fixed
3 0 1 fixed
4 -1 0 fixed
edges
1 1 2 density 0
2 1 3 density 0
3 1 4 density 0
'''


def valence(name, text, count, model=''):
    out = run(f'valence{name}{model}', text, [
        *([f'{model}'] if model else []),
        # Elsewhere valence is not a keyword at the prompt, only inside backquotes.
        'vv := `define quantity qq energy method vertex_scalar_integral scalar_integrand: valence*(x^2-x);`, 1',
        'set vertex quantity qq where id == 1', 'recalc', 'm 0', 'g 1',
        'printf "@v %d\\n@e %.15g\\n@f %.15g\\n",vertex[1].valence,qq.value,vertex[1].__force[1]',
        'hessian_normal off', f'ritz({2*count + .5},1)'])
    got = {k: float(x) for k, x in re.findall(r'@([vef]) (\S+)', out)}
    ritz = re.search(r'^\s*1\.?\s+(-?\d\S*)', out, re.M)
    if ritz:
        got['h'] = float(ritz[1])
    want = dict(v=count, e=count*(.09 - .3), f=-count*(.6 - 1))
    for k, x in want.items():
        check(k in got and abs(got[k] - x) < 1e-12*count, f'valence {name}{model} {k}', (got, want, out))
    # One coordinate has stiffness 2*valence, and the others 0.
    check('h' in got and abs(got['h'] - 2*count) < 1e-9, f'valence {name}{model} Hessian', (got, out))


jobs = [lambda n=n: one(n) for n in SHAPES] + [lambda n=n: cutoff(n) for n in SHAPES] + [
    together, equal, degenerate, quadratic,
    lambda: valence('cell', CELL, 4), lambda: valence('cone', CONE, 3),
    lambda: valence('film', FILM, 4), lambda: valence('string', STRING, 3), lambda: valence('film', FILM, 4, 'M 2')]
with ThreadPoolExecutor(8) as pool:
    for job in [pool.submit(j) for j in jobs]:
        job.result()
print(f'{sum(results)} of {len(results)} element checks passed')
sys.exit(0 if results and all(results) else 1)
