"""Check sinh, cosh, asinh, acosh, atanh, tanh, asin, acos and atan2 and their derivatives in the three expression evaluators,
in compiled formulas (src/evalfast.c) and in folded literals.

py -3 scripts/inverse-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

It links scripts/power-probe.c with the objects of the same CLI build, as power-check.py does. References are closed
forms with 80 digits at the exact double argument.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from decimal import Decimal as D, getcontext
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
work = Path(tempfile.mkdtemp(prefix='evinverse'))
probe = work/('probe.exe' if os.name == 'nt' else 'probe')
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-500:])


def model(expression, start=0.5):
    return f'''space_dimension 2
string
quantity qq energy method vertex_scalar_integral
scalar_integrand: {expression}
vertices
1 {start} 0 qq
2 5 5 fixed
edges
1 1 2 tension 0
'''


def run(program, name, text, commands, **extra):
    file = work/(name + '.fe')
    file.write_text(text)
    return subprocess.run([str(program), '-p1', file.name], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=work,
                          env=dict(env, **extra), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30,
                          errors='replace').stdout


def arctan(x):
    """atan(x) for a Decimal, by halving the angle until the series is short."""
    for _ in range(12):
        x = x/(1 + (1 + x*x).sqrt())
    total = power = x
    for k in range(3, 41, 2):
        power *= -x*x
        total += power/k
    return total*2**12


# Functions of t at a common scale s. The derivatives of atan2 do not depend on s.
SCALED = {'over': 'atan2({s}*({t}),{s})', 'under': 'atan2({s},{s}*({t}))', 'both': 'atan2({s}*({t}),{s}*(1+{t}))',
          'acosh': 'acosh({s}*({t}))', 'asinh': 'asinh({s}*({t}))'}


def formula(name, inner):
    kind, _, scale = name.partition(' ')
    return SCALED[kind].format(s=scale, t=inner) if scale else f'{name}({inner})'


def scaled(name, x):
    kind, _, scale = name.partition(' ')
    if kind == 'acosh':
        s = D(float(scale))
        r = ((s*x)**2 - 1).sqrt()
        return (s*x + r).ln(), s/r, -s**3*x/r**3
    if kind == 'asinh':
        s = D(float(scale))
        r = ((s*x)**2 + 1).sqrt()
        return (s*x + r).ln(), s/r, -s**3*x/r**3
    if kind == 'both':
        q = 2*x*x + 2*x + 1
        return arctan(x/(1 + x)), 1/q, -(4*x + 2)/q**2
    q = 1 + x*x
    return (arctan(x), 1/q, -2*x/q**2) if kind == 'over' else (arctan(1/x), -1/q, 2*x/q**2)


def exact(name, text):
    """f, f' and f'' at the double nearest to text. The derivatives are None where they are infinite."""
    getcontext().prec = 80  # each thread has its own context
    x, one = D(float(text)), D(1)
    if ' ' in name:
        return scaled(name, x)
    if name in ('sinh', 'cosh'):
        s, c = (x.exp() - (-x).exp())/2, (x.exp() + (-x).exp())/2
        if abs(x) < D('1e-30'):
            s = x
        return (s, c, s) if name == 'sinh' else (c, s, c)
    if name == 'acosh':
        r = (x*x - 1).sqrt()
        return (x + r).ln(), 1/r if r else None, -x/r**3 if r else None
    if name in ('asinh', 'atanh', 'tanh') and abs(x) < D('1e-30'):  # the next terms are below 1e-60 relative
        return x, one, {'asinh': -1, 'atanh': 2, 'tanh': -2}[name]*x
    if name == 'asinh':
        r = (x*x + 1).sqrt()
        return (abs(x) + r).ln().copy_sign(x), 1/r, -x/r**3
    if name == 'atanh':
        s = (1 - x)*(1 + x)
        return ((1 + x)/(1 - x)).ln()/2, 1/s, 2*x/s**2
    if name == 'tanh':
        if abs(x) > 10**6:
            return D(1).copy_sign(x), D(0), D(0)
        c = (x.exp() + (-x).exp())/2
        t = (x.exp() - (-x).exp())/2/c
        return t, 1/c**2, -2*t/c**2
    value, s, sign = D(getattr(math, name)(float(text))), (one - x)*(one + x), 1 if name == 'asin' else -1
    return (value, sign/s.sqrt(), sign*x/(s*s.sqrt())) if s else (value, None, None)


