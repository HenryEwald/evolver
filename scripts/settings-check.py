"""Check that settings survive a dump and reload, and stay with their own model.

py -3 scripts/settings-check.py <evolver CLI> [--only-phases]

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
arg.add_argument('--only-phases', action='store_true', help='FIX-606 to 609 alone, for a FLOAT128 or sanitizer build')
arg = arg.parse_args()
exe = str(Path(arg.evolver).resolve())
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


# ---- phases: every case runs in a fresh process and after a model with two phases ----
SHELL = cube[:cube.index('bodies')].replace('6  -4 -3 -2  -1', '6  -4 -3 -2  -1 constraint 1')
FILM = 'constraint 1\nformula: z = 0\n\n' + SHELL + 'bodies\n1  1 2 3 4 5 6 %s\n2  -1 -2 -3 -4 -5 -6 %s\n'
STRING = """space_dimension 2
%s
vertices
1 0 0
2 1 0
3 1 1
4 0 1
edges
1 1 2
2 2 3
3 3 4
4 4 1
faces
1 1 2 3 4 %s
2 -4 -3 -2 -1 %s
"""
TENSIONS = '2\n0 1 2.5\n1 2 1.5\n0 2 3.5\n'
FACETS = 'printf "@on=%d@\\n",sum(facet,on_constraint 1)\n'
# element with phases, its interface, numbers of the errors for: no phase file, value out of range
KINDS = {'film': ('body', 'facet', 1195, 1198), 'string': ('facet', 'edge', 1165, 1168)}


def phase_model(kind, phases=('', ''), top='phasefile "t.phase"\n'):
    if kind == 'film':
        return top + FILM % phases
    return STRING % ((top + 'string', ) + phases if kind == 'string first' else ('string\n' + top, ) + phases)


def phase_run(name, model, commands, table=TENSIONS):
    """output in a fresh process and after another model with phases"""
    d = work/re.sub(r'\W+', '_', name)
    d.mkdir()
    (d/'m.fe').write_text(model)
    (d/'t.phase').write_text(table)
    (d/'before.fe').write_text(phase_model('film', ('phase 1', 'phase 2'), 'phasefile "before.phase"\n'))
    (d/'before.phase').write_text(TENSIONS)
    return (('fresh', run('m.fe', commands, d)), ('second', run('before.fe', 'load "m.fe"\n' + commands, d))), d


def phase_edits(kind):
    owner, face, _, illegal = KINDS[kind.split()[0]]
    ask = 'printf "@p=%%d %%d %%g@\\n",%s[1].phase,%s[2].phase,%s[1].density\n' % (owner, owner, face)
    good = [('%s[1].phase := 0' % owner, '0 2 3.5'), ('%s[1].phase := 2' % owner, '2 2 1'),
            ('set %s phase 0 where id == 2' % owner, '1 0 2.5'), ('set %s phase 2' % owner, '2 2 1')]
    bad = ['%s[1].phase := 3' % owner, '%s[1].phase := -1' % owner, 'set %s phase 3 where id == 1' % owner,
           'set %s phase 2.5' % owner, 'set %s phase -0.5' % owner, 'set %s phase 1e30' % owner]
    model = phase_model(kind, ('phase 1', 'phase 2'))
    for change, value in good:
        for order, out in phase_run('606 %s good %s' % (kind, change), model, ask + change + '\n' + ask)[0]:
            check(marks(out) == [('p', '1 2 1.5'), ('p', value)] and 'ERROR' not in out,
                  'FIX-606 %s, %s, %s' % (kind, change, order), (marks(out), out[-300:]))
    for change in bad:
        for order, out in phase_run('606 %s bad %s' % (kind, change), model, change + '\n' + ask + 'recalc\n' + ask)[0]:
            check(marks(out) == [('p', '1 2 1.5')]*2 and out.count('ERROR %d: Illegal phase value' % illegal) == 1,
                  'FIX-606 %s, %s: refused, %s' % (kind, change, order), (marks(out), out[-300:]))
    # the second element is refused after the first was changed: the tensions follow the phases
    change = 'set %s phase 2*id' % owner
    for order, out in phase_run('606 %s partly' % kind, model, change + '\n' + ask + 'recalc\n' + ask)[0]:
        check(marks(out) == [('p', '2 2 1')]*2 and 'ERROR %d' % illegal in out,
              'FIX-606 %s, a list refused in the middle, %s' % (kind, order), (marks(out), out[-300:]))
    outs, d = phase_run('606 %s dump' % kind, model, '%s[1].phase := 0\ndump "a.dmp"' % owner)
    out = run('a.dmp', ask, d)
    check(marks(out) == [('p', '0 2 3.5')], 'FIX-606 %s, dump and reload' % kind, out[-300:])
    for value in (3, -1):
        for order, out in phase_run('606 %s file %d' % (kind, value), phase_model(kind, ('phase 1', 'phase %d' % value)), '')[0]:
            check('ERROR %d: Illegal phase value' % illegal in out and 'Invalid datafile' in out,
                  'FIX-606 %s, phase %d in a datafile, %s' % (kind, value, order), out[-300:])


def phase_slots():
    ask = FACETS + 'printf "@p=%d %d@\\n",facet[6].phase,body[1].phase\n'
    changes = (('facet[6].phase := 0', 1165, 1166), ('set facet phase 0', 1165, 1166), ('facet[1].phase := 1', 1165, 1166),
               ('body[1].phase := 0', 1195, None), ('set body phase 1', 1195, None))
    for top, column in (('', 1), ('phasefile "t.phase"\n', 2)):
        for change in changes:
            if not change[column]:
                continue
            name = 'FIX-607 %s, %s phase file' % (change[0], 'with a' if top else 'no')
            for order, out in phase_run(name, phase_model('film', top=top), ask + change[0] + '\n' + ask + 'recalc\n' + ask)[0]:
                got = marks(out)
                check(len(got) == 6 and got[:2]*3 == got and got[0][1] != '0' and got[1] == ('p', '0 0')
                      and 'ERROR %d' % change[column] in out, '%s, %s' % (name, order), (got, out[-300:]))
    for top, error in (('', 1195), ('phasefile "t.phase"\n', 1196)):
        model = phase_model('string', top=top) + 'bodies\n1 1\n'
        name = 'FIX-607 body phase in a string model, %s phase file' % ('with a' if top else 'no')
        for order, out in phase_run(name, model, 'body[1].phase := 1\nprintf "@p=%d@\\n",body[1].phase')[0]:
            check(marks(out) == [('p', '0')] and 'ERROR %d' % error in out, '%s, %s' % (name, order), out[-300:])
    name = 'FIX-607 phase of an edge'
    for order, out in phase_run(name, phase_model('film'), 'set edge phase 1')[0]:
        check('ERROR 5900' in out, '%s, %s' % (name, order), out[-300:])


def phase_files():
    ask = 'printf "@p=%g@\\n",facet[1].density'
    model = phase_model('film', ('phase 1', 'phase 2'))
    for label, head in (('text', 'phases\n'), ('empty', ''), ('negative', '-1\n'), ('too large', '2000000000\n')):
        for order, out in phase_run('608 ' + label, model, ask, head + ('1 2 0.5\n' if head else ''))[0]:
            check('DATAFILE ERROR 5901' in out and 'Bad phase numbers' not in out and 'Invalid datafile' in out,
                  'FIX-608 phase count, %s: refused, %s' % (label, order), out[-300:])
    for order, out in phase_run('608 row', model, ask, '2\n1 3 0.5\n')[0]:
        check('DATAFILE ERROR 1747' in out and 'Invalid datafile' in out, 'FIX-608 row outside the table, ' + order, out[-300:])
    table = 'note 1 9\n1 note 9\n1 2\n1 2 note\n// 1 2 9\n\n'
    for label, text, value in (('after', '2\n1 2 2.5\n' + table, '2.5'), ('before', '2\n' + table + '\t1  2\t2.5 oil\n', '2.5'),
                               ('alone', '2\n' + table, '1'), ('note for 0 1', '2\n0 1 2.5\nnote 1 9\n', '1')):
        for order, out in phase_run('609 ' + label, model, ask, text)[0]:
            check(marks(out) == [('p', value)], 'FIX-609 comments, %s, %s' % (label, order), out[-300:])
    for order, out in phase_run('609 pair', phase_model('film', ('phase 0', 'phase 1')), ask, '2\n0 1 2.5\nnote 1 9\n')[0]:
        check(marks(out) == [('p', '2.5')], 'FIX-609 a comment read as pair 0 1, ' + order, out[-300:])


def phase_addload():
    """ADDLOAD keeps the phases of the loaded surface"""
    ask = 'printf "@p=%d %d %g@\\n",body[1].phase,body[2].phase,facet[1].density\n'
    model = phase_model('film', ('phase 1', 'phase 2'))
    outs, d = phase_run('606 addload', model, ask)
    (d/'less.phase').write_text('1\n0 1 9\n')
    (d/'more.phase').write_text('3\n1 2 4.5\n')
    added = {'no phase file': ('', '1 2 1.5', False), 'the same phase file': ('phasefile "t.phase"\n', '1 2 1.5', False),
             'more phases': ('phasefile "more.phase"\n', '1 2 4.5', False),
             'fewer phases': ('phasefile "less.phase"\n', '1 2 1.5', True)}
    for i, (name, (top, value, refused)) in enumerate(added.items()):
        (d/('add%d.fe' % i)).write_text(top + SHELL.replace(' constraint 1', ''))
        out = run('m.fe', 'addload "add%d.fe"\nrecalc\n' % i + ask, d)
        check(marks(out) == [('p', value)] and ('ERROR 5902' in out) == refused, 'FIX-606 addload, ' + name, out[-400:])


def phases(pool):
    return [pool.submit(phase_edits, k) for k in ('film', 'string', 'string first')] + \
           [pool.submit(phase_slots), pool.submit(phase_files), pool.submit(phase_addload)]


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
        jobs = phases(pool)
        if not arg.only_phases:
            jobs += [pool.submit(trip, *c) for c in [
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
