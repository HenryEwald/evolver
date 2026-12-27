"""Check idiv, imod, %, log and zero factors: a folded literal must give the value or the error of the run-time form.

py -3 scripts/constant-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

It links scripts/power-probe.c with the objects of the same CLI build, as power-check.py does. References are the
definitions in doc/syntax.htm, in double arithmetic.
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
work = Path(tempfile.mkdtemp(prefix='evconstant'))
probe = work/('probe.exe' if os.name == 'nt' else 'probe')
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-400:])


def model(expression, top=''):
    return f'''space_dimension 2
string
{top}
quantity qq energy method vertex_scalar_integral
scalar_integrand: {expression}
vertices
1 3 2 qq
2 5 5 fixed
edges
1 1 2 tension 0
'''


def run(program, name, text, commands, **extra):
    file = work/(name + '.fe')
    file.write_text(text)
    p = subprocess.run([str(program), '-p1', file.name], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=work,
                       env=dict(env, **extra), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace')
    return p.stdout + (f'\nEXIT CODE {p.returncode}' if p.returncode else '')


def exact(op, a, b):
    """The value, or None where the expression is an error."""
    if op == 'idiv':
        if int(b) == 0:
            return None
        q = abs(int(a))//abs(int(b))
        return q if (a < 0) == (b < 0) else -q
    if op == 'imod':
        return None if math.floor(b) == 0 else math.floor(a) - math.floor(math.floor(a)/math.floor(b))*math.floor(b)
    if op == '%':
        return None if b == 0 else a - math.floor(a/b)*b
    return None if b == 0 else a/b


def near(a, b):
    return abs(a - b) <= 1e-13*abs(b)


OPS = ('idiv', 'imod', '%', '/')
LEFT = ['7', '-7', '3.5', '-3.5', '3', '0', '0.5']
RIGHT = ['0', '0.5', '-0.5', '0.999', '1', '-1', '1.5', '-1.5', '2', '2.1', '-2', '-3']
# Outside the range of int, and the pair whose int division stops the processor (FIX-425).
LARGE = [('3e9', '2'), ('-2147483648', '-1'), ('7e15', '3e9'), ('-1e15', '7'), ('9007199254740991', '9007199254740990'), ('5', '-3e9'),
         ('1e18', '1e9')]
ERRORS = r'ERROR (1258|1259|1260|1261|1263|1264|2560|1425|1441|1442|1019|1020|1021|1022|2495|2577|4263|1011|1012|1013|1014|2497|2567|2574|8756|8757|8758)\b'


def forms():
    """Each operand as a literal and as a variable, and log the same way."""
    jobs = []
    for op in OPS:
        for a in LEFT:
            for b in RIGHT:
                value = exact(op, float(a), float(b))
                jobs += [(f'({p}) {op} ({q})', a, b, value) for p in (a, 'aa') for q in (b, 'bb')]
    for a in ('0', '-1', '-1e-30', '1e-300', '0.5', '1', '20', '1-1', '2-3'):
        x = eval(a)
        jobs += [(f'log({p})', a, '1', math.log(x) if x > 0 else None) for p in (a, 'aa')]
    for a, b in LARGE:
        jobs += [(f'({p}) idiv ({q})', a, b, exact('idiv', float(a), float(b))) for p in (a, 'aa') for q in (b, 'bb')]
    parts = [jobs[i::8] for i in range(8)]

    def part(k):
        commands = []
        for i, (text, a, b, value) in enumerate(parts[k]):
            commands += [f'aa := {a}', f'bb := {b}', f'print "@{i}"', f'printf "= %.17g\\n", {text}']
        out = dict(re.findall(r'@(\d+)\n(.*?)(?=@)', run(exe, f'forms{k}', model('x'), [*commands, 'print "@end"']), re.S))
        for i, (text, a, b, value) in enumerate(parts[k]):
            seen = [float(v) for v in re.findall(r'= ([-+.\dnaif][^\s(]*)', out.get(str(i), ''))]
            label = f'{text} with aa = {a}, bb = {b}'
            if value is None:
                check(re.search(ERRORS, out.get(str(i), '')) and not seen, label + ' is an error', out.get(str(i)))
            else:
                check('ERROR' not in out.get(str(i), '') and len(seen) == 1 and near(seen[0], value), label, (value, out.get(str(i))))
    return part


def evaluators(number, expression, x, y, wanted):
    """Value, gradient and Hessian (all 0) in eval(), eval_all() and eval_second()."""
    for mode in range(3):
        text = run(probe, f'e{number}-{mode}', model(expression),
                   ['autorecalc off', f'vertex[1].x := {x}', f'vertex[1].y := {y}', 'print "@@start"', 'recalc'],
                   POWER_PROBE=str(mode))
        after = text.split('@@start')[-1]  # a bad literal already fails while the datafile loads
        last = re.findall(rf'^@{mode} (.*)$', after, re.M)
        label = f'evaluator {mode}: {expression} at ({x}, {y})'
        if wanted is None:
            check(not last and re.search(ERRORS, text), label + ' is an error', (last, text[-200:]))
        else:
            count = (1, 3, 7)[mode]
            seen = [float(v) for v in last[-1].split()][:count] if last else []
            full = (list(wanted) + [0]*4)[:count]
            check('ERROR' not in after and len(seen) == count and all(map(near, seen, full)), label, (seen, full, text[-200:]))


cases = []
for op in ('idiv', 'imod', '%'):
    for a, b in ((7, 0.5), (7, 0), (7, -0.5), (7.25, 2), (-7.25, 2.5), (7.25, -3), (-3.5, 2.1), (0, 0.5), (0, 0)):
        value = exact(op, a, b)
        slopes = lambda y: (0, 0) if op != '%' else (1, -math.floor(a/b) if y else 0)
        cases.append((f'x {op} y', a, b, None if value is None else (value, *slopes(True))))
        cases.append((f'x {op} ({b})', a, 1, None if value is None else (value, *slopes(False))))
cases += [('x idiv y', float(a), float(b), (exact('idiv', float(a), float(b)), 0, 0)) for a, b in LARGE]
# A literal zero must not remove an operand that can fail, and gives zero where it does not fail.
ZERO = (0, 0, 0)
for text, bad, good in (('0/y', 0, 2), ('0/(x*y)', 0, 2), ('0/(y-1)', 1, 2), ('0*(1/y)', 0, 2), ('(x/y)*0', 0, 2), ('0*log(y)', 0, 2),
                        ('log(y)*0', -1, 2), ('0*(x % y)', 0, 2), ('0*sqrt(y)', -1, 2), ('0*(1 + y^(-1))', 0, 2), ('0*(x imod y)', 0.5, 2),
                        ('x + 0/y', 0, 2)):
    cases.append((text, 3, bad, None))
    cases.append((text, 3, good, (3, 1, 0) if text[0] == 'x' else ZERO))
cases += [(text, 3, 0, ZERO) for text in ('0*y', 'y*0', '0*(x + 2*y)', '0*sin(y)', '0/2', '0*x*y')]


def reading():
    """The same literals in a datafile: a message, no crash and no non-finite value. Good ones load."""
    bad = ['7 idiv 0', '7 idiv 0.5', '7 imod 0', '7 imod 0.5', '3 % 0', 'log(0)', 'log(-1)', '0/0', '3/0']
    good = [('7 idiv 2', 3), ('-3.5 idiv 2.1', -1), ('7 imod -0.5', 0), ('3 % 2', 1), ('log(1)', 0), ('0/5', 0)]

    def one(i, text, value):
        out = run(exe, f'r{i}', model('x', f'parameter pp = {text}'), ['printf "@p %.17g\\n", pp'])
        seen = [float(v) for v in re.findall(r'@p ([-+.\dnaif]\S*)$', out, re.M)]
        if value is None:
            check(re.search(ERRORS, out) and 'EXIT CODE' not in out and all(map(math.isfinite, seen)), f'datafile {text} is an error', out)
        else:
            check('ERROR' not in out and seen == [value], f'datafile {text}', out)
    return [(one, i, t, v) for i, (t, v) in enumerate([(t, None) for t in bad] + good)]


def printed():
    """A zero numerator survives a dump and a second load."""
    first = run(exe, 'printed', model('x + 0/y + 0*log(y)'), ['recalc', 'print qq.value', 'dump "printed.dmp"'])
    dump = (work/'printed.dmp').read_text()
    again = run(exe, 'printed2', dump, ['autorecalc off', 'print "@go"', 'vertex[1].y := 0', 'recalc']).split('@go')[-1]
    check('ERROR' not in first and re.search(r'0/y', dump.replace(' ', '')) and re.search(ERRORS, again),
          'a zero numerator is dumped and read back', first[-200:] + again)


listing = work/'objects.rsp'
listing.write_text('\n'.join('"%s"' % f.as_posix() for f in Path(arg.objects).resolve().glob('*.obj' if os.name == 'nt' else '*.o')))
built = subprocess.run([arg.cc, '-O1', '-fno-lto', '-DEVOLVER_HEADLESS', '-I', str(root/'src'), str(root/'scripts'/'power-probe.c'),
                        '@' + str(listing), '-o', str(probe), '-Wl,--wrap=eval', *(['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread'])],
                       capture_output=True, text=True, cwd=work)
if built.returncode:
    raise SystemExit('The probe build failed.\n' + built.stderr[-2000:])
with ThreadPoolExecutor(12) as pool:
    jobs = [pool.submit(evaluators, i, *c) for i, c in enumerate(cases)] + [pool.submit(printed)]
    jobs += [pool.submit(forms(), k) for k in range(8)] + [pool.submit(*job) for job in reading()]
    for job in jobs:
        job.result()
print(f'{len(results)} checks, {results.count(False)} failed')
raise SystemExit(not all(results))
