"""Small models of commands that crashed the engine or wrote outside their memory, each with its right result.

py -3 scripts/crash-check.py <evolver CLI> [name ...]     (a few seconds; all parts run without names)

delete      delete_facet() wrote one element past its array of edges
option8     hessian_menu option 8 with sparse, dense and augmented constraints, and the metric; the constraint
            rows are compared with differences of the volume and of a named quantity
approx      approx_curv with fixed volumes, quantities, constraints, one-sided constraints, boundaries, strings,
            fixed vertices and bare edges: the energy falls as its estimate says, so the step is projected to the
            fixed volumes, and the equilibrium is that without approx_curv
metric      solve with linear_metric, on models with more quantities than room in the vectors of a step
attribute   an attribute function in the top of a datafile
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
work = Path(tempfile.mkdtemp(prefix='evcrash'))
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))

# An octahedron with corners at different distances. Extra lines go to the top; %-fields are attributes.
OCTA = '''%(top)s
vertices
1 1.1 0 0 %(v1)s
2 0 1 0
3 -.9 0 0
4 0 -1.2 0
5 0 0 1
6 0 0 -.8 %(v6)s
%(vertices)s
edges
1 1 2
2 2 3
3 3 4
4 4 1
5 1 5
6 2 5
7 3 5
8 4 5
9 1 6
10 2 6
11 3 6
12 4 6
%(edges)s
faces
1 1 6 -5
2 2 7 -6
3 3 8 -7
4 4 5 -8
5 9 -10 -1
6 10 -11 -2
7 11 -12 -3
8 12 -9 -4
bodies
1 1 2 3 4 5 6 7 8 volume 1.3
'''
FIXED_Q = '''quantity second fixed = .11 method facet_vector_integral global
vector_integrand:
q1: 0
q2: 0
q3: z*(x+.3)
'''
INFO = ''.join('quantity info%d info_only method facet_scalar_integral global\nscalar_integrand: x^2+%d\n' % (k, k)
               for k in range(60))


def octa(**fields):
    return OCTA % dict(dict(top='', v1='', v6='', vertices='', edges=''), **fields)


# A drop on the plane z = 0.
DROP = '''%s
constraint 1
formula: z = 0
vertices
1 0 0 0 constraint 1
2 1 0 0 constraint 1
3 1 1 0 constraint 1
4 0 1 0 constraint 1
5 .5 .5 .9
edges
1 1 2 constraint 1
2 2 3 constraint 1
3 3 4 constraint 1
4 4 1 constraint 1
5 1 5
6 2 5
7 3 5
8 4 5
faces
1 1 6 -5
2 2 7 -6
3 3 8 -7
4 4 5 -8
bodies
1 1 2 3 4 volume .4
'''
# The drop with a fixed rim under a ceiling that only holds it from above, so that a few vertices touch it.
def ceiling(top=''):
    model = DROP % (top + 'constraint 2 nonpositive\nformula: z = .52\n')
    model = re.sub(r'(?m)^([1-4] \S+ \S+ \S+) constraint 1$', r'\1 fixed', model)
    model = re.sub(r'(?m)^([1-4] \S+ \S+) constraint 1$', r'\1 fixed', model)
    return model.replace('5 .5 .5 .9', '5 .5 .5 .5 constraint 2').replace('\n5 1 5\n6 2 5\n7 3 5\n8 4 5\n',
        ''.join('\n%d %d 5 constraint 2' % (k+4, k) for k in range(1, 5)) + '\n')


# A string that holds an area over the line y = 0. Vertices 1 and 4 slide on it.
STRING = '''string
space_dimension 2
constraint 1
formula: y = 0
quantity under fixed = .9 method edge_vector_integral global
vector_integrand:
q1: y
q2: 0
vertices
1 0 0 constraint 1
2 .3 .8
3 1.2 .7
4 1.5 0 constraint 1
edges
1 1 2
2 2 3
3 3 4
'''
# A film between two circles that are boundaries; its vertices slide on them.
TUBE = '''parameter rad = 1
boundary 1 parameters 1
x1: rad*cos(p1)
x2: rad*sin(p1)
x3: .3
boundary 2 parameters 1
x1: rad*cos(2*p1)
x2: rad*sin(2*p1)
x3: -.3
vertices
1 0 boundary 1
2 pi/2 boundary 1
3 pi*1.1 boundary 1
4 3*pi/2 boundary 1
5 0 boundary 2
6 pi/4 boundary 2
7 pi/2 boundary 2
8 3*pi/4 boundary 2
edges
1 1 2 boundary 1
2 2 3 boundary 1
3 3 4 boundary 1
4 4 1 boundary 1
5 5 6 boundary 2
6 6 7 boundary 2
7 7 8 boundary 2
8 8 5 boundary 2
9 1 5
10 2 6
11 3 7
12 4 8
faces
1 1 10 -5 -9
2 2 11 -6 -10
3 3 12 -7 -11
4 4 9 -8 -12
%s
'''


def run(name, model, commands):
    path = work/(name + '.fe')
    path.write_text(model)
    p = subprocess.run([exe, '-x', '-p1', path.name], input=commands + '\nq\nq\n', text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, cwd=work, env=env, timeout=60, errors='replace')
    if p.returncode or 'ERROR' in p.stdout:
        lines = [x for x in p.stdout.splitlines() if x.strip()]
        raise AssertionError('%s: exit %d: %s' % (name, p.returncode, ' | '.join(lines[-3:])[-300:]))
    return p.stdout


def shown(text):
    return {k: float(v) for k, v in re.findall(r'@(\w+)=(\S+)', text)}


def show(**values):
    return ''.join('printf "@%s=%%.15g\\n",%s;' % x for x in values.items())


def near(what, a, b, tolerance):
    assert abs(a - b) <= tolerance, '%s: %.12g is not %.12g (difference %.2g, allowed %.2g)' % (what, a, b, a-b, tolerance)


# ---- delete_facet() ---------------------------------------------------------
def delete():
    text = run('delete', octa(), 'r; r; delete facets where id <= 6; printf "@left=%d\\n",facet_count; C')
    left = shown(text)['left']
    assert 0 < left < 128, 'facets left: %g of 128' % left
    assert 'No inconsistencies' in text or 'Checks completed' in text, 'check command: ' + text[-200:]


# ---- hessian_menu option 8 --------------------------------------------------
def matrix(path):
    lines = [x.split() for x in (work/path).read_text().splitlines()]
    dim, rows, entries, mrows, mentries, cons = (int(x[0]) for x in lines[:6])
    at = 6
    parts = []
    for count in (rows, entries, mentries, cons*rows):
        parts.append(lines[at:at+count])
        at += count
    assert at == len(lines), '%s: %d lines, its header says %d' % (path, len(lines), at)
    points = {int(x[0]): [float(y) for y in x[1:]] for x in parts[0]}
    assert sorted(points) == list(range(rows)), path + ': rows without a line'
    h, m, c = ({(int(i), int(j)): float(v) for i, j, v in part} for part in parts[1:])
    assert all(j < rows for _, j in list(h) + list(m) + list(c)), path + ': column outside the matrix'
    return dim, rows, mrows, cons, points, h, m, c


def option8():
    model = octa(top=FIXED_Q)
    modes = {'sparse': '', 'dense': 'sparse_constraints off;', 'augmented': 'augmented_hessian on;',
             'metric': 'linear_metric on;', 'augmented-metric': 'augmented_hessian on; linear_metric on;'}
    got = {}
    for name, setting in modes.items():
        run('h-' + name, model, 'hessian_normal off; m 0; g 3; %s\nhessian_menu\n1\n8\n%s.txt\nq' % (setting, name))
        got[name] = matrix(name + '.txt')
    dim, rows, _, cons, points, h, _, c = got['dense']
    assert (rows, cons) == (18, 2), 'rows and constraints: %d %d' % (rows, cons)
    for name, one in got.items():
        assert one[1] == rows and one[3] == cons, name + ': sizes differ from the dense mode'
        for what, a, b in (('Hessian', one[5], h), ('constraint', one[7], c)):
            for key in set(a) | set(b):
                near('%s %s %s' % (name, what, key), a.get(key, 0), b.get(key, 0), 1e-12)
        assert bool(one[6]) == ('metric' in name) and one[2] == (rows if 'metric' in name else 0), name + ': metric'
    assert got['metric'][6] == got['augmented-metric'][6], 'the metric depends on the mode'
    # The whole matrix of the metric adds up to the area in each direction.
    area = shown(run('area', model, 'm 0; g 3;' + show(area='total_area')))['area']
    m = got['metric'][6]
    near('sum of the metric', sum(v*(1 if i == j else 2) for (i, j), v in m.items()), dim*area, 1e-10)
    # Constraint rows are the derivatives of the volume and the quantity.
    step = 1e-4
    commands = 'm 0; g 3; hessian_normal off;\n'
    places = shown(run('places', model, commands + ''.join(
        show(**{'%s%d' % (x, v): 'vertex[%d].%s' % (v, x) for v in range(1, 7) for x in 'xyz'}))))
    for row, p in points.items():
        v = [k for k in range(1, 7) if all(abs(places['%s%d' % (x, k)] - q) < 1e-9 for x, q in zip('xyz', p))][0]
        for sign, s in (('p', step), ('m', -step)):
            move = lambda t: ''.join('vertex[%d].%s := %.17g;' % (v, x, p[k] + t*p[dim+k]) for k, x in enumerate('xyz'))
            commands += move(s) + 'recalc;' + show(**{'v%d%s' % (row, sign): 'body[1].volume',
                                                      'q%d%s' % (row, sign): 'second.value'}) + move(0) + '\n'
    d = shown(run('differences', model, commands))
    for row in points:
        slopes = [(d['%s%dp' % (k, row)] - d['%s%dm' % (k, row)])/2/step for k in 'vq']
        for k in (0, 1):
            near('constraint %d row %d' % (k, row), c[k, row], slopes[k], 1e-6)


# ---- approx_curv ------------------------------------------------------------
def approx():
    extra = dict(vertices='7 2 2 2 fixed\n8 3 2 2', edges='13 7 8 tension 0')
    models = {'body': octa(), 'quantity': octa(top=FIXED_Q), 'fixed': octa(v1='fixed', v6='fixed'),
              'drop': DROP % '', 'one-sided': ceiling(), 'string': STRING,
              'bare-edge': octa(**extra), 'boundary': TUBE % '', 'boundary-body': TUBE % 'bodies\n1 1 2 3 4 volume 1.4',
              'converted': octa(top='everything_quantities')}
    # A volume error that the start leaves is taken out by the step and is not in the estimate (FIX-733).
    rate = 'target_tolerance := 1e-10; approx_curv on; r; m 0; g 8; e0 := total_energy; estimate on; m 1e-6; g 1;' + show(change='total_energy-e0')
    for name, model in models.items():
        for mode in ('', 'sparse_constraints off;'):
            text = run('rate-' + name, model, mode + rate)
            estimate = float(re.findall(r'Estimated energy change:\s*(\S+)', text)[-1])
            change = shown(text)['change']
            assert estimate < 0 and change < 0, '%s: the energy does not fall: %g, estimate %g' % (name, change, estimate)
            near(name + ': energy change of a step', change/estimate, 1, 2e-3)
    # The equilibrium stays put, and the steps lead to it. Not for the one-sided model: solve moves along the normals,
    # and its vertices can also slide to a lower state; the boundary model has no settled state.
    for name in ('body', 'quantity', 'drop', 'fixed'):
        got = shown(run('end-' + name, models[name], 'r; g 5; solve;' + show(best='total_energy', status='solve_status')
                        + 'approx_curv on; g 20;' + show(after='total_energy')))
        near(name + ': equilibrium', got['after'], got['best'], 1e-6)
        start = shown(run('way-' + name, models[name], 'approx_curv on; r; g 5;' + show(first='total_energy') + 'g 150;'
                          + show(last='total_energy')))
        assert start['last'] - got['best'] < .1*(start['first'] - got['best']), '%s: energy %g to %g, equilibrium %g' % (
            name, start['first'], start['last'], got['best'])


# ---- solve with linear_metric -----------------------------------------------
def metric():
    models = {'body': octa(top=INFO), 'both': octa(top=FIXED_Q + INFO), 'drop': DROP % INFO,
              'one-sided': ceiling(INFO)}
    end = show(energy='total_energy', status='solve_status')
    for name, model in models.items():
        for how in ('', 'hessian_normal off;', 'augmented_hessian on;', 'sparse_constraints off;'):
            plain, got = (shown(run('solve-' + name, model, 'r; g 5; %s solve;' % (how + m) + end))
                          for m in ('', 'linear_metric on;'))
            near('%s, %s energy' % (name, how), got['energy'], plain['energy'], 1e-7)
            near('%s, %s status' % (name, how), got['status'], plain['status'], 0)
        settled = shown(run('ref-' + name, model, 'r; g 200; hessian; hessian; hessian;' + show(energy='total_energy')))
        solved = shown(run('solve-' + name, model, 'r; g 5; linear_metric on; solve;' + end))
        near(name + ': solve and g with hessian', solved['energy'], settled['energy'], 1e-7)
        for command in ('saddle', 'eigenprobe 1', 'ritz(1,3)', 'hessian_seek', 'lanczos 1'):
            run('command-' + name, model, 'r; g 5; linear_metric on; ' + command + ';')


# ---- attribute function in the top ------------------------------------------
def attribute():
    one = 'define edge attribute both real function { self.both := self.x+self.y }\n'
    two = 'define vertex attribute far integer function { if self.x > .5 then self.far := 7 else self.far := 3; }\n'
    test = 'foreach edge ee do printf "%.15g %.15g\\n",ee.both,ee.x+ee.y; foreach vertex vv do printf "%g %g\\n",vv.far,vv.x > .5 ? 7 : 3;'
    for name, top in (('attributes', one + two + 'parameter after = 3\n'), ('lines', one.replace('{', '{\n').replace('}', '\n}\n') + two)):
        for step, model in enumerate((octa(top=top), None)):
            if model is None:
                model = (work/(name + '.dmp')).read_text()
            text = run('%s%d' % (name, step), model, test + 'dump "%s.dmp"' % name)
            pairs = [x.split() for x in re.findall(r'(?m)^(?:Enter command: )?(-?[\d.e-]+ -?[\d.e-]+)$', text)]
            assert len(pairs) == 18, '%d values' % len(pairs)
            for a, b in pairs:
                near(name + ' value', float(a), float(b), 1e-14)
    # A mistake in the body is an error, not a crash.
    path = work/'bad.fe'
    path.write_text(octa(top='define edge attribute both real function { self.both := ) }\n'))
    p = subprocess.run([exe, '-x', '-p1', path.name], input='q\nq\n', text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       cwd=work, env=env, timeout=60)
    assert 0 < p.returncode < 10000 and 'error' in p.stdout.lower(), 'bad body: exit %d' % p.returncode


parts = dict(delete=delete, option8=option8, approx=approx, metric=metric, attribute=attribute)


def guarded(name):
    try:
        parts[name]()
        return None
    except (AssertionError, subprocess.TimeoutExpired, KeyError, IndexError, ValueError) as e:
        return '%s: %s' % (type(e).__name__, e)


names = sys.argv[2:] or list(parts)
with ThreadPoolExecutor(5) as pool:
    results = dict(zip(names, pool.map(guarded, names)))
shutil.rmtree(work, ignore_errors=True)
for name, problem in results.items():
    print('FAIL %s: %s' % (name, problem) if problem else 'PASS ' + name)
sys.exit(any(results.values()))
