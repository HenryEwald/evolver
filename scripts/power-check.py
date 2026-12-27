"""Check powers and their first and second derivatives in the three expression evaluators.

py -3 scripts/power-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

--objects is the CMake object directory of the same CLI build. The derivative cases link scripts/power-probe.c with it
and compare eval(), eval_all() and eval_second() with 80-digit central differences, or at a zero base with exact values.
The other cases use the CLI itself.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from decimal import Decimal as D, getcontext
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
work = Path(tempfile.mkdtemp(prefix='evpower'))
probe = work/('probe.exe' if os.name == 'nt' else 'probe')
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-700:])


def model(expression, power='1', kind='energy'):
    return f'''space_dimension 2
string
parameter pw = {power}
quantity qq {kind} method vertex_scalar_integral
scalar_integrand: {expression}
vertices
1 1 1 qq
2 5 5 fixed
edges
1 1 2 tension 0
'''


def run(program, name, text, commands, **extra):
    file = work/(name + '.fe')
    file.write_text(text)
    p = subprocess.run([str(program), '-p1', file.name], input='\n'.join(commands) + '\nq\nq\n', text=True, cwd=work,
                       env=dict(env, **extra), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace')
    return p.stdout


class F:
    """Decimal with the power convention of the program: u^0 is 1, also at u = 0."""
    def __init__(self, v): self.v = v.v if isinstance(v, F) else D(v)
    def __add__(self, o): return F(self.v + F(o).v)
    def __sub__(self, o): return F(self.v - F(o).v)
    def __mul__(self, o): return F(self.v*F(o).v)
    def __neg__(self): return F(-self.v)
    def __pow__(self, o): return F(1) if F(o).v == 0 else F(self.v**F(o).v)


def reference(expression, power, x, y):
    """Value, gradient and Hessian (xx, xy, yx, yy) by central differences."""
    getcontext().prec = 80  # each thread has its own context
    source = re.sub(r'(?<![\w.])(\d+\.?\d*|\.\d+)', r"F('\1')", expression.replace('^', '**'))
    def f(a, b): return eval(source, {'F': F, 'x': F(a), 'y': F(b), 'pw': F(power)}).v
    x, y, h = D(x), D(y), D('1e-18')
    c = f(x, y)
    gx, gy = (f(x+h, y) - f(x-h, y))/(2*h), (f(x, y+h) - f(x, y-h))/(2*h)
    xx, yy = (f(x+h, y) - 2*c + f(x-h, y))/h**2, (f(x, y+h) - 2*c + f(x, y-h))/h**2
    xy = (f(x+h, y+h) - f(x+h, y-h) - f(x-h, y+h) + f(x-h, y-h))/(4*h**2)
    return [float(v) for v in (c, gx, gy, xx, xy, xy, yy)]


def near(seen, wanted, tiny):
    """tiny: compare nonzero numbers below 1 by relative error too. Differences leave an absolute error of about 1e-36."""
    return len(seen) == len(wanted) and all(abs(a - b) <= 2e-13*(abs(b) if tiny and b else max(1, abs(b)))
                                            for a, b in zip(seen, wanted))


def derivatives(number, expression, power, x, y, wanted=None, fails=()):
    """wanted: exact numbers or None for differences. fails: the evaluators that must report an error."""
    name = f'{expression}, pw = {power}, at ({x}, {y})'
    exact = wanted is not None
    if not exact:
        wanted = reference(expression, power, x, y)
    def one(mode):
        text = run(probe, f'd{number}-{mode}', model(expression), ['autorecalc off', f'vertex[1].x := {x}',
                   f'vertex[1].y := {y}', f'pw := {power}', 'print "@@start"', 'recalc'], POWER_PROBE=str(mode))
        text = text.split('@@start')[-1]
        last = re.findall(rf'^@{mode} (.*)$', text, re.M)
        seen = [float(v) for v in last[-1].split()] if last else []
        if mode in fails:
            check(not last and re.search(r'ERROR (1015|1023|1024|2005|1262|2560|2495|2574|2060|2003|2006|8751|8752)\b', text),
                  f'evaluator {mode} reports an error: {name}', (seen, text[-300:]))
        else:
            count = (1, 3, 7)[mode]
            check('ERROR' not in text and near(seen[:count], wanted[:count], exact), f'evaluator {mode}: {name}',
                  ('seen', seen[:count], 'wanted', wanted[:count], '' if last else text[-300:]))
    for mode in range(3):
        one(mode)


cases = []


def both(base, exponent, x, y, wanted=None, fails=()):
    """The same power as a literal and as a parameter set at run time."""
    cases.append((f'({base})^({exponent})', exponent, x, y, wanted, fails))
    cases.append((f'({base})^pw', exponent, x, y, wanted, fails))


ALL, SLOPES, CURVATURE = (0, 1, 2), (1, 2), (2,)
SLOPED, FLAT = 'x+2*y+x*y+3*x*x', 'x*x+x*y+3*y*y'
INTEGERS = ['-3', '-2', '-1', '0', '1', '2', '3', '5']
for exponent in INTEGERS + ['-1.5', '-0.5', '0.5', '1.5', '2.5']:
    both(SLOPED, exponent, '0.5', '0.25')
    both('x', exponent, '1', '1')
for exponent in INTEGERS:
    both(SLOPED, exponent, '0.25', '-0.75')
for exponent in ['-1.5', '0.5', '2.5']:
    both(SLOPED, exponent, '0.25', '-0.75', [], ALL)
# Zero base. SLOPED has gradient (1, 2) there, and FLAT has gradient 0 and Hessian (2, 1, 1, 6).
for exponent in ['0', '1', '2', '3', '5']:
    both(SLOPED, exponent, '0', '0')
    both(FLAT, exponent, '0', '0')
for base in (SLOPED, FLAT):
    for exponent in ['-3', '-2', '-1', '-0.5']:
        both(base, exponent, '0', '0', [], ALL)
    both(base, '0.5', '0', '0', [0], SLOPES)
    both(base, '2.5', '0', '0', [0]*7)
both(SLOPED, '1.5', '0', '0', [0]*3, CURVATURE)
both(FLAT, '1.5', '0', '0', [0]*7)
# Exponents that vary.
for expression, x, y in [('2^(x*x)', '0', '0'), ('2^(x*x)', '0.7', '0'), ('x^y', '1.3', '0.4'), ('x^y', '2', '0'),
                         ('x^y', '1', '-1'), (f'({SLOPED})^(1+x*y+x*x)', '0.5', '0.25'), ('(x+y)^(x-y)', '1', '1')]:
    cases.append((expression, '1', x, y, None, ()))
cases += [('x^(3+y)', '1', '0', '0', [0]*7, ()), ('x^(2+y)', '1', '0', '0', [0, 0, 0, 2, 0, 0, 0], ()),
          ('x^(1+y)', '1', '0', '0', [0, 1, 0], CURVATURE), (f'({FLAT})^(1+y)', '1', '0', '0', [0, 0, 0, 2, 1, 1, 6], ()),
          ('x^y', '1', '0', '0', [1], SLOPES), ('x^(y*y)', '1', '0', '0', [1, 0, 0], CURVATURE),
          ('x^(y-1)', '1', '0', '0', [], ALL), ('(x-1)^(2+y)', '1', '0', '0', [1], SLOPES),
          ('(x-1)^(2+y*y)', '1', '0', '0', [1, -2, 0], CURVATURE), ('(x-1)^(2.5+y)', '1', '0', '0', [], ALL)]
# Large exponents and tiny bases.
for exponent in ['46000', '50000', '-50000', '3000000000']:
    n = float(exponent)
    both('x', exponent, '1', '0', [1, n, 0, n*(n-1), 0, 0, 0])
both('x', '2', '1e-200', '0', [0, 2e-200, 0, 2, 0, 0, 0])
both('x', '3', '1e-120', '0', [0, 3e-240, 0, 6e-120, 0, 0, 0])


def folded():
    """A literal, folded by the parser, gives the value or the failure of the same power at run time."""
    pairs = [(b, p) for b in ('0', '2', '(-3)', 'pi') for p in ('-3', '-2', '-1', '-0.5', '0', '0.5', '1', '2', '3', '2.5')]
    commands = ['bb := 1']
    for i, (b, p) in enumerate(pairs):
        commands += [f'print "@{i}a"', f'print {b}^({p})', f'print "@{i}b"', f'bb := {b}', f'pw := {p}', 'print bb^pw']
    p = subprocess.run([str(exe), '-p1', 'folded.fe'], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=work, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace')
    parts = dict(re.findall(r'@(\d+[ab])\n(.*?)(?=@\d+[ab]\n|\Z)', p.stdout, re.S))
    for i, (b, q) in enumerate(pairs):
        base, power = {'(-3)': -3.0, 'pi': 3.141592653589793}.get(b) or float(b), float(q)
        bad = (base == 0 and power < 0) or (base < 0 and power != int(power))
        for form in 'ab':
            text = parts.get(f'{i}{form}', '')
            numbers = re.findall(r'^(?:Enter command: )*\s*([-+.\deinfa]+)\s*$', text, re.M)
            good = 'ERROR' in text and not numbers if bad else (
                'ERROR' not in text and len(numbers) == 1 and abs(float(numbers[0]) - base**power) <= 1e-13*abs(base**power))
            check(good, f'{"literal" if form == "a" else "runtime"} {b}^{q}', text)


def zeroth():
    """x^0 prints as a power, reads back and does not depend on its base."""
    text = run(exe, 'zeroth', model('(x+2*y)^0 + 3*x^(-1)'), ['print qq.value', 'dump "zeroth.dmp"'])
    again = run(exe, 'zeroth2', (work/'zeroth.dmp').read_text(), ['print qq.value'])
    check(all(re.search(r'\s4(\.0*)?\s', t) and 'ERROR' not in t for t in (text, again))
          and '(unknown)' not in (work/'zeroth.dmp').read_text(), 'x^0 is dumped and read back', text + again)


def newton():
    """hessian steps reach the known minimum: s = x+2y with s^2.5 = 2/3, and x = y."""
    text = run(exe, 'newton', model('(x+2*y)^(-1) + (x+2*y)^1.5 + (x-y)^pw', '2'),
               ['hessian_normal off', 'vertex[1].x := 0.4', 'vertex[1].y := 0.2'] + ['hessian']*8 + ['printf "@n %.17g %.17g\\n",vertex[1].x,vertex[1].y'])
    seen = [float(v) for v in re.search(r'@n (\S+) (\S+)', text).groups()]
    wanted = (2/3)**0.4/3
    check(all(abs(v - wanted) < 1e-12 for v in seen), 'Newton steps reach the minimum', (seen, wanted, text[-300:]))


(work/'folded.fe').write_text(model('x'))
listing = work/'objects.rsp'
listing.write_text('\n'.join('"%s"' % f.as_posix() for f in Path(arg.objects).resolve().glob('*.obj' if os.name == 'nt' else '*.o')))
built = subprocess.run([arg.cc, '-O1', '-fno-lto', '-DEVOLVER_HEADLESS', '-I', str(root/'src'), str(root/'scripts'/'power-probe.c'),
                        '@' + str(listing), '-o', str(probe), '-Wl,--wrap=eval', *(['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread'])],
                       capture_output=True, text=True, cwd=work)
if built.returncode:
    raise SystemExit('The probe build failed.\n' + built.stderr[-2000:])
with ThreadPoolExecutor(12) as pool:
    jobs = [pool.submit(derivatives, i, *c) for i, c in enumerate(cases)] + [pool.submit(f) for f in (folded, zeroth, newton)]
    for job in jobs:
        job.result()
print(f'{len(results)} checks, {results.count(False)} failed')
raise SystemExit(not all(results))
