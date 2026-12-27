"""Check curvature attributes, frontbody, backbody and Boolean terms in the gradient and Hessian of integrands.

py -3 scripts/attribute-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

It links scripts/power-probe.c with the objects of the same CLI build, as power-check.py does. eval_all() and
eval_second() are compared with eval() and its central differences in the coordinates. An attribute is constant in
these derivatives. The CLI cases compare forces and Newton steps with models that have a number in its place, and
forces with differences of the energy.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
import tempfile

arg = argparse.ArgumentParser()
arg.add_argument('evolver')
arg.add_argument('--objects', required=True)
arg.add_argument('--cc', required=True)
arg = arg.parse_args()
root = Path(__file__).resolve().parents[1]
exe = Path(arg.evolver).resolve()
work = Path(tempfile.mkdtemp(prefix='evattribute'))
probe = work/('probe.exe' if os.name == 'nt' else 'probe')
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-300:])


def run(program, name, text, commands, **extra):
    file = work/(name + '.fe')
    file.write_text(text)
    p = subprocess.run([str(program), '-p1', file.name], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=work,
                       env=dict(env, **extra), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace')
    return p.stdout + (f'\nEXIT CODE {p.returncode}' if p.returncode else '')


def near(a, b, tolerance=1e-9):
    return abs(a - b) <= tolerance*max(1, abs(b))


def define(kind, expression, k):
    """Commands for the quantity on one element. An integrand reads names like frontbody only in a definition inside
    backquotes. Elsewhere these names are not keywords."""
    return [f'vv := `define quantity qq energy method {kind}_scalar_integral scalar_integrand: {expression};`, 1',
            f'set {kind} quantity qq where id == {k}']


RIM = '''vertices
1 0.4 0.3 0.7
2 2 0 0.1 fixed
3 0.2 2 0 fixed
4 -2 0.3 0 fixed
5 0 -2 0.2 fixed
edges
1 1 2
2 1 3
3 1 4
4 1 5
5 2 3 fixed
6 3 4 fixed
7 4 5 fixed
8 5 2 fixed
facets
1 1 5 -2 tension 0
2 2 6 -3 tension 0
3 3 7 -4 tension 0
4 4 8 -1 tension 0
'''


def film(bodies=True):
    """Facet 1 between both bodies, 2 only in front of body 1, 3 only behind body 2, 4 free. They meet in a free vertex."""
    return 'space_dimension 3\n' + RIM + ('bodies\n1 1 2\n2 -1 -3\n' if bodies else '')


def cells(bodies=True):
    """String cells 1 (body 1) and 2 (body 2). Edge 1 divides them, 2 runs along cell 1, 5 against cell 2, 8 is free."""
    return '''space_dimension 2
string
vertices
1 0.1 0.2
2 0.2 1.3
3 -1.1 1.2 fixed
4 -1.2 0.1 fixed
5 1.3 1.4 fixed
6 1.2 0.3 fixed
7 0.3 2.5 fixed
edges
1 1 2 tension 0
2 2 3 tension 0
3 3 4 tension 0
4 4 1 tension 0
5 2 5 tension 0
6 5 6 tension 0
7 6 1 tension 0
8 2 7 tension 0
faces
1 1 2 3 4
2 -1 -7 -6 -5
''' + ('bodies\n1 1\n2 2\n' if bodies else '')


def peak(extra=''):
    """A free soap film vertex with curvature."""
    return 'space_dimension 3\n' + extra + RIM


def bend(extra=''):
    """A free string vertex with curvature, at (1.5, -0.7)."""
    return 'space_dimension 2\nstring\n' + extra + '''vertices
1 1.5 -0.7
2 3 0.5 fixed
3 -1 0.2 fixed
edges
1 2 1 tension 0
2 1 3 tension 0
'''


def derivatives(name, text, setup, label, nonzero=False):
    """Both derivative evaluators against eval() and its differences, at every point where the integrand is read."""
    out = run(probe, name, text, [*setup, 'recalc'], POWER_PROBE='d')
    lines = [[float(v) for v in line.split()] for line in re.findall(r'^@d (.*)$', out, re.M)]
    bad = []
    for v in lines:
        n = 2 if len(v) == 3 + 3*2 + 2*4 else 3
        first, second = v[3:3 + 3*n], v[3 + 3*n:]
        pairs = [(v[1], v[0]), (v[2], v[0])] + [(first[i + k], first[i + 2]) for i in range(0, 3*n, 3) for k in (0, 1)]
        pairs += [(second[i], second[i + 1]) for i in range(0, 2*n*n, 2)]
        bad += [p for p in pairs if not near(*p)]
    if nonzero:  # an attribute that is always 0 would prove nothing
        bad += [] if lines and abs(lines[-1][0]) > 0.01 else ['the attribute is 0']
    check(lines and not bad and 'ERROR' not in out and 'EXIT CODE' not in out, 'derivatives of ' + label, bad[:4] or out)


def state(name, text, setup, dim, free):
    """Forces and coordinates at the start, then the coordinates after a Newton step."""
    what = [f'printf "@s %.17g\\n", vertex[{v}].{part}[{i}]' for v in free for i in range(1, dim + 1) for part in ('__force', 'x')]
    out = run(exe, name, text, [*setup, 'm 0', 'g 1', *what, 'hessian', *what[1::2]])
    return out, [float(v) for v in re.findall(r'@s ([-+.\de]+)$', out, re.M)]


def same(name, text, one, other, dim, free, label):
    (a, x), (b, y) = state(name + 'a', text, one, dim, free), state(name + 'b', text, other, dim, free)
    good = 'ERROR' not in a + b and len(x) == len(y) == 3*dim*len(free) and all(map(near, x, y))
    check(good, 'force and Newton step of ' + label, (x, y) if x and y else a)


def slope(name, text, setup, dim, vertex, label):
    """Force against differences of the energy, moving a vertex of the model itself."""
    moves = []
    for i in range(1, dim + 1):
        for sign in ('+ 1', '- 2', '+ 1'):
            moves += [f'set vertex[{vertex}] x[{i}] x[{i}] {sign}/4096', 'recalc', 'printf "@v %.17g\\n", qq.value']
    forces = [f'printf "@f %.17g\\n", vertex[{vertex}].__force[{i}]' for i in range(1, dim + 1)]
    out = run(exe, name, text, [*setup, 'm 0', 'g 1', *forces, *moves])
    force, value = ([float(v) for v in re.findall(rf'@{c} ([-+.\de]+)$', out, re.M)] for c in 'fv')
    wanted = [-(value[3*i] - value[3*i + 1])*2048 for i in range(dim)] if len(value) == 3*dim else []
    check('ERROR' not in out and len(force) == len(wanted) == dim and all(near(a, b, 1e-6) for a, b in zip(force, wanted)),
          'energy differences of ' + label, (force, wanted) if wanted else out)


def reload(name, text, setup, dim, vertex, label):
    """Value and force of a model, of its dump, and of the dump of that. The dump has the attribute in an integrand."""
    show = ['recalc', 'printf "@s %.17g\\n", qq.value', 'm 0', 'g 1',
            *(f'printf "@s %.17g\\n", vertex[{vertex}].__force[{i}]' for i in range(1, dim + 1))]
    out = [run(exe, name, text, [*setup, *show, f'dump "{name}d.fe"'])]
    for i in range(2):
        file = work/(name + 'd'*(i + 1) + '.fe')
        dump = file.read_text() if file.exists() else ''
        out.append(run(exe, name + 'd'*(i + 1), dump, [*show, f'dump "{name + "d"*(i + 2)}.fe"']))
    seen = [[float(v) for v in re.findall(r'@s ([-+.\de]+)$', o, re.M)] for o in out]
    good = len(seen[0]) == dim + 1 and any(abs(v) > 1e-6 for v in seen[0][1:]) and not re.search('ERROR|EXIT CODE', ''.join(out))
    check(good and all(len(s) == dim + 1 and all(map(near, s, seen[0])) for s in seen[1:]), 'reload of ' + label, (seen, out[1][-500:]))


def number(name, text, value, label):
    """qq.value of a datafile."""
    out = run(exe, name, text, ['recalc', 'printf "@s %.17g\\n", qq.value'])
    seen = [float(v) for v in re.findall(r'@s ([-+.\de]+)$', out, re.M)]
    check(len(seen) == 1 and near(seen[0], value) and 'ERROR' not in out, label, (value, out[-600:]))


jobs = []


def add(function, *args):
    jobs.append((function, f'm{len(jobs)}', *args))


# frontbody and backbody of each facet and edge, read off the models by hand
SIDES = ((film, 3, 'facet', [1], {1: (1, 2), 2: (1, 0), 3: (0, 2), 4: (0, 0)}),
         (cells, 2, 'edge', [1, 2], {1: (1, 2), 2: (1, 0), 5: (0, 2), 8: (0, 0)}))
for make, dim, element, free, table in SIDES:
    for k, (front, back) in table.items():
        for text in ('frontbody*x', 'backbody*x', 'x + frontbody', 'x*y - backbody*y^2', '3*frontbody*x^2 + backbody*x*y + y',
                     '(frontbody == 1)*x + (backbody == 2)*y^2', '(frontbody && x^2 + 1)*x*y'):
            label = f'{text} on {element} {k}'
            add(derivatives, make(), define(element, text, k), label)
            add(slope, make(), define(element, text, k), dim, free[-1], label)
        for text in ('frontbody*((x-1)^2 + (y+2)^2) + 5*(x^2 + y^2)', 'backbody*x*y + frontbody*y + 5*(x^2 + y^2)'):
            text += ' + 5*z^2' if dim == 3 else ''
            plain = text.replace('backbody', str(back)).replace('frontbody', str(front))
            add(same, make(), define(element, text, k), define(element, plain, k), dim, free, f'{text} on {element} {k}')
        add(derivatives, make(False), define(element, 'frontbody*x + backbody*y^2 + x*y', k), f'both sides without bodies on {element} {k}')

SQUARE = 'quantity sq info_only method sq_mean_curvature global\n'
for make, extra, names in ((peak, '', ['mean_curvature']), (bend, '', ['mean_curvature']), (peak, SQUARE, ['sqcurve'])):
    for name in names:
        for text in ('x + %s', '%s + x', '%s', '%s*x', 'x*y*%s + y', 'x^2 - %s*y^2', '(x + %s)*(y - %s)', '-%s*x + 2'):
            text = text.replace('%s', name)
            add(derivatives, make(extra), define('vertex', text, 1), f'{text} ({make.__name__})', text == name)
        dim, well = (3, '(x-1)^2 + x*y + 5*y^2 + 5*z^2') if make == peak else (2, '(x-1)^2 + x*y + 5*y^2')
        add(same, make(extra), define('vertex', f'{well} + {name}', 1), define('vertex', well, 1), dim, [1], f'{well} + {name} ({make.__name__})')

# FIX-426: a dump has these names in its integrand, and the datafile reader must take them
for make, dim, element, free, names in (
        (film, 3, 'facet', 1, ['frontbody', 'backbody', 'area', 'id', 'oid']),
        (film, 3, 'edge', 1, ['length', 'valence', 'dihedral', 'id']),
        (cells, 2, 'edge', 2, ['frontbody', 'backbody', 'length', 'id']),
        (peak, 3, 'vertex', 1, ['mean_curvature', 'valence', 'id']), (bend, 2, 'vertex', 1, ['mean_curvature', 'valence', 'id'])):
    for word in names:
        for text in ('%s*x + y^2', '(x - %s)^2 + x*y*%s'):
            text = text.replace('%s', word)
            add(reload, make(), define(element, text, 1), dim, free, f'{text} on {element} ({make.__name__})')
add(reload, peak(SQUARE), define('vertex', 'sqcurve*x + y^2', 1), 3, 1, 'sqcurve*x + y^2 on vertex (peak)')
# Such a word is no datafile keyword: a parameter or attribute of that name still wins. The vertex is at (1.5, -0.7).
for word in ('frontbody', 'mean_curvature', 'valence', 'dihedral', 'length', 'area'):
    quantity = f'quantity qq energy method vertex_scalar_integral\nscalar_integrand: {word}*x\n'
    for kind, head, value in (('parameter', f'parameter {word} = 2.5\n', ''),
                              ('attribute', f'define vertex attribute {word} real\n', f' {word} 2.5')):
        text = bend(head + quantity).replace('1 1.5 -0.7', f'1 1.5 -0.7{value} quantity qq')
        add(number, text, 3.75, f'{kind} named {word}')

# Every pair is (Boolean term, its value) at (1.5, -0.7)
BOOLEANS = [('(1 && x^2)', '1'), ('(0 && x^2)', '0'), ('(x^2 && 1)', '1'), ('(x && y)', '1'), ('(0 || x^2)', '1'), ('(1 || x^2)', '1'),
            ('(x*y || 0)', '1'), ('(x > 5 || y^2)', '1'), ('(x > 5 && y^2)', '0'), ('(x < 5 && x*y)', '1'), ('(x < 5 && (y > 0 || x*y))', '1'),
            ('(not (x && y))', '0'), ('((x && y) == 1)', '1'), ('(x && 0*y)', '0'), ('(0 || 0*x)', '0'), ('((x*y && x) || y)', '1')]
for text, plain in BOOLEANS:
    for whole in ('%s', 'x + %s', '%s*x*y', 'y^2 - 3*%s*x^2', '%s*%s + x*y'):
        one = whole.replace('%s', text)
        add(derivatives, bend(), define('vertex', one, 1), one)
        add(slope, bend(), define('vertex', one, 1), 2, 1, one)
    well = '%s*((x-1)^2 + x*y) + 3*x^2 + 2*y^2 + %s'
    add(same, bend(), *(define('vertex', well.replace('%s', t), 1) for t in (text, plain)), 2, [1], well.replace('%s', text))
add(derivatives, bend(), define('vertex', '((x && y) ? x*y : x) + y', 1), '((x && y) ? x*y : x) + y')

listing = work/'objects.rsp'
listing.write_text('\n'.join('"%s"' % f.as_posix() for f in Path(arg.objects).resolve().glob('*.obj' if os.name == 'nt' else '*.o')))
built = subprocess.run([arg.cc, '-O1', '-fno-lto', '-DEVOLVER_HEADLESS', '-I', str(root/'src'), str(root/'scripts'/'power-probe.c'),
                        '@' + str(listing), '-o', str(probe), '-Wl,--wrap=eval', *(['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread'])],
                       capture_output=True, text=True, cwd=work)
if built.returncode:
    raise SystemExit('The probe build failed.\n' + built.stderr[-2000:])
with ThreadPoolExecutor(12) as pool:
    for job in [pool.submit(*job) for job in jobs]:
        job.result()
print(f'{len(results)} checks, {results.count(False)} failed')
raise SystemExit(not all(results))
