"""Check vertices on more one-sided constraints than the space has dimensions.

py -3 scripts/corner-check.py <evolver CLI>

A linear energy pulls one vertex into a corner whose position follows from the constraints. The first
trial steps are far too long, so they leave several constraints at once. Takes about a second.
"""
from concurrent.futures import ThreadPoolExecutor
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
work = Path(tempfile.mkdtemp(prefix='evcorner'))

# name: constraints (kind, formula), force direction, start, expected end
cases = {
    'redundant plane': ([('nonnegative', 'x'), ('nonnegative', 'y'), ('nonnegative', 'z'), ('nonnegative', 'x+y+z')],
                        (-1, -2, -3), (1, 1, 1), (0, 0, 0)),
    'plane out of reach': ([('', 'x'), ('nonnegative', 'y'), ('nonnegative', 'z'), ('nonnegative', 'y+z+1')],
                           (0, -1, -2), (0, 1, 1), (0, 0, 0)),
    'same wall twice': ([('', 'x'), ('nonnegative', '1-y'), ('nonnegative', '(1-y)*(y+3)'), ('nonpositive', 'z-1')],
                        (0, 1, 2), (0, .2, .1), (0, 1, 1)),
    'wall, window and height': ([('nonnegative', '1-x^2-y^2'), ('', 'x'), ('nonnegative', '(y-.15)*(1-y)'),
                                 ('nonnegative', '(.95-z)*(z+.6)')], (0, 1, -2), (0, .5, 0), (0, 1, -.6)),
    'five planes': ([('nonnegative', 'x'), ('nonnegative', 'y'), ('nonnegative', 'z'), ('nonnegative', 'x+y'),
                     ('nonnegative', 'y+z')], (-1, -1, -1), (.5, 1, 2), (0, 0, 0)),
}


def text(cons, force, at):
    out = ['parameter way = 1']
    for n, (kind, formula) in enumerate(cons, 1):
        out += [f'constraint {n} {kind}', f'formula: {formula} = 0']
    pull = ' + '.join(f'({-f})*{c}' for f, c in zip(force, 'xyz'))
    out += ['quantity pull energy method vertex_scalar_integral', f'scalar_integrand: way*({pull})',
            'vertices', '1 %r %r %r constraints %s quantity pull' % (*at, ' '.join(str(n) for n in range(1, len(cons) + 1))),
            '2 5 5 5 fixed', '3 5 6 5 fixed', 'edges', '1 1 2', '2 2 3', '3 3 1', 'faces', '1 1 2 3 density 0', '']
    return '\n'.join(out)


def run(job):
    name, start, threads = job
    cons, force, inside, end = cases[name]
    at = inside if start == 'inside' else tuple(e + 1.5*f if f else e for e, f in zip(end, force))
    file = work/(re.sub(r'\W', '', name) + start + threads + '.fe')
    file.write_text(text(cons, force, at))
    where = 'printf "AT %.12f %.12f %.12f\\n",vertex[1].x,vertex[1].y,vertex[1].z'
    # Then turn the force round: the vertex must be able to leave the corner.
    out = subprocess.run([exe, threads, str(file)], text=True, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30,
                         input='\n'.join([where, 'scale_limit := 1', 'g 30', where, 'q', 'q', ''])).stdout
    points = [tuple(map(float, p)) for p in re.findall(r'^(?:Enter command: )?AT (\S+) (\S+) (\S+)$', out, re.M)]
    if len(points) != 2 or 'ERROR' in out:
        return job, out[-300:]
    checked = points[1:] if start == 'inside' else points
    off = max(abs(a - b) for p in checked for a, b in zip(p, end))
    return job, '' if off < 1e-5 else f'{checked}, expected {end}'


jobs = [(n, s, t) for n in cases for s in ('inside', 'outside') for t in ('-p1', '-p3')]
with ThreadPoolExecutor(8) as pool:
    results = list(pool.map(run, jobs))
for job, why in results:
    if why:
        print('FAIL', *job, why)
good = sum(not why for _, why in results)
print(f'{good} of {len(results)} checks pass')
sys.exit(good != len(results))
