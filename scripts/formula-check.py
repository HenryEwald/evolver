"""Compare compiled formulas (src/evalfast.c) with eval(), eval_all() and eval_second().

py -3 scripts/formula-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

--objects is the CMake object directory of the same CLI build. scripts/formula-probe.c is linked with it and runs each
formula through ef_run() and eval() at the same points: a grid of zero, negative, huge and tiny arguments, points of
moderate size, and vertices of the model.

  random     formulas built from every supported operation; the values must be the same bits, except with
             run-time powers (products here, pow() in the tree) and roots (the compiler uses two versions)
  refused    formulas with anything else must not compile
  models     every constraint, boundary and method formula of the rows in scripts/perf/models.csv

Values must agree to 1e-14 of the largest term, and where eval() raises an error ef_run() must return 0. First derivatives
must agree with eval_all() to 1e-13 of the largest term of the chain rule, with the same rule for errors, and so must second
derivatives with eval_second(). Random formulas may be too large for second derivatives, model formulas not. The tape with
derivatives of the wetting integrand of the plug may have at most 2.5 times the instructions of the one for values; it then
takes less than twice as long, as the root and the quotients are in the values. --list prints the
model formulas that do not compile, with the node that is not supported, and the instructions of each tape; with
EVOLVER_FORMULA_TIME set also the ns for one run of the three tapes, eval(), eval_all() and eval_second().
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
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
arg.add_argument('--seed', type=int, default=1)
arg.add_argument('--files', type=int, default=16, help='files of random formulas, 150 formulas each')
arg.add_argument('--list', action='store_true')
arg = arg.parse_args()
root = Path(__file__).resolve().parents[1]
work = Path(tempfile.mkdtemp(prefix='evformula'))
probe = work/('probe.exe' if os.name == 'nt' else 'probe')
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-900:])


HEAD = '''space_dimension 3
parameter pa = 0.7
parameter pb = -1.9
parameter two = 2
parameter three = 3
parameter neg = -2
parameter half = 0.5
parameter none = 0
parameter one = 1
gravity_constant 9.8
'''
BODY = '''vertices
1 0 0 0
2 1 0 0
3 0 1 0
edges
1 1 2
2 2 3
3 3 1
faces
1 1 2 3
'''


def model(formulas, extra=''):
    text = HEAD + extra
    for i, f in enumerate(formulas):
        text += f'quantity q{i} info_only method vertex_scalar_integral\nscalar_integrand: {f}\n'
    return text + BODY


slope_totals = {'d': [0]*7, 's': [0]*7}
unlisted = {}
lengths = {}


def slopes(name, out, datafile):
    """Judges the first derivatives of every formula of a run."""
    text = dict(re.findall(r'^quantity (q\d+) info_only.*\nscalar_integrand: (.*)', Path(datafile).read_text(errors='replace'), re.M))
    notes = re.findall(r'@! .* derivative .*', out)
    lengths[name] = [line.rsplit(None) for line in re.findall(r'@n (.*)', out)]
    for kind, line in re.findall(r'@([ds]) (.*)', out):
        formula, good, node, points, worst, *counts = line.rsplit(' ', 10)
        errors, declined, hidden, extreme, steep, missed = map(int, counts)
        if not int(good):
            if kind == 's' and node == 'size':
                slope_totals[kind][6] += 1
            if kind == 's' and name.startswith('model'):
                unlisted.setdefault(name, []).append((formula, node))
            continue
        check(float(worst) <= 1e-13 and missed == 0 and hidden == 0, f'{name}: {"first" if kind == "d" else "second"} derivatives of {formula} {text.get(formula.split("1_vertex")[0], "")}',
              (worst, f'{missed} errors missed, {hidden} values where the tree has none',
               [n for n in notes if formula[:-2] in n][:6]))
        # An error in the branch that is not taken must not send the point to the tree.
        shown = text.get(formula.split('1_vertex')[0], '')
        if name == 'edge cases' and not re.search(r'atan2|\^y|\^\(y|exp|\^\(-|sinh|none', shown.replace('(x*y+z)^(-1)', '').replace('none^1.5', '')):
            check(declined == 0, f'{name}: derivatives of {shown} left to the tree', declined)
        for i, n in enumerate([int(points), errors, declined, extreme, steep]):
            slope_totals[kind][i] += n
        slope_totals[kind][5] = max(slope_totals[kind][5], float(worst))


def run(name, datafile, options=()):
    p = subprocess.run([str(probe), '-p1', *options, '-f', 'run.cmd', str(datafile)], stdin=subprocess.DEVNULL, text=True, cwd=work,
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300, errors='replace')
    rows = []
    for line in re.findall(r'@f (.*)', p.stdout):
        name_, good, node, *rest = line.rsplit(' ', 10)
        rows.append((name_, int(good), node, int(rest[0]), int(rest[1]), float(rest[2]), *map(int, rest[3:])))
    check('@done' in p.stdout, f'{name} runs to its end', p.stdout[-900:])
    slopes(name, p.stdout, datafile)
    check(p.stdout.count('@d ') == p.stdout.count('@s ') == len(rows), f'{name} has derivatives of all formulas')
    return rows, p.stdout


FUNCTIONS = ['sqr', 'sqrt', 'exp', 'log', 'sin', 'cos', 'tan', 'asin', 'acos', 'atan', 'sinh', 'cosh', 'tanh', 'asinh',
             'acosh', 'atanh', 'abs']


def term(rng, depth, powers):
    """A random expression with a coordinate in it, so that the parser cannot fold it."""
    if depth == 0:
        return rng.choice(['x', 'y', 'z', 'x', 'y'])
    def sub(): return term(rng, rng.randrange(depth), powers)
    def leaf():
        return rng.choice([sub, sub, lambda: rng.choice(['pa', 'pb', 'two', 'half', 'one', 'none', 'G', 'pi', 'e']),
                           lambda: f'{rng.uniform(0.1, 4):.3g}'])()
    kind = rng.randrange(14 if powers else 12)
    if kind < 4:
        pair = [term(rng, depth-1, powers), leaf()]
        rng.shuffle(pair)
        return f'({pair[0]} {"+-*/"[kind]} {pair[1]})'
    if kind < 7:
        return f'{rng.choice(FUNCTIONS)}({term(rng, depth-1, powers)})'
    if kind == 7:
        return f'(-{term(rng, depth-1, powers)})'
    if kind == 8:
        return f'({term(rng, depth-1, powers)})^({rng.choice([-9, -3, -2, -1, 2, 3, 4, 5, 8, 9, 17])})'
    if kind == 9:
        return f'{rng.choice(["minimum", "maximum", "atan2"])}({term(rng, depth-1, powers)},{leaf()})'
    if kind == 10:
        return f'(({test(rng, depth-1, powers)}) ? ({term(rng, depth-1, powers)}) : ({leaf()}))'
    if kind == 11:
        return f'({leaf()} + 0 + 1*{term(rng, depth-1, powers)}/1 - 0)'
    if kind == 12:
        return f'({term(rng, depth-1, powers)})^{rng.choice(["two", "three", "neg", "one", "none", "half", "pa", "pb"])}'
    return f'({term(rng, depth-1, powers)})^({leaf()})'


def test(rng, depth, powers):
    def side(): return term(rng, rng.randrange(depth+1), powers)
    kind = rng.randrange(6)
    if depth and kind == 0:
        return f'({test(rng, depth-1, powers)}) {rng.choice(["&&", "||"])} ({test(rng, depth-1, powers)})'
    if depth and kind == 1:
        return f'not ({test(rng, depth-1, powers)})'
    return f'{side()} {rng.choice(["<", ">", "<=", ">=", "==", "!="])} {side()}'


def judge(name, formula, row, exact, zeros=False):
    """zeros: the formula has products with zero, which are 0 also where the other factor overflows."""
    _, good, node, points, same, worst, errors, declined, hidden, overflow, missed = row
    inf = hidden + overflow
    check(missed == 0 and worst <= (0 if exact else 1e-14) and (zeros or inf == 0),
          f'{name}: {formula}', f'worst {worst:g}, {missed} errors missed, {inf} values where the tree has none')


totals = [0, 0, 0, 0]


def randoms(number):
    """Files with an odd number have powers with a run-time exponent, which may differ in the last digits."""
    rng = random.Random(arg.seed*1000 + number)
    powers = number % 2
    # A difference in the last digit grows in the operations around it, so powers get shallow formulas.
    formulas = [term(rng, rng.randrange(1, 3 if powers else 7), powers) for _ in range(150)]
    rows, out = run(f'random file {number}', write(f'random{number}', model(formulas)))
    check(len(rows) == len(formulas), f'random file {number} has all formulas', (len(rows), out[-900:]))
    for formula, row in zip(formulas, rows):
        check(row[1], f'compiles: {formula}', row[2])
        # none*x is 0 also where x or a power of it overflows
        judge('random', formula, row, not powers and not re.search('sqrt|acosh', formula), 'none' in formula)
        totals[0] += 1
        totals[1] += row[3]
        totals[2] += row[6]
        totals[3] += row[7]


def write(name, text):
    file = work/f'{name}.fe'
    file.write_text(text)
    return file


# formula, whether errors must occur, and how often ef_run() may leave a value to the tree
EDGES = ['x^0', '(1/x)^0', '(log(x))^none', 'x^none', 'x^(-1)', 'x^(-2)', 'x^(-9)', 'x^neg', 'x^half', 'x^y', 'x^pb', 'x^46000',
         'x^(-46000)', 'x^3000000000', 'sqrt(x)', 'sqrt(-1e-15*x*x)', 'asin(x)', 'acos(x)', 'atan2(x,y)', 'atan2(x+none,y)', 'atan2(y,x+none)',
         'atan2(0*x,y)', 'atan2(-x,y-0)', 'none*(1/x)', 'none*log(x)', 'none*sqrt(x)', 'none*tan(x)', 'none*x^(-2)',
         'none*(x+y*z)^3', 'none*sin(x)*cos(y)', '(1/x)*none + y', '(x > 0) ? (1/x) : 0', '(x > 0) ? log(x) : (y/x)',
         '(x > 0 && log(x) > 1) ? x : y', '(x == 0 || 1/x > 1) ? x : y', '(1/x > 0) ? 1 : 2', 'not (1/x)', '(one > 0) ? x : 1/x',
         '(none > 0) ? 1/x : y', 'minimum(1/x,3)', 'maximum(log(x),-3)', 'x/none', '1/none + x', 'none^neg + x', 'log(none) + x',
         'x*1', '1*x', 'x/1', 'x+0', 'x-0', '0-x', 'x-x', 'x/x', 'sinh(x)', 'cosh(x)', 'tanh(x)', 'asinh(x)', 'acosh(x)',
         'atanh(x)', '1/exp(x)', '1/(exp(x)+1)', 'atan(exp(x))', 'x*x*x*x', '(x*y)^2 + (y*x)^2', 'G*z^2/2', 'pi*x + e*y', 'x = y',
         'x*x + y*y = 1', '1', 'pa', '0',
         # kinks, and errors that only the derivatives have
         'abs(x)', 'abs(x-y)*z', 'maximum(x,y)', 'minimum(x*x,y)', 'maximum(2*x,x*x)', 'minimum(x,x)', '(x > y) ? x*x : y*z',
         '(x >= 0) ? x : -x', '(x > 0) ? x*y*(1/x) : z', '(x > 0) ? (x*y+z)^(-1) : 0', '(x > 0) ? sin(z + 1/x) : 0', 'abs(x)^1.5', 'x^1.5', 'x^2', 'x^0.5', 'abs(x)^y',
         '(x*x)^(y > 0)', '(asin(x) < 1) ? x : y', '(x^0.5 > 1) ? x : y', '(acosh(x) > 1) ? x : y', '(x > 0 && asin(x) < 1) ? x : y',
         'asin(x > 0)', 'asin(pa)*x', 'acos(two)*x', 'none^half + x', 'sqrt(x*x + y*y)', 'x/sqrt(x*x + y*y)', 'x/(y*z)', '(x+y)/z', '(y+y)/(y+y)', '(x*y+z)/(x*y+z)', 'exp(x*y)/exp(x*y)', '1/exp(700+y)', 'x/3 - y/7',
         # errors and lost digits that only the second derivatives have
         'none^1.5 + x', 'x^1.2', 'x^2.5', 'abs(x)^2.5', 'asinh(y^20)', 'asin(z)*acos(z)*atanh(z)', 'tanh(x*y)', 'atan2(y+3,z*z+1)', 'x*abs(x)']
REFUSED = ['id', 'x + valence', 'floor(x)', 'ceil(x)', 'x % 2', 'x imod 2', 'x idiv 2', 'ellipticK(x/9)', 'ellipticE(x/9)',
           'incompleteEllipticF(x,0.1)', 'myattr*x', 'arr[2]*x', 'usr1', 'x*fun(y)', 'x + total_energy', 'x + q0.value',
           'vertex[1].x + y', 'original', '(x > 0) ? id : x', 'x*random']
EXTRA = '''define vertex attribute myattr real
define arr real[3] = {1,2,3}
function real fun(real aa) { return aa*2 }
'''


def edges():
    rows, out = run('edge cases', write('edges', model(EDGES)))
    check(len(rows) == len(EDGES), 'all edge cases ran', (len(rows), out[-900:]))
    for formula, row in zip(EDGES, rows):
        check(row[1], f'compiles: {formula}', row[2])
        judge('edge case', formula, row, not re.search('none|neg|half|sqrt|acosh', formula), formula.startswith('none*'))
        # Leaving a value to the tree is for the sign of a zero and for conditions on inf - inf only.
        check(row[7] <= (300 if 'atan2(0*x' in formula else 60 if 'atan2' in formula else 0), f'edge case {formula} is left to the tree', row)


def refused(number, formula):
    rows, out = run(f'refused {formula}', write(f'refused{number}', model(['x', formula], EXTRA)))
    check(len(rows) == 2 and rows[0][1] == 1 and rows[1][1] == 0, f'refused: {formula}', (rows, out[-300:]))


left = {}


def benchmark(row):
    options = (row['options'] or '').split()
    rows, out = run(f'model {row["name"]}', root/row['datafile'], options)
    for r in rows:
        if r[1]:
            judge(f'model {row["name"]}', r[0], r, False, True)
            check(r[8] == 0, f'model {row["name"]}: {r[0]} has a value where the tree has none', r)
        elif '+' not in r[0]:
            left.setdefault(row['datafile'], {}).setdefault(r[0], r[2])
    return row['name'], sum(r[1] and '.' in r[0] for r in rows), sum(not r[1] and '+' not in r[0] for r in rows), \
        sum(r[6] for r in rows), sum(r[7] for r in rows)


(work/'run.cmd').write_text('dump "@@formulas"\nq\nq\n')
listing = work/'objects.rsp'
listing.write_text('\n'.join('"%s"' % f.as_posix() for f in Path(arg.objects).resolve().glob('*.obj' if os.name == 'nt' else '*.o')))
# Structures depend on the definitions of the build, so the probe takes the same ones.
defines = re.search(r'^C_DEFINES = (.*)$', (Path(arg.objects)/'flags.make').read_text(), re.M).group(1).split()
built = subprocess.run([arg.cc, '-O1', '-fno-lto', *defines, '-I', str(root/'src'), str(root/'scripts'/'formula-probe.c'),
                        '@' + str(listing), '-o', str(probe), '-Wl,--wrap=do_dump', '-Wl,--wrap=kb_error',
                        *(['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread'])], capture_output=True, text=True, cwd=work)
if built.returncode:
    raise SystemExit('The probe build failed.\n' + built.stderr[-2000:])

models, seen = [], set()
with open(root/'scripts/perf/models.csv', newline='') as f:
    for row in csv.DictReader(line for line in f if not line.startswith('#')):
        if (row['datafile'], row['options']) not in seen:
            seen.add((row['datafile'], row['options']))
            models.append(row)
with ThreadPoolExecutor(12) as pool:
    jobs = [pool.submit(randoms, i) for i in range(arg.files)] + [pool.submit(edges)]
    jobs += [pool.submit(refused, i, f) for i, f in enumerate(REFUSED)]
    tables = [pool.submit(benchmark, row) for row in models]
    for job in jobs:
        job.result()
    tables = [t.result() for t in tables]
print(f'random: {totals[0]} formulas, {totals[1]} points, {totals[2]} errors, {totals[3]} values left to the tree')
for kind, title in ('d', 'first derivatives'), ('s', 'second derivatives'):
    print(title + ': %d points, %d errors, %d left to the tree, %d differ at extreme arguments, %d compared at the values of eval(); else at most %.2g; %d formulas too large' % tuple(slope_totals[kind]))
check(not unlisted, 'all model formulas compile with second derivatives', unlisted)
if arg.list:
    for name, good, bad, errors, declined in tables:
        print(f'{name}: {good} formulas compiled, {bad} refused, {errors} errors, {declined} values left to the tree')
    for file, formulas in left.items():
        for name, node in formulas.items():
            print(f'  {file}: {name} {node}')
    for name in sorted(lengths):
        if name.startswith('model'):
            for line in lengths[name]:
                print(f'  {name}: tape', *line)
else:
    print(f'models: {sum(t[1] for t in tables)} formulas compiled, {sum(t[2] for t in tables)} refused')
plug = [line for line in lengths.get('model plug', []) if line[0].startswith('wetting_inst') and '/' not in line[0]]
check(len(plug) == 1 and 0 < int(plug[0][2]) <= 2.5*int(plug[0][1]), 'length of the plug tape with derivatives', plug)
print(f'{len(results)} checks, {results.count(False)} failed')
raise SystemExit(not all(results))
