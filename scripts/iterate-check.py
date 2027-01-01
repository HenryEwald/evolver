"""Check the step choice and the rollback of the g command.

py -3 scripts/iterate-check.py <evolver CLI>

One free vertex starts at x = 0 with energy (x - m)^2/(2m). Its velocity is 1, so a step of scale s ends at x = s
and the best scale is m. The rollback checks compare a rejected step with the surface before it.
The reuse checks compare EVOLVER_REUSE=off, on and check (src/reuse.c), and count the volume and energy passes left out.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='eviter'))
number = r'(-?(?:\d[\d.]*(?:e[-+]?\d+)?|inf|nan))'

PARABOLA = '''string
space_dimension 2
parameter mm = 1
quantity well energy method vertex_scalar_integral
scalar_integrand: (x-mm)^2/(2*mm)
vertices
1 0 0 well
2 5 0 fixed
3 6 0 fixed
edges
1 2 3 tension 0
'''
# A bent string, and a straight one at rest whose edges are shorter than the critical length of autopop.
STRING = '''string
space_dimension 2
vertices
1 0 0 fixed
2 1 1
3 2 0 fixed
4 0 10 fixed
5 1 10
6 2 10
7 3 10 fixed
edges
1 1 2
2 2 3
3 4 5
4 5 6
5 6 7
'''
# A bent string with a short middle edge.
SHORT = '''string
space_dimension 2
vertices
1 0 0 fixed
2 1 .3
3 1.05 .3
4 2 0 fixed
edges
1 1 2
2 2 3
3 3 4
'''
# Four facets that meet at a raised vertex.
SHEET = '''vertices
1 0 0 0 fixed
2 1 0 0 fixed
3 1 1 0 fixed
4 0 1 0 fixed
5 .5 .5 .5
edges
1 1 2 fixed
2 2 3 fixed
3 3 4 fixed
4 4 1 fixed
5 1 5
6 2 5
7 3 5
8 4 5
faces
1 1 6 -5
2 2 7 -6
3 3 8 -7
4 4 5 -8
'''
# One command per line, because the CLI splits long input lines.
STATE = "\n".join([r'printf "@{0}.t=%.17g\n",total_time', r'printf "@{0}.e=%.17g\n",total_energy',
                   r'printf "@{0}.v=%d\n",vertex_count', r'printf "@{0}.n=%d\n",edge_count',
                   r'printf "@{0}.f=%d\n",facet_count', r'printf "@{0}.scale=%.17g\n",scale',
                   r'foreach vertex vv do { printf "@{0}.x%d=%.17g\n",vv.id,vv.x }',
                   r'foreach vertex vv do { printf "@{0}.y%d=%.17g\n",vv.id,vv.y }',
                   r'foreach vertex vv do { printf "@{0}.z%d=%.17g\n",vv.id,{1} }'])


def state(name, sheet=False):
    return STATE.replace('{0}', name).replace('{1}', 'vv.z' if sheet else '0')


def run(name, model, commands):
    path = work/(name + '.fe')
    path.write_text(model)
    p = subprocess.run([exe, '-p1', str(path)], input=commands + '\nq\nq\n', text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, cwd=work, env=env, timeout=60, errors='replace')
    found = {}
    for key, value in re.findall(r'@([\w.]+)=' + number + r'\s', p.stdout):
        group, item = key.split('.')
        found.setdefault(group, {})[item] = float(value)
    return p.returncode, found, p.stdout


def same(a, b, skip=('scale',)):
    return a and b and {k: v for k, v in a.items() if k not in skip} == {k: v for k, v in b.items() if k not in skip}


def best(m, scale, limit, expected, more='', tolerance=1e-12):
    def check():
        code, s, text = run(f'best-{m}-{scale}-{limit}-{len(more)}', PARABOLA.replace('mm = 1', f'mm = {m}'),
                            f'optimize {limit}\nscale := {scale}\n{more}\ng\n' + state('a'))
        a = s.get('a', {})
        ok = code == 0 and abs(a.get('x1', 9) - expected) < tolerance and a['scale'] <= limit \
            and abs(a['e'] - (a['x1'] - m)**2/(2*m)) < 1e-14 and a['t'] == a['scale']
        return ok, f"x {a.get('x1')} scale {a.get('scale')} energy {a.get('e')}, expected x {expected}"
    return check


def normal_change():
    # The apex flattens, so every facet normal changes by more than 0.1 percent.
    code, s, text = run('normal', SHEET, 'm 0.05\na\n0.001\n' + state('a', True) + '\ng\n' + state('b', True) +
                        '\na\na\n1000\ng\n' + state('c', True))
    a, b, c = (s.get(k, {}) for k in 'abc')
    ok = code == 0 and 'Max normal change' in text and same(a, b) and c.get('t') == 0.05 and c['z5'] != a['z5']
    return ok, (code, a, b, c)


def topology(command, sheet, name, pushed):
    def check():
        # "pushed" makes the fixed step overshoot, so check_increase rejects it after an edge was marked.
        model = SHEET if sheet else STRING
        code, s, text = run(name, model, f'm {pushed}\n{command}\ncheck_increase on\n' + state('a', sheet) + '\ng\n' +
                            state('b', sheet) + '\ncheck_increase off\ng\n' + state('c', sheet))
        a, b, c = (s.get(k, {}) for k in 'abc')
        # The accepted step then does change the mesh, which shows that the rejected one had work to undo.
        ok = code == 0 and 'would have increased' in text and same(a, b) and c.get('n', a['n']) != a['n']
        return ok, (code, a, b, c, text[-300:])
    return check


def after_topology():
    code, s, text = run('after', SHORT, 'm 0.1\nautopop on\ng\n' + state('a') +
                        '\nrecalc\n' + state('b'))
    a, b = s.get('a', {}), s.get('b', {})
    ok = code == 0 and 'Autopopped' in text and a.get('n', 3) < 3 and abs(a['e'] - b['e']) < 1e-14
    return ok, (code, a, b, text[-300:])


def diffusion(how):
    """Diffusion moves the target volumes. A rejected step gives them back, an accepted one keeps them.

    A negative coefficient blows the body up, so the area grows and check_increase rejects the step."""
    def check():
        model = (root/'fe/cube.fe').read_text()
        show = r'printf "@{0}.target=%.17g\n",body[1].target' + '\n' + r'printf "@{0}.volume=%.17g\n",body[1].volume'
        code, s, text = run('diffusion' + how, model, '\n'.join([
            'convert_to_quantities' if how else '', 'g 5', 'diffusion_coeff := -0.05', 'diffusion on', 'm 1', 'check_increase on',
            show.replace('{0}', 'a'), 'g', show.replace('{0}', 'b'), 'check_increase off', 'm 0.01', 'g',
            show.replace('{0}', 'c')]))
        a, b, c = (s.get(k, {}) for k in 'abc')
        ok = code == 0 and 'would have increased' in text and a.get('target') == b.get('target') == 1 \
            and abs(a['volume'] - b['volume']) < 1e-12 and 1 < c['target'] < 1.1
        return ok, (code, a, b, c)
    return check


def jiggle(kind):
    def check():
        # At the minimum of the well any jiggle raises the energy.
        model = PARABOLA.replace('1 0 0 well', '1 1 0 well')
        code, s, text = run('jiggle-' + kind, model, 'jiggle_temperature := 0.05\n'
                            + ('m 0.01\n' if kind != 'optimizing' else '')
                            + ('check_increase on\n' if kind == 'rejected' else '')
                            + 'jiggle on\n' + state('a') + '\ng\n' + state('b') + '\nrecalc\n' + state('c'))
        a, b, c = (s.get(k, {}) for k in 'abc')
        if not (a and b and c) or code:
            return False, (code, text[-300:])
        if kind == 'rejected':
            ok = 'would have increased' in text and same(a, b)
        else:  # the jiggle stays, and the reported energy belongs to the jiggled vertex
            ok = b['x1'] != a['x1'] and b['e'] > 0 and b['e'] == c['e']
        return ok, (a, b, c)
    return check


CUBE = (root/'fe/cube.fe').read_text()
# A string around a facet of fixed area.
CELL = 'string\nspace_dimension 2\nvertices\n1 0 0\n2 2 0\n3 2 1\n4 0 1\nedges\n1 1 2\n2 2 3\n3 3 4\n4 4 1\n' \
    'faces\n1 1 2 3 4\nbodies\n1 1 volume 2.2\n'
# A fixed quantity whose integrand counts its evaluations.
COUNTING = CUBE.replace('\nvertices', """
parameter hh = 0
method_instance counter method facet_scalar_integral
scalar_integrand: `hh := hh + 1`, 0
method_instance part method facet_scalar_integral
scalar_integrand: 0.2*z^2 + z/20
quantity keep fixed = 0.5 global_method counter global_method part
vertices""", 1)
# An integrand with a variable, and then also a quantity that is a formula of another one.
VARIABLE = CUBE.replace('\nvertices', """
parameter amp = 0.2
quantity keep fixed = 0.5 method facet_scalar_integral global
scalar_integrand: amp*z^2 + z/20
vertices""", 1)
COMPOUND = VARIABLE.replace('\nvertices', '\nquantity more info_only function 2*keep.value\nvertices', 1)


# Weight, with a fixed quantity of facets; and a quantity that is the area.
HEAVY = VARIABLE.replace('\nvertices', '\ngravity_constant 2\nvertices', 1)
WEIGHTS = 'r 2\nbody[1].density := .3\nset facet density 1.5 where id < 4\nset edge density .1 where id < 4\n'
SURFACE = CUBE.replace('\nvertices', """
quantity spread info_only method facet_area global
vertices""", 1)


def reuse(name, model, commands, left_out, options=(), ahead=None):
    """left_out: the least number of volume passes left out, or 0 if there must be none.
    ahead: the same for energy passes, which are done with those of the volumes. None: any number."""
    def check():
        seen, passes, energies = [], [], []
        for mode in 'off', 'on', 'check':
            folder = work/f'reuse-{name}-{mode}'
            folder.mkdir()
            (folder/'model.fe').write_text(model)
            p = subprocess.run([exe, '-p1', *options, 'model.fe'], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=folder,
                               input=commands + '\nv\nQ\nlist topinfo\nlist vertices\nlist bodies\ndump "after.dmp"\nq\nq\n', timeout=60,
                               errors='replace', env=dict(env, EVOLVER_REUSE=mode, EVOLVER_PERF=str(folder/'perf')))
            seen.append((p.returncode, p.stdout, (folder/'after.dmp').read_text()))
            perf = (folder/'perf').read_text()
            passes.append(int(re.search(r'CONTENT_PASSES (\d+)', perf)[1]))
            energies.append(int(re.search(r'ENERGY_PASSES (\d+)', perf)[1]))
        off, on, again = passes
        saved = off - on
        ok = seen[0][0] == 0 and seen[0] == seen[1] == seen[2] and off == again and 'ERROR' not in seen[0][1] \
            and (saved >= left_out if left_out else saved == 0) and energies[0] == energies[2]
        if ahead is not None:
            with_volumes = energies[0] - energies[1]
            ok = ok and (with_volumes >= ahead if ahead else with_volumes == 0)
        return ok, (passes, energies, [a == seen[0] for a in seen], seen[2][1][-300:])
    return check


# Fixed quantities on a string: a weight of 10 on the method or on the quantity (FIX-520), and one that is met
# exactly at 0 next to one that needs several rounds (FIX-519).
WEIGHT = 'string\nspace_dimension 3\nquantity held fixed = 20.01 {} global_method edge_length {}\n' \
    'vertices\n1 0 0 0\n2 2 0 0 fixed\nedges\n1 1 2\n'
MET = '''string
space_dimension 3
quantity met fixed = {} method vertex_scalar_integral
scalar_integrand: x
quantity bent fixed = 3 method vertex_scalar_integral
scalar_integrand: x^2+y
vertices
1 0 0 0 met
2 1 0 0 bent
3 5 0 0 fixed
4 6 0 0 fixed
edges
1 3 4
'''


def cubes(*sizes):
    """Separate cubes, each body with a target of 1.01 times its volume."""
    blocks = [re.split(r'(?m)^(?:vertices|edges|faces|bodies).*$', CUBE)[1:]][0]
    v, e, f = ([line.split()[1:] for line in b.splitlines() if re.match(r'\s*\d', line)] for b in blocks[:3])
    out = [[], [], [], []]
    for n, size in enumerate(sizes):
        out[0] += [' '.join(repr(size*float(x) + 100*n*(k == 0)) for k, x in enumerate(p)) for p in v]
        out[1] += [' '.join(str(int(x) + 8*n) for x in p) for p in e]
        out[2] += [' '.join(str(int(x) + (12*n if int(x) > 0 else -12*n)) for x in p) for p in f]
        out[3].append(' '.join(str(k + 6*n) for k in range(1, 7)) + f' volume {1.01*size**3!r}')
    return '\n'.join(head + '\n' + '\n'.join(f'{i} {x}' for i, x in enumerate(rows, 1))
                     for head, rows in zip(('vertices', 'edges', 'faces', 'bodies'), out)) + '\n'


def residuals(name, model, after=''):
    """The errors in units of the tolerance at each round of a step of scale 0."""
    code, _, text = run('residual-' + name, model, 'itdebug on\nm 0\ng\nitdebug off\n' + after)
    if code or 'ERROR' in text:
        return None, text
    return [float(x) for x in re.findall(r'(?m)^Diff: ' + number, text)], text


def scales(name, models, factors):
    """The first error of each model is that of the first one times its factor."""
    def check():
        first = [(residuals(f'{name}-{i}', m)[0] or [float('nan')])[0] for i, m in enumerate(models)]
        return first[0] > 1 and all(abs(x - f*first[0]) < 1e-4*first[0] for x, f in zip(first, factors)), first
    return check


def met(target):
    def check():
        seen, text = residuals(f'met-{target}', MET.format(target),
                               'printf "@v.met=%.17g\\n",met.value\nprintf "@v.bent=%.17g\\n",bent.value\n')
        got = dict(re.findall(r'@v\.(\w+)=' + number, text))
        ok = bool(seen) and len(seen) > 2 and abs(float(got['met']) - target) < 1e-4 and abs(float(got['bent']) - 3) < 1e-3
        return ok, (seen, got)
    return check


def function_quantity():
    """A fixed function of an instance: a global instance reaches the target, one on no element has no gradient (FIX-467)."""
    text = lambda how, formula, target: CUBE.replace('\nvertices', f"""