def near(seen, wanted, terms=None):
    """terms: the size of the largest term of each number, where that is a sum that can cancel."""
    return len(seen) == len(wanted) and all(abs(a - b) <= 1e-13*t + 1e-300 for a, b, t in zip(seen, wanted, terms or map(abs, wanted)))


DOMAIN = r'ERROR (2557|2559|2490|2491|2570|2571|2572|2573|2579|2583)\b'
# Inner functions that equal x at y = 0, with their exact gradient and Hessian (xx, xy, yx, yy) there.
INNER = {'x+2*y': lambda x: ((1, 2), (0, 0, 0, 0)), 'x+x*y+y*y': lambda x: ((1, x), (0, 1, 1, 2)),
         'x+y/8': lambda x: ((1, 0.125), (0, 0, 0, 0))}  # the last for values near the end of the range


left = []


def evaluators(number, name, x, inner, fails):
    label = f'{formula(name, inner)} at x = {x}'
    wanted, terms = [], []
    if 0 not in fails:
        f, f1, f2 = exact(name, x) if abs(float(x)) <= 1 or name not in ('asin', 'acos') else (
            D(getattr(math, name)(math.copysign(1, float(x)))), None, None)
        wanted = [float(f)]
        if f1 is not None:
            g, h = INNER[inner](D(float(x)))
            wanted += [float(f1*D(v)) for v in g]
            terms = [abs(v) for v in wanted] + [float(max(abs(f2*D(g[i])*D(g[j])), abs(f1*h[2*i+j]))) for i in (0, 1) for j in (0, 1)]
            wanted += [float(f2*D(g[i])*D(g[j]) + f1*h[2*i+j]) for i in (0, 1) for j in (0, 1)]
    for mode in (0, 1, 2) if fails else range(5):
        text = run(probe, f'e{number}-{mode}', model(formula(name, inner), 2 if 'acosh' in name else 0.5),
                   ['autorecalc off', f'vertex[1].x := {x}', 'print "@@start"', 'recalc'], POWER_PROBE=str(mode))
        text = text.split('@@start')[-1]
        last = re.findall(rf'^@{mode} (.*)$', text, re.M)
        if mode in fails:
            check(not last and re.search(DOMAIN, text), f'evaluator {mode} reports an error: {label}', (last, text[-300:]))
        else:
            if last and last[-1] == 'left':  # the engine takes the tree there, which has its own check
                left.append((mode, label))
                continue
            count = (1, 3, 7, 3, 7)[mode]
            seen = [float(v) for v in last[-1].split()][:count] if last else []
            check('ERROR' not in text and near(seen, wanted[:count], terms[:count]), f'evaluator {mode}: {label}',
                  ('seen', seen, 'wanted', wanted[:count], '' if last else text[-300:]))


ALL, SLOPES = (0, 1, 2), (1, 2)
ANY = ['0', '1e-200', '1e-10', '-1e-10', '0.3', '-0.3', '0.9', '-1', '1.5', '-4', '20', '-20']
BELOW, ABOVE = '0.9999999999999999', '1.0000000000000002'  # the neighbors of 1
INSIDE = ['0', '1e-10', '-1e-10', '0.3', '-0.3', '0.5', '-0.5', '0.999', '-0.999', '0.999999999', '-0.999999999', BELOW, '-' + BELOW]
INNERS = list(INNER)[:2]
cases = [(f, x, i, ()) for f in ('asinh', 'tanh', 'sinh', 'cosh') for x in ANY for i in INNERS]
cases += [('asinh', s + x, 'x+2*y', ()) for x in ('1e5', '1e8', '1e10', '1e20', '1e100', '1e200', '1e300') for s in ('', '-')]
cases += [('tanh', s + x, 'x+2*y', ()) for x in ('300', '360', '400', '709', '710', '800', '1e10', '1e300') for s in ('', '-')]
cases += [(f, x, i, ()) for f in ('atanh', 'asin', 'acos') for x in INSIDE for i in INNERS]
OUTSIDE = [s + x for x in ('1', ABOVE, '2', '1e10') for s in ('', '-')]
cases += [('atanh', x, i, ALL) for x in OUTSIDE for i in INNERS]
cases += [(f, x, i, SLOPES) for f in ('asin', 'acos') for x in OUTSIDE for i in INNERS]  # values are clamped (doc/syntax.htm)

