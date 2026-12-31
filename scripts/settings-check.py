"""Check that settings survive a dump and reload, and stay with their own model.

py -3 scripts/settings-check.py <evolver CLI>

Each case sets a value, dumps, reloads the dump in a fresh process and compares
what the program reports and how the next steps move the surface. The leak check
turns settings on, loads a second model in the same process and compares its
dump with one from a fresh process.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
arg = argparse.ArgumentParser()
arg.add_argument('evolver')
exe = str(Path(arg.parse_args().evolver).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evset'))
cube = (root/'fe'/'cube.fe').read_text()
results = []


def check(ok, name, detail=''):
    results.append(bool(ok))
    print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else ': ' + str(detail)[-500:]), flush=True)


def run(model, commands, cwd, timeout=60):
    p = subprocess.run([exe, '-p1', str(model)], input=commands + '\nq\nq\n', text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, cwd=cwd, env=env, timeout=timeout, errors='replace')
    return p.stdout


def marks(text):
    return re.findall(r'@(\S+?)=(.*?)@', text)


def show(*names):
    return '\n'.join('printf "@%s=%%.17g@\\n",%s' % (n, n) for n in names) + '\n'


COORDS = 'foreach vertex vv do printf "@v%d=%.17g %.17g %.17g@\\n",vv.id,vv.x,vv.y,vv.z\n'


def same(a, b):
    """settings exactly, coordinates to 1e-12: a reload renumbers the elements, which changes the order of sums"""
    if a[0] != b[0] or not re.fullmatch(r'v\d+', a[0]):
        return a == b
    return all(abs(float(x) - float(y)) < 1e-12 for x, y in zip(a[1].split(), b[1].split(), strict=True))


def trip(name, setup, probe, wanted=(), model=cube, unwanted=()):
    """probe gives the same marked values in the first session and after a reload"""
    d = work/re.sub(r'\W+', '_', name)
    d.mkdir()
    (d/'m.fe').write_text(model)
    first = run('m.fe', setup + '\ndump "a.dmp"\n' + probe, d)
    if not (d/'a.dmp').exists():
        return check(False, name, 'no dump: ' + first)
    again = run('a.dmp', 'dump "b.dmp"\n' + probe, d)
    check('ERROR' not in first, name + ': the first session has no error', re.findall('.*ERROR.*', first))
    a, b = marks(first), marks(again)
    have = dict(a)
    check(a and all(have.get(k) == v for k, v in wanted), name + ': set', (wanted, a[:6], first[-300:]))
    differ = [(x, y) for x, y in zip(a, b) if not same(x, y)]
    check(a and len(a) == len(b) and not differ, name + ': reloaded', (len(a), len(b), differ[:3], again[-200:] if not b else ''))
    texts = [(d/n).read_text().split('\n', 3)[3] if (d/n).exists() else n for n in ('a.dmp', 'b.dmp')]
    check(texts[0] == texts[1], name + ': dumped again', [x for x in zip(*(t.split('\n') for t in texts)) if x[0] != x[1]][:2])
    bad = re.findall(r'(?m)^.*(?:ERROR|WARNING|Enter unit normal).*$', again.split('@', 1)[0])
    check(not bad, name + ': loads without an error or a question', bad)


STEP = 'g 3\n' + COORDS
FREE_PARAMETER = '''optimizing_parameter pp = 2 pscale = %s
quantity pull energy method vertex_scalar_integral
scalar_integrand: (z - pp)^2
'''


def with_top(text):
    return text + '\n' if not text else cube.replace('vertices', text + '\nvertices', 1)


def scale_case(scale):
    model = with_top('scale 0.1 fixed\n' + FREE_PARAMETER % scale)
    model = re.sub(r'(?m)^(1 +0\.0 0\.0 0\.0.*)$', r'\1 pull', model)
    trip('FIX-282 pscale %s' % scale, '', show('pp.pscale', 'pp') + 'g 3\n' + show('pp') + COORDS,
         [('pp.pscale', str(scale))], model)


def curvature():
    model = with_top('mean_curvature_integral: 3\nsquare_curvature: 7\n')
    names = show('mean_curvature_modulus', 'sq_curvature_modulus', 'total_energy')
    trip('FIX-271 both moduli', '', names, [('mean_curvature_modulus', '3'), ('sq_curvature_modulus', '7')], model)
    trip('FIX-271 mean curvature alone', '', show('mean_curvature_modulus', 'total_energy'),
         [('mean_curvature_modulus', '3')], with_top('mean_curvature_integral: 3\n'))
    d = work/'status'
    d.mkdir()
    (d/'m.fe').write_text(model)
    out = run('m.fe', 'c\ni', d)
    check('Integral mean curvature is ON, modulus 3.' in out and 'Square curvature is ON, modulus 7.' in out,
          'FIX-271 the status report gives both moduli', re.findall('.*modulus.*', out))


COLORS = '0.1 0.2 0.3 1\n0.4 0.5 0.6 1\n'


def colors():
    for label, name in (('plain', 'colors.map'), ('escaped', r'new\table "q".map'), ('long', 'n' * 140 + '.map')):
        quoted = name.replace('\\', '\\\\').replace('"', '\\"')
        for state in ('on', 'off'):
            d = work/('color_%s_%s' % (label, state))
            d.mkdir()
            (d/'m.fe').write_text(cube)
            out = run('m.fe', 'colorfile := "%s"\ncolormap %s\ndump "a.dmp"' % (quoted, state), d)
            text = (d/'a.dmp').read_text() if (d/'a.dmp').exists() else out
            line = 'colorfile := "%s"\n' % quoted
            check(line in text and ('colormap on\n' in text) == (state == 'on'),
                  'FIX-283 %s color file name is dumped, colormap %s' % (label, state), re.findall('colorfile.*', text))
            again = run('a.dmp', 'dump "b.dmp"', d)
            text = (d/'b.dmp').read_text() if (d/'b.dmp').exists() else again
            check(line in text and 'ERROR' not in again, 'FIX-283 %s color file name reloads, colormap %s' % (label, state),
                  re.findall('.*ERROR.*', again))
    # a reloaded name can point nowhere: drawing asks for another file and an empty answer draws without one
    d = work/'color_missing'
    d.mkdir()
    (d/'m.fe').write_text(cube)
    for how, reply in (('no file', ''), ('another file', 'good.map')):
        (d/'good.map').write_text(COLORS)
        try:
            out = run('m.fe', 'ps_colorflag off\nps_gridflag off\nps_crossingflag off\nps_labelflag off\ncolorfile := "gone.map"\n'
                      'colormap on\npostscript "x.ps"\n%s\nprintf "@map=%%d@\\n",(colormap)' % reply, d, 10)
        except subprocess.TimeoutExpired:
            out = 'no end after 10 s'
        check(marks(out) == [('map', '1' if reply else '0')] and (d/'x.ps').exists(),
              'FIX-283 drawing with a missing color file ends, answer: ' + how, out[-300:])
    d = work/'color_none'
    d.mkdir()
    (d/'m.fe').write_text(cube)
    run('m.fe', 'dump "a.dmp"', d)
    check('colorfile' not in (d/'a.dmp').read_text(), 'FIX-283 no color file, no line')


def metric_conversion():
    probe = 'printf "@m=%d@\\n",(metric_conversion)\n'
    for state, value, lines in (('on', '1', ['metric_conversion on']), ('off', '0', [])):
        name = 'FIX-568 metric_conversion ' + state
        trip(name, 'metric_conversion on\nmetric_conversion ' + state, probe, [('m', value)])
        d = work/re.sub(r'\W+', '_', name)
        check(re.findall('(?m)^metric_conversion .*$', (d/'a.dmp').read_text()) == lines, name + ': dumped as set')
        out = run('m.fe', 'metric_conversion %s\nload "a.dmp"\n%s' % ('off' if state == 'on' else 'on', probe), d)
        check(marks(out) == [('m', value)], name + ': reloaded after another model', out[-300:])


TOLERANCE = with_top('quantity len fixed = 12 tolerance 0.125 method edge_length global\nquantity loose info_only method edge_length global')


def tolerance():
    probe = show('len.tolerance', 'loose.tolerance')
    good = (('-= 0.0625', '0.0625'), ('-= -0.125', '0.25'), ('+= -0.0625', '0.0625'), ('+= 0.125', '0.25'),
            ('*= 0.5', '0.0625'), ('/= 0.5', '0.25'), (':= 0.5', '0.5'))
    for change, value in good:
        name = 'FIX-526 tolerance ' + change
        trip(name.replace('*', 'times').replace('/', 'over').replace('+', 'plus').replace(':', 'set'),
             'len.tolerance ' + change, probe, [('len.tolerance', value), ('loose.tolerance', '-1')], TOLERANCE)
    d = work/'tolerance'
    d.mkdir()
    (d/'m.fe').write_text(TOLERANCE)
    for i, change in enumerate(('-= 0.125', '-= 1', '+= -0.125', '*= 0', '*= -1', '/= -1', ':= 0', ':= -1', '/= 0')):
        out = run('m.fe', 'len.tolerance %s\n%sdump "%d.dmp"' % (change, probe, i), d)
        error = 'Division by zero' if change == '/= 0' else 'ERROR 2050: Tolerance must be positive'
        check(error in out and dict(marks(out)).get('len.tolerance') == '0.125',
              'FIX-526 tolerance %s: refused, the old value stays' % change, out[-300:])
        out = run('%d.dmp' % i, probe, d)
        check('ERROR' not in out and dict(marks(out)).get('len.tolerance') == '0.125',
              'FIX-526 tolerance %s: the dump reloads' % change, out[-300:])


# ---- settings of one model must not reach the next -----------------------------
TOGGLES = '''deturck pinning div_normal_curvature kraynikpopedge diffusion normal_motion conj_grad approx_curv runge_kutta
check_increase area_normalization effective_area normal_curvature boundary_curvature mean_curvature_integral sqgauss
kusner conf_edge autopop autochop dirichlet_mode sobolev_mode pop_disjoin pop_to_edge post_project
force_pos_def self_similar interp_bdry_param quiet estimate assume_oriented old_area quietgo homothety zener_drag
volgrads_every jiggle metric_conversion'''.split()
TOGGLES_OFF = 'kraynikpopvertex ribiere hessian_normal gravity hessian_quiet'.split()
VALUES = {'scale_scale': '0.5', 'total_time': '-5', 'diffusion_coeff': '0.5', 'scale_limit': '0.3', 'scale': '0.2'}


def state(d, commands):
    """what the second model reports and dumps"""
    (d/'next.fe').write_text(cube)
    ask = ''.join('printf "@%s=%%d@\\n",(%s)\n' % (t, t) for t in TOGGLES + TOGGLES_OFF)
    out = run('next.fe', commands + 'dump "s.dmp"\n' + ask + show(*VALUES) + 'g 3\n' + COORDS, d)
    dumped = (d/'s.dmp').read_text().split('\n', 3)[3] if (d/'s.dmp').exists() else 'no dump ' + out
    return marks(out), dumped, out


def leak(name, commands, fresh):
    d = work/('leak_' + re.sub(r'\W+', '_', name))
    d.mkdir()
    marked, dumped, out = state(d, commands + '\nload "next.fe"\n')
    check('ERROR' not in out, 'FIX-280 %s: the session has no error' % name, re.findall('.*ERROR.*', out))
    differ = [(x, y) for x, y in zip(fresh[0], marked) if x != y] + \
             [(x, y) for x, y in zip(fresh[1].split('\n'), dumped.split('\n')) if x != y]
    check(marked and len(marked) == len(fresh[0]) and not differ, 'FIX-280 %s stays with its model' % name,
          differ[:3] or out[-300:])


def leaks(pool):
    d = work/'fresh'
    d.mkdir()
    fresh = state(d, '')
    check(len(fresh[0]) > 40, 'a fresh process reports its state', fresh[2][-300:])
    cases = [(t, t + ' on' + ('\n3.5' if t in ('deturck', 'homothety') else '')) for t in TOGGLES]
    cases += [(t, t + ' off') for t in TOGGLES_OFF] + [(p[0] + ' value', '%s := %s' % p) for p in VALUES.items()]
    cases += [('deturck weight', 'deturck on\n3.5\ndeturck off'), ('normal change limit', 'a\n0.3')]
    cases += [('settings by variable', 'deturck_factor := 3.5\narea_normalization on\nnormal_change_limit := 0.3')]
    return [pool.submit(leak, n, c, fresh) for n, c in cases]


MOTION = 'm 0.1\n'
try:
    with ThreadPoolExecutor(8) as pool:
        jobs = [pool.submit(trip, *c) for c in [
            ('FIX-218 kraynikpopvertex off', 'kraynikpopvertex off', 'printf "@k=%d@\\n",(kraynikpopvertex)\n', [('k', '0')]),
            ('FIX-218 kraynikpopvertex on', 'kraynikpopvertex on', 'printf "@k=%d@\\n",(kraynikpopvertex)\n', [('k', '1')]),
            ('FIX-267 total_time 1234567', 'total_time := 1234567', show('total_time'), [('total_time', '1234567')]),
            ('FIX-267 total_time 1/3', 'total_time := 1/3', show('total_time'), [('total_time', '0.33333333333333331')]),
            ('FIX-267 total_time -5.25', 'total_time := -5.25', show('total_time'), [('total_time', '-5.25')]),
            ('FIX-267 total_time 0', 'total_time := 0', show('total_time'), [('total_time', '0')]),
            ('FIX-268 scale_scale 0.5', MOTION + 'r\nscale_scale := 0.5', show('scale_scale') + STEP, [('scale_scale', '0.5')]),
            ('FIX-268 scale_scale 0', MOTION + 'r\nscale_scale := 0', show('scale_scale') + STEP, [('scale_scale', '0')]),
            ('FIX-269 area normalization with a limit', MOTION + 'r\na\n0.001', show('normal_change_limit') + STEP,
             [('normal_change_limit', '0.001')]),
            ('FIX-269 area normalization alone', MOTION + 'r\na\n', show('normal_change_limit') + STEP, [('normal_change_limit', '0')]),
            ('FIX-270 diffusion off', 'diffusion_coeff := 0.5\ndiffusion off', show('diffusion_coeff') + 'printf "@d=%d@\\n",(diffusion)\n' + STEP, [('d', '0')]),
            ('FIX-270 diffusion on', 'diffusion_coeff := 0.5\ndiffusion on', show('diffusion_coeff') + 'printf "@d=%d@\\n",(diffusion)\n' + STEP, [('d', '1')]),
            ('FIX-270 diffusion on, constant 0', 'diffusion on', show('diffusion_coeff') + 'printf "@d=%d@\\n",(diffusion)\n' + STEP, [('d', '1')]),
            ('FIX-281 deturck 3.5', MOTION + 'r\ndeturck on\n3.5', show('deturck_factor') + 'printf "@d=%d@\\n",(deturck)\n' + STEP,
             [('deturck_factor', '3.5'), ('d', '1')]),
            ('FIX-281 deturck 1', MOTION + 'r\ndeturck on\n1', show('deturck_factor') + 'printf "@d=%d@\\n",(deturck)\n' + STEP,
             [('deturck_factor', '1'), ('d', '1')]),
            ('FIX-281 deturck off, weight 3.5', MOTION + 'deturck on\n3.5\ndeturck off',
             show('deturck_factor') + 'printf "@d=%d@\\n",(deturck)\n' + STEP, [('deturck_factor', '3.5'), ('d', '0')]),
        ]]
        jobs += [pool.submit(scale_case, s) for s in (0, 1, 0.5)]
        jobs += [pool.submit(curvature), pool.submit(colors),
                 pool.submit(metric_conversion), pool.submit(tolerance)]
        jobs += leaks(pool)
        for j in jobs:
            j.result()
finally:
    shutil.rmtree(work, ignore_errors=True)
print('%d checks, %d failed' % (len(results), results.count(False)))
sys.exit(not results or False in results)