method_instance part method facet_scalar_integral {how}
scalar_integrand: 0.2*z^2 + z/20
quantity keep fixed = {target} function {formula}
vertices""", 1)
    ends = []
    for i, (formula, target) in enumerate((('part.value', .5), ('2*part.value + part.value^2', 1.25))):
        code, found, out = run(f'function-{i}', text('global', formula, target),
                               'target_tolerance := 1e-10\nr 2\ng 5\nprintf "@a.k=%.17g\\n",keep.value')
        ends.append(code == 0 and 'ERROR' not in out and abs(found['a']['k'] - target) < 1e-8)
    unused = run('function-unused', text('', 'part.value', .5), 'r 2\ng 3')[2]
    return all(ends) and 'ERROR 3005' in unused, (ends, unused[-300:])


KEPT = '''STRING
space_dimension 2
method_instance part method edge_scalar_integral global
scalar_integrand: y
quantity keep fixed = 1 modulus 3 {0}
vertices
1 0 0 fixed
2 1 0.3
3 2 0.4
4 3 0 fixed
edges
1 1 2
2 2 3
3 3 4
'''


def sparse_function():
    """Sparse and dense function quantities give the same Newton steps beside fixed vertices (FIX-737)."""
    steps = []
    for how in ('on', 'off'):
        seen = run(f'sparse-{how}', KEPT.format('function part.value^2'),
                   f'function_quantity_sparse {how}\nm 0; hessian_normal off; g\nhessian\nhessian\n'
                   'printf "@v.x=%.17g\\n",vertex[2].x\nprintf "@v.y=%.17g\\n",vertex[2].y')[1]
        steps.append(seen.get('v', {}))
    return all(len(s) == 2 for s in steps) and all(abs(steps[0][k] - steps[1][k]) < 1e-9 for k in steps[0]), steps


def newton(name, model, before='', rounds=8):
    code, found, out = run(name, model, before + 'm 0\ng\n' + 'hessian\n'*rounds + state('a') +
                           '\nprintf "@a.k=%.17g\\n",keep.value\nprintf "@a.p=%.17g\\n",keep.pressure')
    return found.get('a', {}) if code == 0 and 'ERROR' not in out else {}


def close(a, b, tolerance):
    return bool(a) and a.keys() == b.keys() and all(abs(a[k] - b[k]) < tolerance for k in a if k != 'scale')


def function_hessian():
    """A fixed function has the matrix of the method it stands for, with multiplier and modulus (FIX-722)."""
    method = newton('kept-method', KEPT.format('method part'), rounds=5)
    same_way = [close(method, newton(f'kept-function-{i}', KEPT.format('function part.value'), how, rounds=5), 1e-12)
                for i, how in enumerate(('', 'function_quantity_sparse off\n'))]
    # A square has second derivatives of its own; both ways must reach the same symmetric string
    # (the sparse way takes more steps, FIX-737).
    square = [newton(f'kept-square-{i}', KEPT.format('function part.value^2'), 'hessian_normal off\n' + how, rounds=14)
              for i, how in enumerate(('', 'function_quantity_sparse off\n'))]
    ok = all(same_way) and close(*square, 1e-10) and abs(square[0]['y2'] - square[0]['y3']) < 1e-10 \
        and abs(square[0]['k'] - 1) < 1e-12
    return ok, (method, same_way, square)


def shared_instance():
    """A plain quantity keeps its force and matrix when a function uses the same instance (FIX-715)."""
    model = lambda second: f'''STRING
space_dimension 2
method_instance part method edge_length global
{f"method_instance {second} method edge_length global" if second != "part" else ""}
quantity plain energy method {second}
quantity func energy function part.value^2
vertices
1 0 0 fixed
2 1 0.3
3 2 0 fixed
edges
1 1 2 tension 0
2 2 3 tension 0
'''
    ends = []
    for i, second in enumerate(('part', 'other')):
        code, found, out = run(f'shared-{i}', model(second), 'm 0\ng\nprintf "@a.f=%.17g\\n",vertex[2].__force[2]\n' +
                               'm .01\ng 2\n' + state('b') + '\nhessian\nhessian\n' + state('c'))
        ends.append((found.get('a', {}).get('f'), found.get('b', {}), found.get('c', {}), code, 'ERROR' in out))
    (f1, b1, c1, *bad1), (f2, b2, c2, *bad2) = ends
    ok = not any(bad1 + bad2) and f1 is not None and abs(f1 - f2) < 1e-12 and close(b1, b2, 1e-12) and close(c1, c2, 1e-12)
    return ok, ends


def film_tension():
    """Edges of a film with a tension keep their energy when all quantities get names (FIX-729)."""
    model = '''vertices
1 0 0 0
2 1 0 0
3 0 1 0
edges
1 1 2 tension 2
2 2 3
3 3 1
faces
1 1 2 3
'''
    show = 'printf "@{}.e=%.17g\\n",total_energy\n'
    steps = ['', 'set edge tension 3 where id==2', 'unset edge tension where id==1', 'set edge tension 2 where id==1',
             'edge[1].density := 1.5', 'r', 'm .01\ng 3', 'hessian', 'refine edge where id==1']
    ends = []
    for name, first in (('numbered', ''), ('named', 'convert_to_quantities\n')):
        code, found, out = run('tension-' + name, model,
                               first + ''.join(f'{s}\n' + show.replace('{}', f's{i}') for i, s in enumerate(steps)))
        ends.append([found.get(f's{i}', {}).get('e') for i in range(len(steps))] if code == 0 and 'ERROR' not in out else [])
    ok = bool(ends[0]) and None not in ends[0] + ends[1] and ends[0][0] == 2.5 \
        and len(ends[1]) == len(steps) and all(abs(a - b) < 1e-12 for a, b in zip(*ends))
    return ok, ends


CHECKS = {
    'the matrix of a fixed function quantity (FIX-722)': function_hessian,
    'an instance shared by a function and a plain quantity (FIX-715)': shared_instance,
    'edge tension of a film after conversion (FIX-729)': film_tension,
    'each body has its own error scale (FIX-518)': scales('body', [cubes(1), cubes(10)], [1, 1]),
    'the same for two bodies of different size': scales('bodies', [cubes(1), cubes(1, 10), cubes(10, 1)], [1, 2, 2]),
    'a quantity met exactly at 0 does not stop the projection (FIX-519)': met(0),
    'the same quantity with a target that is not 0': met(.001),
    'a weight on the method counts in the error scale (FIX-520)':
        scales('weight', [WEIGHT.format('modulus 10', ''), WEIGHT.format('', 'modulus 10')], [1, 1]),
    'a fixed function of a method instance (FIX-467)': function_quantity,
    'sparse and dense function quantities agree (FIX-737)': sparse_function,
    'the best step at the limit is kept (FIX-262)': best(1, .5, 1, 1),
    'the same with a limit of 0.25': best(.25, .125, .25, .25),
    'a best step below the limit is found from below': best(.9, .5, 1, .9),
    'a best step below the limit is found from the limit': best(.6, 1, 1, .6),
    'a best step below the limit is found from just under it': best(.6, .999999, 1, .6),
    'a far smaller best step is found from the limit': best(.03, 1, 1, .03),
    'an ordinary bracket is unchanged': best(.3, .1, 1, .3),
    'a best step beyond the limit stops at the limit': best(1.5, .3, 1, 1),
    'the same when the search starts at the limit': best(1.5, 1, 1, 1),
    'the step after over-relaxation keeps the limit (FIX-263)': best(1.5, .75, 1, 1, 'scale_scale := 4'),
    'the same when the best step is at the limit': best(1, .5, 1, 1, 'scale_scale := 4'),
    'a rejected normal change restores time and shape (FIX-264)': normal_change,
    'a rejected step undoes a chop, string (FIX-265)': topology('autochop := 1; autochop on', False, 'chop', 3),
    'a rejected step undoes a chop, film (FIX-265)': topology('autochop := .8; autochop on', True, 'chopfilm', 3),
    'a rejected step undoes a pop, string (FIX-265)': topology('autopop on', False, 'pop', 3),
    'a rejected step undoes an immediate pop (FIX-265)':
        topology('autopop on; immediate_autopop on', False, 'popnow', 3),
    'a rejected step gives back diffused volume (FIX-409)': diffusion(''),
    'the same with named quantities': diffusion('quantities'),
    'the energy after a pop belongs to the new mesh': after_topology,
    'check_increase sees the jiggled energy (FIX-266)': jiggle('rejected'),
    'a fixed step reports the jiggled energy (FIX-266)': jiggle('fixed'),
    'an optimizing step keeps its jiggle': jiggle('optimizing'),
    'reuse: two volume passes less in each step': reuse('cube', CUBE, 'r 2\ng 6', 11, ahead=18),
    'reuse: with named quantities': reuse('quantities', CUBE, 'r 2\ng 6', 11, ['-q'], 18),
    'reuse: a jiggled surface is measured': reuse('jiggle', CUBE, 'r 2\njiggle_temperature := 0.05\njiggle on\ng 6', 6),
    'reuse: a popped surface is measured': reuse('pop', CUBE, 'r 2\nm .002\nautochop := .2; autochop on\nautopop on\ng 6', 6),
    'reuse: rejected steps': reuse('rejected', CUBE, 'r 2\nm 3\ncheck_increase on\ng\nm .1\ng 3', 3),
    'reuse: fixed steps with runge_kutta': reuse('kutta', CUBE, 'r 2\nm .1\nrunge_kutta on\ng 5', 5),
    'reuse: volumes far from their targets': reuse('far', CUBE, 'r 2\ng 3\nbody[1].target := 3\ng 3\nm .5\ng 3', 9),
    'reuse: coordinates written between steps': reuse('between', CUBE, 'r 2\ng 2\nvertex[1].x -= .2\ng 2\nvertex[2].x += .1\ng', 5),
    'reuse: the ideal gas model': reuse('gas', VARIABLE.replace('\nvertices', '\npressure 1\nvertices', 1), 'r 2\ng 6', 1),
    'reuse: a torus': reuse('torus', (root/'fe/twointor.fe').read_text(), 'r\ng 5', 5),
    'reuse: a formula with a variable': reuse('variable', VARIABLE, 'r 2\ng 3\namp := .22\ng 3', 6),
    'reuse: a variable that is optimized': reuse('optimized', VARIABLE.replace('parameter amp', 'optimizing_parameter amp'), 'r 2\ng 3', 1),
    'reuse: weight and densities': reuse('heavy', HEAVY, WEIGHTS + 'g 6', 11, ahead=12),
    'reuse: weight and densities with named quantities': reuse('heavyq', HEAVY, WEIGHTS + 'g 6', 11, ['-q'], 12),
    'reuse: symmetric content': reuse('symmetric', HEAVY.replace('\nvertices', '\nsymmetric_content\nvertices', 1), WEIGHTS + 'g 6', 11, ahead=12),
    'reuse: weight on both sides of a facet': reuse('bubbles', (root/'gui/fluid/templates/12-double-bubble.fe').read_text(),
        'gravity_constant := 1; gravity on; body[1].density := .3; body[2].density := .7\ng 6', 11, ahead=12),
    'reuse: other surfaces loaded in between': reuse('load', CUBE, 'r 2\ng 3\n' + 'load "model.fe"\nr\ng 3\nr\ng 3\n'*8, 60),
    'reuse: a changed command between steps': reuse('body', CUBE, 'r 2\n{ g; vertex[1].x -= .02 } 4\n{ g; set body[1] target body[1].target*1.01 } 3', 7),
    'reuse: g redefined': reuse('redefined', CUBE, "r 2\ng :::= { 'g'; vertex[1].x -= .02 }\ng 4", 4),
    'reuse: the metric of areas': reuse('norm', CUBE, 'r 2\narea_normalization on\nm .1\ng 4', 4, ahead=0),
    'reuse: an area that is reported too': reuse('spread', SURFACE, 'r 2\ng 5', 9, ahead=15),
    'reuse: none for a formula with side effects': reuse('counting', COUNTING, 'r 2\ng 5\nprint hh', 0, ahead=0),
    'reuse: none for a compound quantity': reuse('compound', COMPOUND, 'r 2\ng 5', 0, ahead=0),
    'reuse: none for strings around facets': reuse('string', CELL, 'r\ng 5', 0),
}
with ThreadPoolExecutor(8) as pool:
    results = list(pool.map(lambda c: c(), CHECKS.values()))
for name, (ok, detail) in zip(CHECKS, results):
    print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else f': {str(detail)[-700:]}'))
failed = sum(not ok for ok, _ in results)
print(f'{len(results)} checks, {failed} failed')
sys.exit(bool(failed))