cases += [(f, s + x, 'x+y/8', ()) for f in ('sinh', 'cosh') for x in ('300', '708', '709', '709.5', '710', '710.4') for s in ('', '-')]
cases += [('acosh', x, 'x+2*y', ()) for x in (ABOVE, '1.0000000001', '1.001', '1.5', '2', '20', '1e5', '1e9', '1e19', '1e21', '1e100', '1e160', '1e200', '1e300')]
cases += [('acosh', '1', 'x+2*y', SLOPES)] + [('acosh', x, 'x+2*y', ALL) for x in (BELOW, '0', '-2')]
cases += [(f'acosh {s}', x, i, ()) for s in ('2', '1e10', '1e100', '1e160', '1e200', '1e300') for x in ('1', '1.7') for i in INNERS]
cases += [(f'asinh {s}', x, i, ()) for s in ('2', '1e10', '1e100', '1e160', '1e200', '1e300') for x in ('1', '1.7') for i in INNERS]
SCALES = ['1', '1e40', '1e60', '1e-40', '1e-60', '1e153', '1e-153', '1e200', '1e-200', '1e300', '1e-300']
cases += [(f'{f} {s}', x, i, ()) for f in ('over', 'under', 'both') for s in SCALES for x in ('1', '0.3', '7') for i in INNERS]


def folded():
    """A literal, folded by the parser, gives the value or the error of the closed form."""
    literals = sorted({(f, x) for f, x, i, fails in cases if f in ('asinh', 'atanh', 'tanh', 'sinh', 'cosh', 'acosh') or ' ' in f}
                      | {(f, x) for f in ('asin', 'acos') for x in INSIDE + ['1', '-1']})
    text = run(exe, 'folded', model('x'), [c for i, (f, x) in enumerate(literals)
               for c in (f'print "@{i}"', f'printf "= %.17g\\n", {formula(f, x)}')] + ['print "@end"'])
    parts = dict(re.findall(r'@(\d+)\n(.*?)(?=@)', text, re.S))
    for i, (f, x) in enumerate(literals):
        part = parts.get(str(i), '')
        seen = [float(v) for v in re.findall(r'= ([-+.\d][^\s(]*)', part)]
        if f == 'atanh' and abs(float(x)) >= 1:
            check('ERROR 8755' in part and not seen, f'literal {f}({x}) is an error', part)
        elif f == 'acosh' and float(x) < 1:
            check('ERROR 1424' in part and not seen, f'literal {f}({x}) is an error', part)
        else:
            check('ERROR' not in part and near(seen, [float(exact(f, x)[0])]), f'literal {formula(f, x)}', part)


listing = work/'objects.rsp'
listing.write_text('\n'.join('"%s"' % f.as_posix() for f in Path(arg.objects).resolve().glob('*.obj' if os.name == 'nt' else '*.o')))
built = subprocess.run([arg.cc, '-O1', '-fno-lto', '-DEVOLVER_HEADLESS', '-I', str(root/'src'), str(root/'scripts'/'power-probe.c'),
                        '@' + str(listing), '-o', str(probe), '-Wl,--wrap=eval', *(['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread'])],
                       capture_output=True, text=True, cwd=work)
if built.returncode:
    raise SystemExit('The probe build failed.\n' + built.stderr[-2000:])
with ThreadPoolExecutor(12) as pool:
    for job in [pool.submit(evaluators, i, *c) for i, c in enumerate(cases)] + [pool.submit(folded)]:
        job.result()
print(f'{len(results)} checks, {results.count(False)} failed; {len(left)} values of compiled formulas left to the tree')
raise SystemExit(not all(results))
