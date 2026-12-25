"""Check that printed expressions keep their meaning when they are read back.

py -3 scripts/expression-check.py <evolver CLI>

Each expression is evaluated, dumped, read back in a fresh process and
evaluated again. The value must match the one worked out here, the reloaded
value must be the same number, and a second dump must give the same text.
The table puts every operator under every other one, on each side; a seeded
sample adds a third level. Array and datafile expressions follow by hand.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import math
import os
from pathlib import Path
import random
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
work = Path(tempfile.mkdtemp(prefix='evexpr'))
results = []

VERTICES = {1: (2.0, 3.0, 2.0), 2: (1.0, 2.0, 3.0), 3: (5.0, 2.0, 4.0)}
MODEL = '''parameter xx = 2
parameter yy = 3
parameter zz = 2
%s
vertices
''' + ''.join('%d  %g %g %g fixed%%s\n' % (k, *v) for k, v in VERTICES.items()) + '''edges
1  1 2
2  2 3
3  3 1
faces
1  1 2 3
'''


def check(ok, name, detail=''):
    results.append(bool(ok))
    if not ok or not name.startswith('table'):
        print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else ': ' + str(detail)[-400:]), flush=True)


def run(model, commands, cwd, limit=120):
    p = subprocess.run([exe, '-p1', model], input=commands + '\nq\nq\n', text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, cwd=cwd, env=env, timeout=limit, errors='replace')
    return p.stdout


def marks(text):
    return dict(re.findall(r'@(\w+)=([-+.\w]+)@', text))


def close(a, b):
    return abs(a - b) <= 1e-12 * max(1.0, abs(a), abs(b))


def body(path):
    return path.read_text().split('\n', 3)[3] if path.exists() else 'no dump'


# ---- the operator table: name, source text, value ------------------------------
def trunc_div(a, b):
    return float(int(int(a) / int(b)))


BINARY = {
    '+': lambda a, b: a + b, '-': lambda a, b: a - b, '*': lambda a, b: a * b, '/': lambda a, b: a / b,
    '%': lambda a, b: a - math.floor(a / b) * b,
    'imod': lambda a, b: math.floor(a) - math.floor(math.floor(a) / math.floor(b)) * math.floor(b),
    'idiv': trunc_div, '^': lambda a, b: math.pow(a, b),
    '<': lambda a, b: a < b, '>': lambda a, b: a > b, '<=': lambda a, b: a <= b, '>=': lambda a, b: a >= b,
    '==': lambda a, b: a == b, '!=': lambda a, b: a != b,
    '&&': lambda a, b: a != 0 and b != 0, '||': lambda a, b: a != 0 or b != 0,
}
UNARY = {
    '-(%s)': lambda a: -a, 'not (%s)': lambda a: a == 0, '(%s)^2': lambda a: a * a, '(%s)^3': lambda a: a ** 3,
    '(%s)^4': lambda a: a ** 4, '(%s)^(-1)': lambda a: 1 / a, '(%s)^(-3)': lambda a: 1 / a ** 3,
    'abs(%s)': abs,
}
ATOMS = ('xx', 'yy', 'zz')
VALUES = [(2.0, 3.0, 2.0), (1.0, 2.0, 3.0), (7.0, 2.0, 4.0)]
SLOTS = [(o, i) for o in BINARY for i in (0, 1)] + [(o, 0) for o in UNARY] + [('?:', i) for i in (0, 1, 2)]
OPERATORS = list(BINARY) + list(UNARY) + ['?:']


def make(op, inner=None, slot=0):
    """op over plain variables, with inner in one operand; -2 and 1.5 stand for folded constants"""
    n = 2 if op in BINARY else 3 if op == '?:' else 1
    operands = list(ATOMS[:n])
    if inner is not None:
        operands[slot] = inner
    return (op, *operands)


def text(t):
    """source with every operand in parentheses, so the grouping is never in doubt"""
    if isinstance(t, (str, float)):
        return t if isinstance(t, str) else '%r' % t
    a = ['(%s)' % text(x) for x in t[1:]]
    if t[0] in UNARY:
        return t[0].replace('(%s)', a[0])
    return '%s ? %s : %s' % tuple(a) if t[0] == '?:' else '%s %s %s' % (a[0], t[0], a[1])


def value(t, at):
    if isinstance(t, (str, float)):
        return at[t] if isinstance(t, str) else t
    if t[0] == '?:':
        return value(t[2] if value(t[1], at) else t[3], at)
    a = [value(x, at) for x in t[1:]]
    r = float((BINARY.get(t[0]) or UNARY[t[0]])(*a))
    if not abs(r) < 1e9:  # idiv and imod go through int in the engine
        raise OverflowError
    return r


def session(name, trees):
    d = work/name
    d.mkdir()
    (d/'m.fe').write_text(MODEL % ('', '', '', ''))
    define, probe, wanted = [], [], {}
    for i, t in enumerate(trees):
        define.append('e%04d := { printf "@%%s=%%.17g@\\n",tag,\n%s }' % (i, text(t)))
    for k, at in enumerate(VALUES):
        probe += ['%s := %r' % p for p in zip(ATOMS, at)]
        for i, t in enumerate(trees):
            try:
                wanted['e%04d_%d' % (i, k)] = value(t, dict(zip(ATOMS, at)))
            except (ArithmeticError, ValueError):
                continue
            probe.append('tag := "e%04d_%d"\ne%04d' % (i, k, i))
    probe = '\n'.join(probe)
    first = run('m.fe', 'tag := "none"\n' + '\n'.join(define) + '\n' + probe + '\ndump "a.dmp"', d)
    again = run('a.dmp', probe + '\ndump "b.dmp"', d)
    a, b = marks(first), marks(again)
    for i, t in enumerate(trees):
        keys = [k for k in ('e%04d_%d' % (i, n) for n in range(len(VALUES))) if k in wanted]
        printed = re.findall(r'(?s)\ne%04d := \{ printf "[^\n]*?",tag,(.*?)\n' % i, body(d/'a.dmp'))
        told = (text(t), printed[-1:], [(wanted[k], a.get(k), b.get(k)) for k in keys])
        check(keys and all(k in a and close(float(a[k]), wanted[k]) for k in keys), '%s %d: first value' % (name, i), told)
        check(keys and all(k in a and a[k] == b.get(k) for k in keys), '%s %d: value after reload' % (name, i), told)
    lines = [body(d/n).split('\n') for n in ('a.dmp', 'b.dmp')]
    check(lines[0] == lines[1] and len(lines[0]) > len(trees), 'second dump of ' + name,
          [x for x in zip(*lines) if x[0] != x[1]][:2])


# ---- constraint tests and eprint: the reader takes more than one token after them ---
MARKED = [
    ('FIX-414 (on_constraint 1)*7', '(vertex[1].on_constraint 1)*7', 7),
    ('FIX-414 7*(on_constraint 1)', '7*(vertex[1].on_constraint 1)', 7),
    ('FIX-414 (hit_constraint 1)+5', '(vertex[1].hit_constraint 1)+5', 6),
    ('FIX-414 (value_of_constraint 1)-3', '(vertex[2].value_of_constraint 1)-3', 6),
    ('FIX-414 (on_boundary 1)*4', '(vertex[3].on_boundary 1)*4', 4),
    ('FIX-414 -(on_boundary 1)', '-(vertex[3].on_boundary 1)', -1),
    ('FIX-414 (on_constraint 1)^2', '((vertex[1].on_constraint 1)+1)^2', 4),
    ('FIX-414 (on_constraint 2-1) > 0', '(vertex[1].on_constraint (2-1)) > 0', 1),
    ('FIX-414 not on_constraint 1', 'not (vertex[2].on_constraint 1)', 1),
    ('FIX-414 on_constraint in an aggregate', 'sum(vertex vv where (on_constraint 1)*7 > 5, vv.id)', 1),
    ('FIX-414 aggregate of a sum', 'sum(vertex vv, (vv.on_constraint 1)+5)', 16),
    ('named constraint times', '(vertex[1].on_constraint wall)*7', 7),
    ('named constraint value', '(vertex[2].value_of_constraint wall)+2', 10),
    ('FIX-413 (eprint x)+y', '(eprint xx)+yy', 5), ('FIX-413 eprint (x+y)', 'eprint (xx+yy)', 5),
    ('FIX-413 (eprint x)^2', '(eprint xx)^2', 4), ('FIX-413 eprint (x^2)', 'eprint (xx^2)', 4),
    ('FIX-413 eprint -x', 'eprint (-xx)', -2), ('FIX-413 y-(eprint x)', 'yy-(eprint xx)', 1),
]
MARKED_MODEL = '''parameter xx = 2
parameter yy = 3
constraint 1
formula: z = 0
constraint wall
formula: y = 0
boundary 1 parameters 1
x1: p1
x2: 5
x3: 0
vertices
1 0 0 0 constraint 1 wall
2 1 8 9
3 4 boundary 1
edges
1 1 2
2 2 3
3 3 1
faces
1 1 2 3
'''


def marked(i):
    """One process each, since an old build does not come back from some of these."""
    name, source, want = MARKED[i]
    d = work/('marked%d' % i)
    d.mkdir()
    (d/'m.fe').write_text(MARKED_MODEL)
    try:
        # the assignment is one line, so the text eprint writes is not taken for the result
        first = run('m.fe', 'mm := { printf "@v=%%.17g@\\n",%s }\nmm\ndump "a.dmp"' % source, d, 10)
        again = run('a.dmp', 'mm\ndump "b.dmp"', d, 10)
    except subprocess.TimeoutExpired:
        return check(False, name, 'no answer after 10 s')
    a, b = marks(first).get('v'), marks(again).get('v')
    check(a and close(float(a), want) and a == b and body(d/'a.dmp') == body(d/'b.dmp'), name,
          (want, a, b, re.findall(r'\nmm := (\{ .*)', body(d/'a.dmp'))[-1:]))


def undefined():
    """The value of a constraint that does not exist is an error, not a crash."""
    d = work/'undefined'
    d.mkdir()
    (d/'m.fe').write_text(MARKED_MODEL)
    for n in ('9', '-2', '0'):
        out = run('m.fe', 'print vertex[1].value_of_constraint %s\nprintf "@v=%%d@\\n",7' % n, d, 10)
        check('ERROR 8769' in out and marks(out).get('v') == '7', 'value_of_constraint %s' % n, out[-200:])


def usable(t):
    """at least one set of values gives a number"""
    for at in VALUES:
        try:
            value(t, dict(zip(ATOMS, at)))
            return True
        except (ArithmeticError, ValueError):
            pass
    return False


def table():
    two = [make(o, inner, i) for o, i in SLOTS for inner in [make(p) for p in OPERATORS] + [-2.0, 1.5]]
    rng = random.Random(220)
    three = []
    while len(three) < 1200:
        (o, i), (p, j) = rng.choice(SLOTS), rng.choice(SLOTS)
        three.append(make(o, make(p, make(rng.choice(OPERATORS)), j), i))
    # a constant folded to 0 or 1 is dropped by the parser, never printed
    trees = [t for t in two + three if usable(t)]
    return [trees[i:i + 250] for i in range(0, len(trees), 250)]


# ---- the reported cases, written as a user would -------------------------------
REPORTED = [
    ('FIX-220 x^(y^2)', 'xx^(yy^2)', 512), ('FIX-220 x^(1/y as a power)', 'xx^(zz^(-1))', math.sqrt(2)),
    ('FIX-220 x^(y^z)', 'xx^(yy^zz)', 512), ('FIX-220 control (x^y)^z', '(xx^yy)^zz', 64),
    ('FIX-221 (-x)^4', '(-xx)^4', 16), ('FIX-221 control (-x)^3', '(-xx)^3', -8), ('FIX-221 (-x)^y', '(-xx)^(yy+1)', 16),
    ('FIX-221 (-2)^y', '(-2)^(yy+1)', 16), ('FIX-221 control -x^4', '-xx^4', -16), ('FIX-221 1/(-x)', '(-xx)^(-1)', -.5),
    ('FIX-222 x*(y idiv z)', 'xx*(yy idiv zz)', 2), ('FIX-222 control x*y idiv z', 'xx*yy idiv zz', 3),
    ('FIX-223 (x<y)<z', '(xx-1<yy-1)<zz+1', 1), ('FIX-223 control x<(y<z)', 'xx-1<(yy-1<zz+1)', 0),
    ('FIX-223 (x<y)==(y<z)', '(xx>yy)==(yy<zz)', 1),
    ('array a-(b-c)', 'ARRAY aa - (bb - cc)', 1 - (7 - 4)), ('array a-(b+c)', 'ARRAY aa - (bb + cc)', 1 - (7 + 4)),
    ('array a-(b-(c-a))', 'ARRAY aa - (bb - (cc - aa))', 1 - (7 - (4 - 1))),
    ('array a-b-c', 'ARRAY aa - bb - cc', 1 - 7 - 4), ('array a*(b-c)', 'ARRAY aa*(bb - cc)', 1 * (7 - 4) + 2 * (0 - 6)),
    ('array (a+b)/(x*y)', 'ARRAY (aa + bb)/(xx*yy)', 8 / 6), ('array -a', 'ARRAY bb - (-aa)', 8),
    ('array x*(a+b)', 'ARRAY xx*(aa + bb)', 16),
]
ARRAYS = ''.join('define %s real[2][2]\n' % n for n in ('aa', 'bb', 'cc', 'dd')) + \
    'aa[1][1] := 1\naa[1][2] := 2\naa[2][1] := 3\naa[2][2] := 5\nbb[1][1] := 7\ncc[1][1] := 4\ncc[2][1] := 6\n'


def reported():
    d = work/'reported'
    d.mkdir()
    (d/'m.fe').write_text(MODEL % ('', '', '', ''))
    setup = ARRAYS
    for i, (_, source, _) in enumerate(REPORTED):
        if source.startswith('ARRAY '):
            setup += 'r%02d := { dd := %s; printf "@r%02d=%%.17g@\\n",dd[1][1] }\n' % (i, source[6:], i)
        else:
            setup += 'r%02d := { printf "@r%02d=%%.17g@\\n",%s }\n' % (i, i, source)
    probe = ''.join('r%02d\n' % i for i in range(len(REPORTED)))
    first = run('m.fe', setup + probe + 'dump "a.dmp"', d)
    again = run('a.dmp', probe, d)
    a, b = marks(first), marks(again)
    for i, (name, _, want) in enumerate(REPORTED):
        k = 'r%02d' % i
        printed = re.findall(r'\n%s := (\{ .*)' % k, body(d/'a.dmp'))[-1:]
        check(k in a and close(float(a[k]), want) and a[k] == b.get(k), name, (want, a.get(k), b.get(k), printed))


# ---- formulas in the datafile: these use coordinates and another lexer mode ----
FORMULAS = [
    ('x^(y^2)', lambda x, y, z: x ** (y ** 2)), ('(-x)^4', lambda x, y, z: x ** 4), ('(-x)^3', lambda x, y, z: -x ** 3),
    ('(-2)^y', lambda x, y, z: (-2) ** y), ('x*(y idiv z)', lambda x, y, z: x * (y // z)),
    ('(x < y) < z', lambda x, y, z: (x < y) < z), ('x < (y < z)', lambda x, y, z: x < (y < z)),
    ('x - (y - z)', lambda x, y, z: x - (y - z)), ('x/(y/z)', lambda x, y, z: x / (y / z)),
    ('x^(-y)', lambda x, y, z: x ** -y), ('-(x^2)*(-y)', lambda x, y, z: x * x * y),
]


def formulas():
    d = work/'formulas'
    d.mkdir()
    top = ''.join('quantity q%02d info_only method vertex_scalar_integral\nscalar_integrand: %s\n' % (i, f)
                  for i, (f, _) in enumerate(FORMULAS))
    names = ' ' + ' '.join('q%02d' % i for i in range(len(FORMULAS)))
    (d/'m.fe').write_text(MODEL % (top, names, names, names))
    probe = 'recalc\n' + ''.join('printf "@q%02d=%%.17g@\\n",q%02d.value\n' % (i, i) for i in range(len(FORMULAS)))
    first = run('m.fe', probe + 'dump "a.dmp"', d)
    again = run('a.dmp', probe, d)
    a, b = marks(first), marks(again)
    for i, (f, want) in enumerate(FORMULAS):
        k = 'q%02d' % i
        want = float(sum(want(*v) for v in VERTICES.values()))
        check(k in a and k in b and close(float(a[k]), want) and close(float(b[k]), want), 'datafile ' + f,
              (want, a.get(k), b.get(k), first[-200:] if k not in a else ''))


try:
    with ThreadPoolExecutor(8) as pool:
        jobs = [pool.submit(reported), pool.submit(formulas)]
        jobs.append(pool.submit(undefined))
        jobs += [pool.submit(marked, i) for i in range(len(MARKED))]
        parts = table()
        jobs += [pool.submit(session, 'table%d' % i, trees) for i, trees in enumerate(parts)]
        for j in jobs:
            j.result()
    print('table: %d expressions' % sum(map(len, parts)))
finally:
    shutil.rmtree(work, ignore_errors=True)
print('%d checks, %d failed' % (len(results), results.count(False)))
sys.exit(not results or False in results)
