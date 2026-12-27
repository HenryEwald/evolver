"""Check the gap energy of convex constraints: gradient, Hessian, and the built-in against the converted form.

py -3 scripts/gap-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

--objects is the CMake object directory of the same CLI build. scripts/gap-probe.c is linked with it and compares
gap_edge() with fourth-order differences on random edges of seven walls. Takes two seconds.

  walls      Hessian against differences of the gradient (1e-6 of the largest entry), gradient against those of the energy
  along      edges on straight lines of the wall, where s.g is only roundoff: the Hessian on the wall, against differences of
             the energy there, must be the one of the minimum
  seam       a wall whose curvature jumps at a vertex must not give huge entries
  models     a liquid plug between two disks in a tube: the eigenvalues and the end of eight hessian steps must agree with those
             after convert_to_quantities, and hessian must not convert; without the liquid also with hessian_diff
  refused    convex boundaries and the quadratic model still raise error 1604
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import math
import os
from pathlib import Path
import random
import re
import subprocess
import tempfile

arg = argparse.ArgumentParser()
arg.add_argument('evolver')
arg.add_argument('--objects', required=True)
arg.add_argument('--cc', required=True)
arg = arg.parse_args()
root = Path(__file__).resolve().parents[1]
work = Path(tempfile.mkdtemp(prefix='evgap'))
exe = str(Path(arg.evolver).resolve())
probe = work/('probe.exe' if os.name == 'nt' else 'probe')
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-900:])


def run(program, name, text, commands, options=()):
    path = work/(name + '.fe')
    path.write_text(text)
    p = subprocess.run([str(program), '-p1', *options, str(path)], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=work,
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120, errors='replace')
    return p.stdout


listing = work/'objects.rsp'
listing.write_text('\n'.join('"%s"' % f.as_posix() for f in Path(arg.objects).resolve().glob('*.obj' if os.name == 'nt' else '*.o')))
defines = re.search(r'^C_DEFINES = (.*)$', (Path(arg.objects)/'flags.make').read_text(), re.M).group(1).split()
built = subprocess.run([arg.cc, '-O1', '-fno-lto', *defines, '-I', str(root/'src'), str(root/'scripts'/'gap-probe.c'),
                        '@' + str(listing), '-o', str(probe), '-Wl,--wrap=do_dump',
                        *(['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread'])], capture_output=True, text=True, cwd=work)
if built.returncode:
    raise SystemExit('The probe build failed.\n' + built.stderr[-2000:])

rng = random.Random(18)


def torus(u, v):
    return ((2 + .7*math.cos(v))*math.cos(u), (2 + .7*math.cos(v))*math.sin(u), .7*math.sin(v))


def spherical(u, v):
    return math.cos(u)*math.sin(v), math.sin(u)*math.sin(v), math.cos(v)


# formula, point on the wall, and whether edges with equal first parameter are along the wall
WALLS = {
    'cylinder': ('x^2 + y^2 = 1', lambda u, v: (math.cos(u), math.sin(u), v), True),
    'sphere': ('x^2 + y^2 + z^2 = 1', spherical, False),
    'ellipse': ('x^2/2.25 + y^2/0.49 = 1', lambda u, v: (1.5*math.cos(u), .7*math.sin(u), v), True),
    'cone': ('x^2 + y^2 = (z+1)^2/4', lambda u, v: ((v+1)/2*math.cos(u), (v+1)/2*math.sin(u), v), True),
    'torus': ('(x^2 + y^2 + z^2 + 3.51)^2 = 16*(x^2 + y^2)', torus, False),
    'root': ('0.8*(1 - sqrt((x/1.2)^2 + (y/0.8)^2 + 1e-24)) = 0', lambda u, v: (1.2*math.cos(u), .8*math.sin(u), v), True),
    'rootcone': ('sqrt(x^2 + y^2) = (z+1)/2', lambda u, v: ((v+1)/2*math.cos(u), (v+1)/2*math.sin(u), v), True)}


def edges_file(formula, pairs, gap=1.3, name='1', extra=''):
    text = f'{extra}\ngap_constant {gap}\nconstraint {name} convex\nformula: {formula}\nvertices\n'
    for i, p in enumerate(q for pair in pairs for q in pair):
        text += f'{i+1} {p[0]:.17g} {p[1]:.17g} {p[2]:.17g} constraint {name}\n'
    return text + 'edges\n' + ''.join(f'{i+1} {2*i+1} {2*i+2} constraint {name}\n' for i in range(len(pairs)))


def probed(name, text):
    out = run(probe, name, text, ['dump "@@gap"'])
    found = re.search(r'@gap (.*)', out)
    if not found:
        check(False, f'{name} runs', out)
        return None
    keys = 'plain along gradient hessian symmetry wall low same largest seams'.split()
    return dict(zip(keys, map(float, found.group(1).split())))


def wall(name):
    formula, point, straight = WALLS[name]
    pairs = []
    for i in range(200):
        u, v = rng.uniform(0, 6.28), rng.uniform(.6, 2.4)
        size = 10**rng.uniform(-2.5, -.3)
        turn = rng.uniform(0, 6.28)
        pairs.append((point(u, v), point(u + size*math.cos(turn), v + size*math.sin(turn))))
    if straight:
        for i in range(60):
            u, v = rng.uniform(0, 6.28), rng.uniform(.6, 1.5)
            pairs.append((point(u, v), point(u, v + rng.uniform(.05, .8))))
    return name, straight, edges_file(formula, pairs)


def judge_wall(case):
    name, straight, text = case
    r = probed(name, text)
    if r:
        check(r['plain'] >= 60, f'{name}: edges compared', r)
        check(r['gradient'] < 1e-6, f'{name}: gradient', r)
        check(r['hessian'] < 1e-6, f'{name}: Hessian', r)
        check(r['symmetry'] < 1e-10, f'{name}: symmetry', r)
        check(r['same'] < 1e-16, f'{name}: built-in energy and force', r)
        if straight:
            check(r['along'] >= 60 and r['wall'] < 1e-6 and r['low'] > -1e-9, f'{name}: edges along the wall', r)
        print(f"{name:9} {int(r['plain'])} edges, gradient {r['gradient']:.1e}, Hessian {r['hessian']:.1e}; "
              f"{int(r['along'])} along the wall, {r['wall']:.1e}")


def special():
    pair = [((1, 0, 0), (math.cos(.4), math.sin(.4), .2))]
    r = probed('zero', edges_file('x^2 + y^2 = 1', pair, gap=0))
    check(r and r['largest'] == 0, 'gap_constant 0 gives no Hessian', r)
    r = probed('point', edges_file('x^2 + y^2 = 1', [((1, 0, 0), (1, 0, 0))]))
    check(r and r['largest'] == 0 and r['same'] == 0, 'an edge of no length', r)
    # Flat for |x| < 1, round outside; each edge has an end on the seam at x = 1.
    formula = '(abs(x) < 1 ? y^2 : (abs(x)-1)^2 + y^2) = 1'
    pairs = [((1, 1, 0), (1 + math.sin(a), math.cos(a), .1)) for a in (.1, .3, .6)]
    r = probed('seam', edges_file(formula, pairs, name='seam'))
    check(r and r['seams'] == 0 and r['plain'] == 3, 'curvature that jumps at a vertex', r)


TUBES = {
    'round': ('x^2 + y^2 = 1', 1, 1),
    'elliptic': ('0.8*(1 - sqrt((x/1.2)^2 + (y/0.8)^2 + 1e-24)) = 0', 1.2, .8)}


def tube(shape, sides=12, content=True, body=True):
    """Two disks across a tube, with the liquid between them; the wall is not meshed."""
    formula, a, b = TUBES[shape]
    text = f'gap_constant 2\nconstraint 1 convex\nformula: {formula}\n'
    if content:
        text += 'content:\nc1: -z*y/2 + 0.02*x^2*z^2\nc2: z*x/2\nc3: 0\n'
    text += 'vertices\n'
    for k in range(2):
        text += f'{k*(sides+1)+1} .1 0 {1.1*k} fixed\n'
        for i in range(sides):
            t = 2*math.pi*(i + .2*(i % 2))/sides
            text += f'{k*(sides+1)+i+2} {a*math.cos(t):.17g} {b*math.sin(t):.17g} {k + .05*math.sin(3*t + k):.17g} constraint 1\n'
    text += 'edges\n'
    for k in range(2):
        for i in range(sides):
            c, e = k*(sides+1)+1, k*2*sides
            text += f'{e+i+1} {c+1+i} {c+1+(i+1) % sides} constraint 1\n{e+sides+i+1} {c} {c+1+i}\n'
    text += 'faces\n'
    for k in range(2):
        for i in range(sides):
            e = k*2*sides
            rim, one, two = e+i+1, e+sides+i+1, e+sides+(i+1) % sides+1
            text += f'{k*sides+i+1} ' + (f'{one} {rim} -{two}' if k else f'{two} -{rim} -{one}') + '\n'
    if not body:
        return text
    return text + 'bodies\n1 ' + ' '.join(str(i+1) for i in range(2*sides)) + ' volume 3\n'


VALUES = ['printf "@e %.15g\\n",total_energy']


def numbers(out, key):
    return [float(v) for v in re.findall(rf'@{key} (\S+)', out)]


def spectrum(out):
    return [float(v) for v in re.findall(r'^ *\d+\. +(-?\d\S*)$', out, re.M)]


def models(shape, content, normal):
    name = f'{shape}{int(content)}{normal}'
    text = tube(shape, content=content)
    # The step of size 0 sets the pressure for the present shape.
    start = [f'hessian_normal {normal}', 'g 5', 'm 0', 'g', 'recalc', 'g']
    end = ['ritz(-1000,12)']
    if normal == 'on':
        end += ['g 10'] + ['hessian']*8 + VALUES
    plain = run(exe, name + 'a', text, [*start, *end])
    moved = run(exe, name + 'b', text, [*start, 'convert_to_quantities', *end])
    check('ERROR' not in plain + moved, f'{name}: no error', re.findall(r'ERROR.*', plain + moved))
    check('Converting' not in plain and 'Converting' in moved, f'{name}: hessian does not convert', plain)
    a, b = spectrum(plain), spectrum(moved)
    size = max(map(abs, a or [1]))
    check(len(a) == 12 and len(b) == 12 and max(abs(p-q) for p, q in zip(a, b)) < 1e-8*size, f'{name}: eigenvalues after conversion', (a, b))
    if normal == 'on':  # single steps are projected to the volume in different ways, so compare where they end
        p, q = numbers(plain, 'e'), numbers(moved, 'e')
        steps = [float(v) for v in re.findall(r'1\. +area: .*energy: +(\S+)\s*$', plain, re.M)]
        check(p and q and abs(p[0]-q[0]) < 1e-10*abs(p[0]), f'{name}: energy after hessian steps', (p, q))
        check(len(steps) >= 8 and abs(steps[-1]-steps[-3]) < 1e-11, f'{name}: hessian steps converge', steps)


def differences(shape, normal):
    """hessian_diff cannot do fixed volumes, so this is only area and gap energy."""
    name = f'{shape}-diff-{normal}'
    text = tube(shape, content=False, body=False)
    start = [f'hessian_normal {normal}', 'g 3']
    outs = [run(exe, name + str(i), text, [*start, *more, 'ritz(-1000,12)']) for i, more in enumerate([[], ['hessian_diff on']])]
    a, b = map(spectrum, outs)
    check('ERROR' not in ''.join(outs) and len(a) == 12 and len(b) == 12 and
          max(abs(p-q) for p, q in zip(a, b)) < 1e-4*max(map(abs, a)), f'{name}: eigenvalues of hessian_diff', (a, b, outs[1]))


BOUNDARY = '''gap_constant 1
boundary 1 parameters 1 convex
x1: cos(p1)
x2: sin(p1)
x3: 0
vertices
1 0 boundary 1
2 2 boundary 1
3 4 boundary 1
edges
1 1 2 boundary 1
2 2 3 boundary 1
3 3 1 boundary 1
faces
1 1 2 3
'''


def refused():
    for name, text, before in ('boundary', BOUNDARY, []), ('quadratic', tube('round', content=False), ['quadratic']):
        out = run(exe, name, text, [*before, 'hessian'])
        check('ERROR 1604' in out and 'Converting' not in out, f'{name}: refused before converting', out)


with ThreadPoolExecutor(8) as pool:
    jobs = [pool.submit(judge_wall, wall(name)) for name in WALLS] + [pool.submit(special), pool.submit(refused)]
    jobs += [pool.submit(models, s, c, n) for s in TUBES for c in (False, True) for n in ('on', 'off')]
    jobs += [pool.submit(differences, s, n) for s in TUBES for n in ('on', 'off')]
    for job in jobs:
        job.result()
print(f'{sum(results)} of {len(results)} checks passed')
raise SystemExit(0 if all(results) else 1)
