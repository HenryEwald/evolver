"""Compare compiled formulas (src/evalfast.c) with eval(), eval_all() and eval_second().

py -3 scripts/formula-check.py <evolver CLI> --objects <evolver.dir> --cc <gcc>

--objects is the CMake object directory of the same CLI build. scripts/formula-probe.c is linked with it and runs each
formula through ef_run() and eval() at the same points: a grid of zero, negative, huge and tiny arguments, points of
moderate size, and vertices of the model.

  random     formulas built from every supported operation; the values must be the same bits, except with
             run-time powers (products here, pow() in the tree) and roots (the compiler uses two versions)
  refused    formulas with anything else must not compile
  vectors    ef_run_many() must have the bits of ef_run() for every tape here, and the closed form in facet_vector_integral_hess()
             must agree to 1e-13 with the sum over products of components that it replaced, on 600 random facets each
  models     every constraint, boundary and method formula of the rows in scripts/perf/models.csv
  engine     the unchanged CLI, and evolver-engine beside it, with EVOLVER_FORMULAS=tree, fast and check: globals that
             change between, in and during loops, redefined constraints, other models, a dump that is loaded again, the
             load that Undo uses, worker threads, and the memory after 20 and 200 loads
  blocks     EVOLVER_BLOCKS=on and check (many elements at once, src/quantblk.c) must print the same digits as off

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
import socket
import subprocess
import sys
import tempfile
os.environ.setdefault('EVOLVER_THREAD_LIMIT', '0')  # threads on small meshes, too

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
parameter big = 1e200
parameter small = 1e-200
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
blocks, closed = [0, 0], []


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
        if name == 'edge cases' and not re.search(r'atan2|\^y|\^\(y|exp|\^\(-|sinh|cosh|none', shown.replace('(x*y+z)^(-1)', '').replace('none^1.5', '')):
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
    many = [line.rsplit(' ', 4) for line in re.findall(r'@m (.*)', p.stdout)]
    check(all(m[4] == '0' for m in many), f'{name}: ef_run_many() differs from ef_run()', [m for m in many if m[4] != '0'][:6])
    for i in range(2):
        blocks[i] += sum(int(m[2+i]) for m in many)
    for line in re.findall(r'@h (.*)', p.stdout):
        quantity, facets, errors, *worst = line.rsplit(' ', 5)
        check(max(map(float, worst)) <= 1e-13 and int(errors) < int(facets)/2, f'{name}: closed form of the Hessian of {quantity}', line)
        closed.append((max(map(float, worst)), int(facets) - int(errors)))
    check(p.stdout.count('@d ') == p.stdout.count('@s ') == len(rows), f'{name} has derivatives of all formulas')
    return rows, p.stdout


def vectors():
    """Vector integrands of all kinds, for the closed form of the Hessian."""
    fields = [('x*y*z + sin(x)', 'exp(y/3)*z - pa*x^2', 'x^3 - y*z'), ('0', '0', 'z^2/2'), ('0', 'x^2*y', '0'), ('y*z/sqrt(x^2+y^2+1)', '0', '-pb*x*y'),
              ('x', '1', 'y'), ('x^5', 'cos(x*y)', 'atan(z)'), ('1/x', 'y', 'z'), ('0', '0', '0')]
    faces = '\n'.join(f'quantity v{i} info_only method facet_vector_integral global\nvector_integrand:\nq1: {a}\nq2: {b}\nq3: {c}' for i, (a, b, c) in enumerate(fields))
    (work/'vectors.fe').write_text(HEAD.split('vertices')[0] + faces + '''
vertices
1 1 0 0
2 0 1 0
3 0.2 0.1 1
edges
1 1 2
2 2 3
3 3 1
faces
1 1 2 3
''')
    rows, out = run('vectors', work/'vectors.fe')
    check(len(re.findall('@h ', out)) == len(fields), 'vectors: a comparison for each field')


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
    kind = rng.randrange(15 if powers else 13) - 1
    if kind < 0:  # large and small arguments with a derivative of ordinary size
        s = rng.choice(['big', 'small', '1e200', '1e-200'])
        return rng.choice([f'atan2({s}*({term(rng, depth-1, powers)}),{s}*({leaf()}))', f'acosh(1 + {rng.choice(["big", "1e200"])}*abs({term(rng, depth-1, powers)}))',
                           f'{rng.choice(["sinh", "cosh"])}(709.5 + sin({term(rng, depth-1, powers)})/4)'])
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
        judge('random', formula, row, not powers and 'sqrt' not in formula, 'none' in formula)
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
         'none^1.5 + x', 'x^1.2', 'x^2.5', 'abs(x)^2.5', 'asinh(y^20)', 'asin(z)*acos(z)*atanh(z)', 'tanh(x*y)', 'atan2(y+3,z*z+1)', 'x*abs(x)',
         # arguments whose squares or exponentials are out of range
         'atan2(big*x,big)', 'atan2(small*x,small)', 'atan2(big,big*x)', 'atan2(big*x,big*(y+3))', 'atan2(small*(y+3),small*x)', 'acosh(big*(x*x+1))', 'acosh(1+x*x)',
         'sinh(709.5 + sin(x)/4)', 'cosh(709.5 + sin(x*y)/4)']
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
        judge('edge case', formula, row, not re.search('none|neg|half|sqrt', formula), formula.startswith('none*'))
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


# ---- the engine with its tapes

ENGINE_MODEL = """parameter rad = 1
parameter amp = 0.2
parameter ten = 0.3
gravity_constant 1.5
mobility: 1 + ten*x^2/10
constraint 1
formula: x^2 + y^2 + amp*z = rad^2
energy:
e1: -ten*y*z
e2: ten*x*z
e3: amp*sin(x)
constraint 2 nonnegative
formula: z + 2 + amp*x*y
boundary arc parameters 1
x1: 3 + rad*cos(p1)
x2: rad*sin(p1)
x3: amp*sin(2*p1)
quantity weight energy method facet_vector_integral global
vector_integrand:
q1: 0
q2: 0
q3: G*z^2/2 + ten*z*x^2/10
quantity pull energy method facet_scalar_integral global
scalar_integrand: amp*(x + y*z)^2/(1 + ten*z^2)
vertices
1 1 0 0 constraint 1
2 0 1 0 constraint 1
3 -1 0 0 constraint 1
4 0 -1 0 constraint 1
5 0 0 0.3 constraint 2
11 0 boundary arc fixed
12 pi/2 boundary arc fixed
13 3 0 0.4
14 2 0 0 fixed
edges
1 1 2 constraint 1
2 2 3 constraint 1
3 3 4 constraint 1
4 4 1 constraint 1
5 5 1
6 5 2
7 5 3
8 5 4
11 11 12 boundary arc
12 12 14 fixed
13 14 11 fixed
14 13 11
15 13 12
16 13 14
faces
1 5 1 -6
2 6 2 -7
3 7 3 -8
4 8 4 -5
11 14 11 -15
12 15 12 -16
13 16 13 -14
"""
# Integrals over edges and facets, for the linear and the quadratic model. One component cannot be compiled.
INTEGRALS = """
quantity rim energy method edge_vector_integral global
vector_integrand:
q1: ten*y*z
q2: 0
q3: x^2*amp
quantity rod energy method edge_scalar_integral global
scalar_integrand: amp*(1 + x^2*z)/20
quantity mixed energy method facet_vector_integral global
vector_integrand:
q1: x*y*z/20
q2: ten*sin(x)/9
q3: x*z^2/20
quantity partly energy method facet_vector_integral global
vector_integrand:
q1: x*y/30
q2: 0
q3: (id > 0 ? 1 : 2)*z/30
vertices
"""
LINEAR_MODEL = ENGINE_MODEL.replace('\nvertices\n', INTEGRALS, 1)
# The same names with other formulas.
OTHER_MODEL = ENGINE_MODEL.replace('amp*z = rad^2', '2*amp*z = 1.1*rad^2').replace('e1: -ten*y*z', 'e1: -2*ten*y*z') \
    .replace('G*z^2/2', 'G*z^2/3').replace('x3: amp*', 'x3: 1.5*amp*').replace('10\nconstraint 1', '7\nconstraint 1')
FREE_MODEL = ENGINE_MODEL.replace('parameter ten', 'optimizing_parameter ten')
# One formula assigns a global that another one reads, so it changes at every facet.
ASSIGNING_MODEL = ENGINE_MODEL.replace('parameter ten = 0.3', 'parameter ten = 0.3\nparameter hh = 0').replace(
    'scalar_integrand: amp', 'scalar_integrand: `hh := x*y`, hh/5 + amp').replace(
    'vertices\n', 'quantity push energy method facet_scalar_integral global\nscalar_integrand: (hh + z)^2/5\nvertices\n', 1)
# The wall has a gap energy and content, and one vertex is on more constraints than are remembered.
WALL_MODEL = ENGINE_MODEL.replace('constraint 1\nformula', 'constraint 1 convex\nformula', 1).replace('e3: amp*sin(x)\n', """e3: amp*sin(x)
content:
c1: ten*x*z^2
c2: amp*z
c3: x*y/3
constraint 3
formula: x + amp*y*z
constraint 4 nonnegative
formula: z + amp*y
""").replace('amp*z = rad^2', 'amp*z*(1 + z) = rad^2').replace('2 0 1 0 constraint 1', '2 0 1 0 constraint 1 3') \
    .replace('3 -1 0 0 constraint 1', '3 -1 0 0 constraint 1 4').replace('4 0 -1 0 constraint 1', '4 0 -1 0 constraint 1 3 4').replace('5 0 0 0.3 constraint 2', '5 0 0 0.3 constraint 2 4') \
    + 'bodies\n1 1 2 3 4 volume 0.5\n'
METRIC_MODEL = """string
space_dimension 2
parameter amp = 0.2
conformal_metric
1 + amp*x^2 + y^2
vertices
1 0 0 fixed
2 1 2
3 2 0 fixed
edges
1 1 2
2 2 3
"""
# For the blocks of quantblk.c: more instances than fit in one, some on few elements or backwards, extra vertices for one method,
# and an angle that is left to the tree on the edge where y is 0.
BLOCK_MODEL = ENGINE_MODEL.replace('\nvertices\n', ''.join(f'''
method_instance part{i} method facet_vector_integral
vector_integrand:
q1: x*z/{20+i}
q2: ten*sin(x + {i})/9
q3: {i}*y^2/30
quantity qpart{i} energy method part{i}''' for i in range(9)) + '''
method_instance along method edge_vector_integral
vector_integrand:
q1: ten*y*z
q2: 0
q3: x^2*amp
quantity qalong energy method along
quantity rim energy method edge_vector_integral global
vector_integrand:
q1: ten*y*z + atan2(y^2,-1-x^2)/20
q2: amp*x/9
q3: x*z/20
quantity held fixed = 0.1 method facet_vector_integral global
vector_integrand:
q1: x*y/9
q2: 0
q3: z/3 + x/20
vertices
''', 1).replace('5 5 1\n', '5 5 1 method along\n').replace('6 5 2\n', '6 5 2 method along -\n') \
    .replace('1 5 1 -6\n', '1 5 1 -6 ' + ' '.join(f'method part{i}' for i in range(5)) + '\n') \
    .replace('2 6 2 -7\n', '2 6 2 -7 ' + ' '.join(f'method part{i} {"-"*(i%2)}' for i in range(9)) + '\n') \
    .replace('11 14 11 -15\n', '11 14 11 -15 method part7 -\n') \
    .replace('14 2 0 0 fixed\n', '14 2 0 0 fixed\n15 0 0 1 fixed\n16 1 0 1.5 fixed\n').replace('16 13 14\n', '16 13 14\n17 15 16 fixed\n')
# One formula assigns a variable that the integrand of another method reads on the same and the next elements.
READING_MODEL = ASSIGNING_MODEL.replace('q1: 0\n', 'q1: hh*z/9\n', 1)
SHOW = 'printf "S %.17g %.17g %.17g\\n", total_energy, sum(vertex,x*1.3+y*0.7), sum(vertex,x*y+x^2)\n'
START = 'r 3\ng 3\n' + SHOW
WALLS = START + 'amp := 0.21\ng 2\n' + SHOW + 'ten := 0.35; amp := 0.2\nu; V\ng 2\n' + SHOW + 'integral_order_1d := 20\ng 3\n' + SHOW \
    + 'vertex[5].z := -0.1\nvertex[1].z += 0.05\nrecalc\n' + SHOW + 'g 2\n' + SHOW + 'convert_to_quantities\ng 3\n' + SHOW + 'printf "S %.17g %.17g\\n", body[1].volume, body[1].pressure\n'
SCENARIOS = {
    'globals between loops': ('model', START + ''.join(f'{c}; g 2\n{SHOW}' for c in
        ['amp := 0.25', 'amp := 0.2', 'amp := 0.25; ten := 0.35', 'G 2', 'gravity off', 'gravity on', 'ten := 0'])),
    'globals in loops': ('model', START + 'for ( ii := 0 ; ii < 6 ; ii++ ) { ten := 0.2 + 0.05*ii; g 1; amp := 0.2 + 0.05*(ii imod 2); g 1 }\n'
        + SHOW + 'foreach vertex vv where vv.id < 5 do { ten := vv.id*0.1; recalc; ' + SHOW.strip() + ' }\ng 1\n' + SHOW),
    'optimizing parameter': ('free', START + 'g 3\n' + SHOW + 'printf "S %.17g\\n", ten\n'),
    'second derivatives': ('model', START + 'hessian_seek\n' + SHOW + 'ten := 0.31\nhessian_seek\n' + SHOW + 'convert_to_quantities\ng 2\n' + SHOW),
    'constraint redefined': ('model', START + 'replace_load "other.fe"\ng 3\n' + SHOW + 'addload "model.fe"\ng 3\n' + SHOW),
    'second model': ('model', (START + 'load "other.fe"\n')*2 + START + 'load "metric.fe"\nr 5\ng 5\n' + SHOW + 'load "model.fe"\n' + START),
    'dump and reload': ('model', START + 'dump "MODE.fe"\nload "MODE.fe"\ng 2\n' + SHOW + 'ten := 0.4\ng 2\n' + SHOW),
    'metric': ('metric', 'r 7\ng 5\n' + SHOW + 'amp := 0.4\ng 5\n' + SHOW),
    'assigning formula': ('assigning', START + 'g 3\n' + SHOW),
    'linear integrals': ('linear', START + 'ten := 0.35\ng 3\n' + SHOW + 'hessian_seek\n' + SHOW),
    'quadratic integrals': ('linear', 'M 2\n' + START + 'ten := 0.35\ng 3\n' + SHOW + 'hessian_seek\n' + SHOW),
    'walls': ('wall', WALLS),
    'walls with threads': ('wall', WALLS),
    'integrals with threads': ('linear', START + 'ten := 0.35\ng 3\n' + SHOW + 'hessian_seek\n' + SHOW),
    'four threads': ('model', START + 'ten := 0.35\ng 3\n' + SHOW + 'hessian_seek\n' + SHOW),
}

BLOCKS = {
    'many integrals': ('block', START + 'ten := 0.35\nr\ng 5\n' + SHOW + 'integral_order_1d := 20\nintegral_order_2d := 8\ng 3\n' + SHOW + 'U\ng 4\n' + SHOW),
    'many integrals with threads': ('block', START + 'ten := 0.35\nr\ng 5\n' + SHOW),
    'assigned variable': ('reading', START + 'g 5\n' + SHOW),
}


def agree(name, a, b, limit=1e-12):
    a, b = ([[float(v) for v in line.split()] for line in t] for t in (a, b))
    gaps = [abs(x-y)/max(abs(x), abs(y), 1e-3) for p, q in zip(a, b) for x, y in zip(p, q)]
    check(a and [len(p) for p in a] == [len(q) for q in b] and max(gaps) <= limit, name, (gaps and max(gaps), a[-3:], b[-3:]))


def scenario(name):
    """The three modes must agree, and the tapes must have been used."""
    start, commands = SCENARIOS[name]
    slug = name.replace(' ', '-')
    shown = {}
    for mode in 'tree', 'fast', 'check':
        script, perf = f'{slug}-{mode}.cmd', work/f'{slug}-{mode}.perf'
        (work/script).write_text(commands.replace('MODE', f'{slug}-{mode}') + 'q\nq\n')
        p = subprocess.run([str(Path(arg.evolver).resolve()), '-x', '-p4' if 'threads' in name else '-p1', '-f', script, start + '.fe'], cwd=work,
                           env=dict(env, EVOLVER_FORMULAS=mode, EVOLVER_PERF=str(perf)), stdin=subprocess.DEVNULL, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, errors='replace')
        shown[mode] = re.findall(r'^(?:.*: )?S (.*)', p.stdout, re.M)
        check(p.returncode == 0 and len(shown[mode]) > 1, f'engine, {name}, {mode} runs to its end', p.stdout[-600:])
        runs = perf.exists() and int(re.search(r'TAPE_RUNS (\d+)', perf.read_text()).group(1))
        check((runs > 1000) == (mode == 'fast'), f'engine, {name}, {mode}: use of the tapes', runs)
    # The order of the sums differs between runs with threads.
    for mode in 'fast', 'check':
        agree(f'engine, {name}, {mode} against tree', shown['tree'], shown[mode], 1e-10 if 'threads' in name else 1e-12)


def element_blocks(name):
    """Values and gradients of many elements at once (src/quantblk.c) must not change a bit, and must be used if they can be."""
    start, commands = BLOCKS[name]
    shown, runs = {}, {}
    for mode in 'off', 'on', 'check':
        slug = f'{name.replace(" ", "-")}-{mode}'
        (work/f'{slug}.cmd').write_text(commands + 'q\nq\n')
        p = subprocess.run([str(Path(arg.evolver).resolve()), '-x', '-p4' if 'threads' in name else '-p1', '-f', f'{slug}.cmd', start + '.fe'], cwd=work,
                           env=dict(env, EVOLVER_FORMULAS='fast', EVOLVER_BLOCKS=mode, EVOLVER_PERF=str(work/f'{slug}.perf')), stdin=subprocess.DEVNULL,
                           text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, errors='replace')
        shown[mode] = re.findall(r'^(?:.*: )?S (.*)', p.stdout, re.M)
        check(p.returncode == 0 and len(shown[mode]) == commands.count('printf'), f'blocks, {name}, {mode} runs to its end', p.stdout[-600:])
        runs[mode] = int(re.search(r'TAPE_RUNS (\d+)', (work/f'{slug}.perf').read_text()).group(1))
        if 'threads' in name:
            agree(f'blocks, {name}, {mode} against off', shown['off'], shown[mode], 1e-10)
        else:
            check(shown['off'] == shown[mode], f'blocks, {name}, {mode} has the bits of off', (shown['off'][-2:], shown[mode][-2:]))
    check((runs['on'] < 0.9*runs['off'] and runs['check'] > runs['off']) == ('assigned' not in name), f'blocks, {name}: use of the blocks', runs)


def memory():
    """Blocks that a session keeps must not grow with the number of loads."""
    def loads(n, extra=''): return (f'load "model.fe"\nr 2\ng 2\nten := 0.4\ng 2\nten := 0.5\ng 2\nhessian_seek\n')*n
    (work/'cycles.cmd').write_text(loads(20) + 'verbose\nc\nverbose off\n' + loads(180) + 'verbose\nc\nq\nq\n')
    p = subprocess.run([str(Path(arg.evolver).resolve()), '-x', '-p1', '-f', 'cycles.cmd', 'model.fe'], cwd=work, env=dict(env, EVOLVER_FORMULAS='fast'),
                       stdin=subprocess.DEVNULL, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120, errors='replace')
    def redefine(n): return 'replace_load "other.fe"\ng 2\nreplace_load "model.fe"\ng 2\n'*n
    (work/'redefine.cmd').write_text('r 2\n' + redefine(5) + 'verbose\nc\nverbose off\n' + redefine(20) + 'verbose\nc\nq\nq\n')
    q = subprocess.run([str(Path(arg.evolver).resolve()), '-x', '-p1', '-f', 'redefine.cmd', 'model.fe'], cwd=work, env=dict(env, EVOLVER_FORMULAS='fast'),
                       stdin=subprocess.DEVNULL, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120, errors='replace')
    kept = re.findall(r'Session: *(\d+) blocks, *(\d+) KB', q.stdout)
    check(q.returncode == 0 and len(kept) == 2 and kept[0] == kept[1], 'engine, memory after 5 and 25 redefinitions', (kept, q.stdout[-300:]))
    blocks = re.findall(r'Session: *(\d+) blocks, *(\d+) KB', p.stdout)
    check(p.returncode == 0 and len(blocks) == 2 and blocks[0] == blocks[1], 'engine, memory after 20 and 200 loads', (blocks, p.stdout[-300:]))
    return blocks


def undo(mode, engine):
    """What Undo in the GUI does: load the dump of an earlier state through the bridge."""
    sys.path.insert(0, str(root/'gui/protocol'))
    from client_fixture import Decoder, SESSION, frame, message
    listener = socket.socket()
    listener.bind(('127.0.0.1', 0))
    listener.listen(1)
    listener.settimeout(20)
    output = work/f'undo-{mode}.txt'
    p = subprocess.Popen([str(engine), '--bridge', str(listener.getsockname()[1]), SESSION, '-p1', 'model.fe'], cwd=work,
                         env=dict(env, EVOLVER_FORMULAS=mode), stdin=subprocess.DEVNULL, stdout=open(output, 'wb'), stderr=subprocess.DEVNULL)
    state = dict(sequence=0, generation=0)
    outcomes = []
    try:
        peer = listener.accept()[0]
        peer.settimeout(20)
        decoder = Decoder()

        def send(kind, payload, **fields):
            state['sequence'] += 1
            peer.sendall(frame(message(kind, state['sequence'], payload=payload, **fields)))

        def finish():
            while True:
                data = peer.recv(65536)
                if not data:
                    raise OSError('the engine closed the connection')
                done = False
                for event in decoder.feed(data):
                    state['generation'] = int(event.get('model_generation', state['generation']))
                    if event['message_type'] == 'command_finished':
                        outcomes.append(event['payload'].get('outcome'))
                        done = True
                if done:
                    return

        send('hello', {'role': 'client', 'versions': [1]})
        finish()
        saved = f'undo-{mode}.fe'
        for i, line in enumerate(['r 3', 'g 3', f'dump "{saved}"', 'ten := 0.45', 'g 3', SHOW.strip(), f'load "{saved}"', SHOW.strip(), 'g 3', SHOW.strip(),
                                  'ten := 0.45', 'g 3', SHOW.strip()]):
            send('submit_input', dict(input_context='main', text=line, chunk_index='0', final=True), request_id=str(i+1),
                 model_generation=str(state['generation']))
            finish()
        peer.close()
    except (OSError, ValueError) as error:
        outcomes.append(str(error))
    finally:
        p.kill()
        p.wait()
        listener.close()
    check(all(o in ('ok', None) for o in outcomes) and len(outcomes) == 14, f'engine, undo, {mode} runs to its end', outcomes)
    shown = re.findall(r'^S (.*)', output.read_text(errors='replace'), re.M)
    check(len(shown) == 4 and shown[0] != shown[1], f'engine, undo, {mode} returns to the earlier state', shown)
    return shown


for name, text in ('model', ENGINE_MODEL), ('other', OTHER_MODEL), ('free', FREE_MODEL), ('assigning', ASSIGNING_MODEL), ('metric', METRIC_MODEL), ('wall', WALL_MODEL), ('block', BLOCK_MODEL), ('reading', READING_MODEL), \
        ('linear', LINEAR_MODEL):
    write(name, text)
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
engine = Path(arg.evolver).resolve().with_name('evolver-engine' + Path(arg.evolver).suffix)
with ThreadPoolExecutor(12) as pool:
    lives = [pool.submit(scenario, name) for name in SCENARIOS] + [pool.submit(element_blocks, name) for name in BLOCKS]
    cycles = pool.submit(memory)
    undone = {mode: pool.submit(undo, mode, engine) for mode in ('tree', 'fast', 'check')} if engine.exists() else {}
    jobs = [pool.submit(randoms, i) for i in range(arg.files)] + [pool.submit(edges), pool.submit(vectors)]
    jobs += [pool.submit(refused, i, f) for i, f in enumerate(REFUSED)]
    tables = [pool.submit(benchmark, row) for row in models]
    for job in jobs:
        job.result()
    tables = [t.result() for t in tables]
    for job in lives:
        job.result()
    for mode in list(undone)[1:]:
        agree(f'engine, undo, {mode} against tree', undone['tree'].result(), undone[mode].result())
print(f'engine: {len(SCENARIOS)} scenarios in 3 modes, {len(BLOCKS)} with and without blocks, 200 loads keep {cycles.result()[-1:]} blocks and KB, undo through the bridge '
      + ('checked' if undone else 'not checked, as there is no evolver-engine beside the CLI'))
print(f'blocks of points: {blocks[0]}, {blocks[1]} with an error; closed form of the Hessian: {len(closed)} integrals, {sum(c[1] for c in closed)} facets, '
      f'at most {max(c[0] for c in closed):.2g}')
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
