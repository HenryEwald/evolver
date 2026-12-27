"""Check incompleteEllipticF, incompleteEllipticE and their derivatives in the three expression evaluators and in folded literals.

py -3 scripts/elliptic-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

It links scripts/power-probe.c with the objects of the same CLI build, as power-check.py does. References are adaptive
Gauss-Legendre quadratures of the integrands (1 - m sin(t)^2)^(-1/2) and ^(1/2) and of their derivatives in m. No recurrence
or closed form of the program is used.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import math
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
work = Path(tempfile.mkdtemp(prefix='evelliptic'))
probe = work/('probe.exe' if os.name == 'nt' else 'probe')
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-500:])


def model(expression):
    return f'''space_dimension 2
string
quantity qq energy method vertex_scalar_integral
scalar_integrand: {expression}
vertices
1 0.5 0 qq
2 5 5 fixed
edges
1 1 2 tension 0
'''


def run(program, name, text, commands, **extra):
    file = work/(name + '.fe')
    file.write_text(text)
    try:
        return subprocess.run([str(program), '-p1', file.name], input='\n'.join([*commands, 'q', 'q', '']), text=True,
                              cwd=work, env=dict(env, **extra), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30,
                              errors='replace').stdout
    except subprocess.TimeoutExpired:
        return 'ERROR: timeout'


def gauss(n):
    """Nodes and weights on [-1, 1], from Newton steps on the Legendre polynomial."""
    rule = []
    for k in range(n):
        x = math.cos(math.pi*(k + 0.75)/(n + 0.5))
        for _ in range(50):
            p, q = 1.0, 0.0
            for j in range(n):
                p, q = ((2*j + 1)*x*p - j*q)/(j + 1), p
            slope = n*(x*p - q)/(x*x - 1)
            x -= p/slope
        rule.append((x, 2/((1 - x*x)*slope*slope)))
    return rule


RULE = gauss(20)


def integral(f, end):
    """The integral of f from 0 to end: bisect until both halves agree with the whole panel."""
    def panel(a, b):
        return (b - a)/2*math.fsum(w*f((a + b)/2 + (b - a)/2*x) for x, w in RULE)
    parts, todo = [], [(0.0, end, panel(0.0, end))]
    while todo:
        a, b, whole = todo.pop()
        c = (a + b)/2
        left, right = panel(a, c), panel(c, b)
        if abs(left + right - whole) <= 2e-15*abs(whole) or abs(b - a) < 1e-6*abs(end):
            parts += [left, right]
        else:
            todo += [(a, c, left), (c, b, right)]
    return math.fsum(parts)


def reference(name, phi, m, slopes=True):
    """The value, phi and m slopes, and the second derivatives phi phi, phi m, m m. The m slopes are 0 without slopes."""
    def d2(t):
        return math.cos(t)**2 + (1 - m)*math.sin(t)**2
    s, c, z = math.sin(phi), math.cos(phi), d2(phi)
    if name == 'F':
        k = [lambda t: d2(t)**-0.5, lambda t: math.sin(t)**2*d2(t)**-1.5/2, lambda t: 0.75*math.sin(t)**4*d2(t)**-2.5]
        slope, turn = z**-0.5, m*s*c*z**-1.5
    else:
        k = [lambda t: d2(t)**0.5, lambda t: -math.sin(t)**2*d2(t)**-0.5/2, lambda t: -math.sin(t)**4*d2(t)**-1.5/4]
        slope, turn = z**0.5, -m*s*c*z**-0.5
    f, fm, fmm = (integral(g, phi) if slopes or g is k[0] else 0 for g in k)
    return f, slope, fm, turn, k[1](phi), fmm


def near(seen, wanted, phi):
    """The last number may lose digits to cancellation: its bound is 1e-10, the others have 1e-12."""
    limits = [1e-12]*3 + [1e-10]*4
    return len(seen) == len(wanted) and all(abs(a - b) <= e*(abs(b) + min(1, abs(phi))) + 1e-15
                                            for a, b, e in zip(seen, wanted, limits))


# (phi, m) as functions of the coordinates, with their exact gradients and Hessians (xx, xy, yy).
PLAIN, MIXED, ONLYPHI = 'x,y', 'x+x*y,y+x*x', 'x,1'
INNER = {PLAIN: lambda x, y: ((x, y), ((1, 0), (0, 0, 0)), ((0, 1), (0, 0, 0))),
         MIXED: lambda x, y: ((x + x*y, y + x*x), ((1 + y, x), (0, 1, 0)), ((2*x, 1), (2, 0, 0))),
         ONLYPHI: lambda x, y: ((x, 1.0), ((1, 0), (0, 0, 0)), ((0, 0), (0, 0, 0)))}
DOMAIN = {'F': r'ERROR (2425|8759)\b', 'E': r'ERROR (2663|3039|8759|8771)\b'}


def evaluators(number, name, x, y, inner, fails):
    label = f'incompleteElliptic{name}({inner}) at x = {x}, y = {y}'
    (phi, m), (p, ph), (q, qh) = INNER[inner](float(x), float(y))
    wanted = []
    if not fails:
        f, fp, fm, fpp, fpm, fmm = reference(name, phi, m, inner != ONLYPHI)
        wanted = [f] + [fp*p[i] + fm*q[i] for i in (0, 1)]
        h = [fpp*p[i]*p[j] + fpm*(p[i]*q[j] + p[j]*q[i]) + fmm*q[i]*q[j] + fp*ph[i+j] + fm*qh[i+j]
             for i, j in ((0, 0), (0, 1), (1, 1))]
        wanted += [h[0], h[1], h[1], h[2]]
    for mode in range(3):
        text = run(probe, f'e{number}-{mode}', model(f'incompleteElliptic{name}({inner})'),
                   ['autorecalc off', f'vertex[1].x := {x}', f'vertex[1].y := {y}', 'print "@@start"', 'recalc'],
                   POWER_PROBE=str(mode))
        text = text.split('@@start')[-1]
        last = re.findall(rf'^@{mode} (.*)$', text, re.M)
        if fails:
            check(not last and re.search(DOMAIN[name], text), f'evaluator {mode} reports an error: {label}', (last, text[-300:]))
        else:
            count = (1, 3, 7)[mode]
            seen = [float(v) for v in last[-1].split()][:count] if last else []
            check('ERROR' not in text and near(seen, wanted[:count], phi), f'evaluator {mode}: {label}',
                  ('seen', seen, 'wanted', wanted[:count], '' if last else text[-300:]))


Q = repr(math.pi/4)
SMALL = ['1e-300', '1e-20', '1e-12', '1e-8', '1e-6', '2.9e-6', '3.1e-6', '1e-5', '1e-4', '1e-3']
INSIDE = ['0', '0.01', '0.1', '0.3', '0.5', '0.7', '0.9', '0.99', '0.999']
NEGATIVE = ['-0.01', '-0.5', '-1', '-4', '-100', '-1e4']
ONE = ['0.99999', '0.999999', '0.99999999', '0.9999999999999999', '1', '1.0000000000000002', '1.00000001', '1.000001', '1.00001']
AMPLITUDES = ['0', '1e-5', '0.1', '0.5', Q, '1.2', '1.5']
cases = [('F', s + p, m, PLAIN, False) for p in AMPLITUDES for s in ('', '-') for m in INSIDE + ONE + ['-1', '-100']]
cases += [('F', s + p, m, PLAIN, False) for p in (Q, '1.5') for s in ('', '-') for m in SMALL + ['-' + v for v in SMALL]]
cases += [('F', p, m, PLAIN, False) for p in ('0.5', '-1.5') for m in NEGATIVE]
cases += [('F', s + p, m, PLAIN, False) for p in ('1.5707963267948966', '1.6', '2', '3.141592653589793', '5', '10', '40')
          for s in ('', '-') for m in ('0', '1e-8', '-1e-8', '0.5', '0.99', '-3')]
cases += [('F', s + p, m, PLAIN, False) for s in ('', '-') for p, m in
          (('0.1', '1.5'), (Q, '1.5'), (Q, '1.99'), ('0.5', '4'), ('0.52', '4'), ('0.3', '9'), ('0.09', '100'), ('1e-4', '1e6'))]
cases += [('F', x, y, MIXED, False) for x, y in (('0.6', '0.2'), ('-0.6', '0.2'), ('0.5', '-0.25'), ('-0.5', '-0.25'), ('0.8', '0.5'))]
# E has the same domain, except that its value and phi slope stay finite for m = 1.
cases += [('E', *c[1:]) for c in cases]
cases += [('E', s + p, m, PLAIN, False) for s in ('', '-') for p, m in (('9.9e-5', '1e6'), ('1.55', '0.95'), ('1e-8', '0.5'), ('1e-4', '-1e4'))]
cases += [('E', s + p, '0', ONLYPHI, False) for s in ('', '-') for p in ('0.5', '1.5', '1.6', '2', '3', '3.2', '5', '10', '40')]
# Outside the domain: m sin(phi)^2 > 1 at the end or on the way there, and the pole of m = 1.
cases += [('F', s + p, m, PLAIN, True) for s in ('', '-') for p, m in
          ((Q, '4'), (Q, '2.001'), ('0.53', '4'), ('1.5', '1.01'), ('1.5707963267948966', '1.5'), ('0.01', '1e6'),
           ('3.1', '4'), ('3.141592653589793', '4'), ('3.3', '4'), ('6.3', '1.1'), ('1.6', '1'), ('3.141592653589793', '1'), ('7', '1'))]
cases += [('E', *c[1:]) for c in cases if c[0] == 'F' and c[4] and c[2] != '1']
STEEP = [(s + p, '1') for s in ('', '-') for p in ('1.6', '3.141592653589793', '7')]


def folded():
    """A literal, folded by the parser, gives the value or the error."""
    literals = sorted({c for c in cases if c[3] == PLAIN} | {('E', *c, PLAIN, False) for c in STEEP})
    text = run(exe, 'folded', model('x'), [c for i, (f, x, y, inner, fails) in enumerate(literals)
               for c in (f'print "@{i}"', f'printf "= %.17g\\n", incompleteElliptic{f}({x},{y})')] + ['print "@end"'])
    parts = dict(re.findall(r'@(\d+)\n(.*?)(?=@)', text, re.S))
    for i, (f, x, y, inner, fails) in enumerate(literals):
        part, phi = parts.get(str(i), ''), float(x)
        seen = [float(v) for v in re.findall(r'= ([-+.\d][^\s(]*)', part)]
        if fails:
            check(re.search(DOMAIN[f], part) and not seen, f'literal {f}({x},{y}) is an error', part)
        else:
            check('ERROR' not in part and near(seen, [reference(f, phi, float(y), False)[0]], phi), f'literal {f}({x},{y})', part)


def steep():
    """For m = 1 and |phi| > pi/2 the m derivatives of E are infinite, so they must be an error, but only if m varies."""
    for number, (x, y) in enumerate(STEEP):
        for mode in (1, 2):
            text = run(probe, f'steep{number}-{mode}', model('incompleteEllipticE(x,y)'),
                       ['autorecalc off', f'vertex[1].x := {x}', f'vertex[1].y := {y}', 'print "@@start"', 'recalc'],
                       POWER_PROBE=str(mode)).split('@@start')[-1]
            check('ERROR 8771' in text and not re.search(rf'^@{mode} ', text, re.M), f'evaluator {mode}: E({x},{y})', text[-300:])


def edge():
    """Where m*sin(phi)^2 is 1 the value is K(1/m)/sqrt(m) and the slopes are infinite, so they must be an error."""
    for number, x in enumerate(('0.5235987755982988', '-0.5235987755982988')):
        for mode in range(3):
            text = run(probe, f'edge{number}-{mode}', model('incompleteEllipticF(x,y)'),
                       ['autorecalc off', f'vertex[1].x := {x}', 'vertex[1].y := 4', 'print "@@start"', 'recalc'],
                       POWER_PROBE=str(mode)).split('@@start')[-1]
            last = re.findall(rf'^@{mode} (.*)$', text, re.M)
            if mode:
                check(re.search(DOMAIN['F'], text) or last and not re.search('nan|inf', last[-1], re.I),
                      f'evaluator {mode} at the edge, x = {x}', text[-300:])
            else:
                wanted = math.copysign(integral(lambda t: (1 - math.sin(t)**2/4)**-0.5, math.pi/2)/2, float(x))
                seen = float(last[-1].split()[0]) if last else math.nan
                check(abs(seen - wanted) < 1e-7, f'value at the edge, x = {x}', (seen, wanted))


listing = work/'objects.rsp'
listing.write_text('\n'.join('"%s"' % f.as_posix() for f in Path(arg.objects).resolve().glob('*.obj' if os.name == 'nt' else '*.o')))
built = subprocess.run([arg.cc, '-O1', '-fno-lto', '-DEVOLVER_HEADLESS', '-I', str(root/'src'), str(root/'scripts'/'power-probe.c'),
                        '@' + str(listing), '-o', str(probe), '-Wl,--wrap=eval', *(['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread'])],
                       capture_output=True, text=True, cwd=work)
if built.returncode:
    raise SystemExit('The probe build failed.\n' + built.stderr[-2000:])
with ThreadPoolExecutor(12) as pool:
    for job in [pool.submit(evaluators, i, *c) for i, c in enumerate(cases)] + [pool.submit(folded), pool.submit(edge), pool.submit(steep)]:
        job.result()
print(f'{len(results)} checks, {results.count(False)} failed')
raise SystemExit(not all(results))
