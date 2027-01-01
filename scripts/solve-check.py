"""Check the solve command: syntax, printing, dumps, names of the user, its variables, convergence and errors.

py -3 scripts/solve-check.py <evolver CLI>

solve shares a parser token with hessian_seek and is told apart by the lexer (solve_is_name() in datafile.lex).
A name "solve" that a file defines must therefore win over the command, wherever it is defined.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evsolve')) if '--interrupt' not in sys.argv else None

# A bent string. Its minimum is straight, with energy 2.
STRING = '''string
space_dimension 2
%s
vertices
1 0 0 fixed
2 .7 .4
3 1.2 .3
4 2 0 fixed
edges
1 1 2
2 2 3
3 3 4
'''
# Vertex k sits between two wells of depth DEPTH[k]: stationary but unstable. The wells are at x = 1 and x = -1.
def wells(depth):
    n = len(depth)
    return ('string\nspace_dimension 1\ndefine vertex attribute depth real\n'
            'quantity well energy method vertex_scalar_integral global\nscalar_integrand: depth*(x^2-1)^2\nvertices\n'
            + ''.join('%d 0 depth %g\n' % (k+1, d) for k, d in enumerate(depth))
            + '%d 5 fixed\n%d 6 fixed\nedges\n1 %d %d tension 0\n' % (n+1, n+2, n+1, n+2))


# A straight string over a ridge that pushes its middle to the side: energy 2 sqrt(1+y^2) - 3 y^2 + y^4.
RIDGE = '''string
space_dimension 2
quantity ridge energy method vertex_scalar_integral
scalar_integrand: -3*y^2 + y^4
vertices
1 -1 0 fixed
2 0 0 ridge
3 1 0 fixed
edges
1 1 2
2 2 3
'''
# A drop of area 1 above the wall y = 0, which only holds from below.
DROP = '''string
space_dimension 2
%s
constraint 1 nonnegative
formula: y = 0
vertices
1 0 0 constraint 1
2 1 0 constraint 1
3 1 1 constraint 1
4 0 1 constraint 1
edges
1 1 2 constraint 1
2 2 3 constraint 1
3 3 4 constraint 1
4 4 1 constraint 1
faces
1 1 2 3 4
bodies
1 1 volume 1 density %s
'''
SHOW = 'printf "@s=%g n=%g d=%d e=%.12f@\\n",solve_status,solve_steps,solve_decrement<1e-11,total_energy'
STEP = re.compile(r' \d+\. (?:length|area):')


def run(model, commands, name, files=None, flags=()):
    d = work/name
    d.mkdir()
    (d/'m.fe').write_text(model)
    for f, text in (files or {}).items():
        (d/f).write_text(text)
    p = subprocess.run([exe, '-p1', *flags, 'm.fe'], input=commands + '\nq\nq\n', text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, cwd=d, env=env, timeout=60, errors='replace')
    return p.stdout


def reload(name, commands):
    p = subprocess.run([exe, '-p1', 'd.dmp'], input=commands + '\nq\nq\n', text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, cwd=work/name, env=env, timeout=60, errors='replace')
    return p.stdout


def marks(out):
    """text between two @, but not in echoed or listed source"""
    return [m for line in out.split('\n') if 'print' not in line for m in re.findall(r'@([^@\n]*)@', line)]


CASES = {}


def case(f):
    CASES[f.__name__] = f
    return f


def clean(out):
    return not re.search(r'ERROR|WARNING|yntax', out)


@case
def syntax():
    out = run(STRING % '', 'solve\n%s\nsolve 40\n%s\nsolve 2+1; SOLVE\nsolve (5)' % (SHOW, SHOW), 'syntax')
    m = marks(out)
    yield 'converges to the straight string', len(m) == 2 and m[0].startswith('s=0') and m[0].endswith(' d=1 e=2.000000000000'), out
    yield 'no messages', clean(out), out
    yield 'one line for each step', len(STEP.findall(out)) == sum(map(int, re.findall(r'Steps: (\d+)', out))), out
    yield 'ran five times', out.count('Solve converged') == 5, out


@case
def limits():
    out = run(STRING % '', 'solve 0\n%s\nsolve 1\n%s' % (SHOW, SHOW), 'limits')
    m = marks(out)
    yield 'status 2 at the limit', len(m) == 2 and m[0].startswith('s=2 n=0') and m[1].startswith('s=2 n=1'), out
    for k, bad in enumerate(('-1', '2.5', '1e30')):
        out = run(STRING % '', 'solve %s\n%s' % (bad, SHOW), 'limits%d' % k)
        yield 'refuses ' + bad, 'ERROR 8780' in out and marks(out)[0].startswith('s=0 n=0'), out


@case
def messages():
    out = run(STRING % '', 'solve ,', 'messages1')
    yield 'syntax message of solve', 'Syntax: SOLVE' in out and 'HESSIAN_SEEK' not in out, out
    out = run(STRING % '', 'hessian_seek ,', 'messages2')
    yield 'syntax message of hessian_seek', 'Syntax: HESSIAN_SEEK ' in out and 'SOLVE' not in out, out
    out = run(STRING % '', 'sol\nsolv 3\nsolves', 'messages3')
    yield 'no shorter or longer word', len(re.findall(r'ERROR 23\d\d', out)) == 3, out


@case
def hessian_seek_unchanged():
    out = run(STRING % '', 'hessian_seek\nhessian_seek 1\nxx := { hessian_seek 2 }\nprint xx', 'seek')
    yield 'hessian_seek runs and prints', clean(out) and len(STEP.findall(out)) == 2 and 'hessian_seek 2' in out, out


@case
def area_normalized():
    # itdebug makes the solver test its residual with the product of matrix and step (FIX-701)
    out = run((root/'fe'/'mound.fe').read_text(), 'area_normalization on\nitdebug on\nr\nsolve', 'normalized')
    yield 'the product with the shifted matrix has the metric', 'Solve' in out and 'WARNING 2561' not in out, out


@case
def names_of_words():
    # Each spelling of a call; every one must run the command.
    lines = ['aa := { solve; }', 'aa', 'bb := { solve 7 }', 'bb', 'cc := solve', 'cc', 's :::= solve 4', 's',
             's :::= { solve; }', 's', 'if 1 then solve', 'if 0 then g else solve 9', 'do solve while 0',
             'for ( ii := 0 ; ii < 2 ; ii++ ) solve', 'for ( ii := 0 ; ii < 2 ; ii++ ) { solve 3; }',
             'procedure pp(integer nn) { solve nn; solve (nn); }', 'pp(6)', 'quiet on; solve; quiet off',
             'solve;solve', '{ solve } 2']
    out = run(STRING % '', '\n'.join(lines), 'words')
    # aa bb cc s s then else do for*2 for*2 pp*2 pair block*2
    yield 'every place of a command', clean(out) and out.count('Solve converged') == 18, '%d\n' % out.count(
        'Solve converged') + out


@case
def read_section():
    out = run(STRING % '' + 'read\nrelax := { g 2; solve 30; if solve_status == 0 then printf "@x@\\n" }\nrelax\n', '', 'read')
    yield 'in the read section', clean(out) and marks(out) == ['x'], out
    out = run(STRING % '', 'read "c.cmd"', 'file', {'c.cmd': 'procedure run_it()\n{ solve 20;\n  %s\n}\nrun_it();\n' % SHOW})
    yield 'in a command file', clean(out) and marks(out)[0].startswith('s=0'), out


@case
def printing_and_dump():
    defs = 'aa := { solve; g 2 }\nbb := { solve 3+4*2 }\nprocedure pp(integer nn) { solve nn; }\ncc := { if solve_status then solve 5 else solve }\n'
    out = run(STRING % '', defs + 'print aa\nprint bb\ndump "d.dmp"\n', 'dump')
    text = (work/'dump'/'d.dmp').read_text()
    yield 'prints the command', clean(out) and '{ solve;' in out and '{ solve 11' in out, out
    yield 'dump has solve', len(re.findall(r'\bsolve\b', text)) == 5 and 'hessian_seek' not in text, text
    shutil.copy(work/'dump'/'d.dmp', work/'dump'/'first.dmp')
    out = reload('dump', 'aa\n%s\nbb\npp(8)\ncc\ndump "e.dmp"' % SHOW)
    yield 'reloaded procedures run', clean(out) and out.count('Solve converged') == 4, out
    out = reload('dump', 'dump "e.dmp"')
    tail = lambda f: re.sub(r'^//.*\n', '', (work/'dump'/f).read_text(), flags=re.M)
    yield 'second dump is the same', tail('d.dmp') == tail('e.dmp'), out


# ---- the user's own solve: file top, commands, marks expected
OWN = {
    'procedure in one line': ('', 'procedure solve() { printf "@mine@\\n"; }\nsolve();\nsolve()', ['mine'] * 2),
    'procedure with an argument': ('', 'procedure solve(real solve_tol) { printf "@%g@\\n",solve_tol; }\nsolve(3);', ['3']),
    'recursive procedure': ('', 'procedure solve(integer nn) { printf "@%d@\\n",nn; if nn > 0 then solve(nn-1); }\nsolve(2);',
                            ['2', '1', '0']),
    'function': ('', 'function real solve(real aa) { return 2*aa; }\nprintf "@%g@\\n",solve(4)', ['8']),
    'command': ('', 'solve := { printf "@mine@\\n" }\nsolve\nsolve; solve\naa := { solve }\naa\nsolve 2', ['mine'] * 6),
    'variable': ('', 'solve := 3\nsolve := solve + 1\nsolve += 2; printf "@%g@\\n",solve', ['6']),
    'variable without blanks': ('', 'solve:=3; printf "@%g@\\n",solve', ['3']),
    'line break before the sign': ('', 'aa := { solve\n  := 3; printf "@%g@\\n",solve; }\naa', ['3']),
    'string': ('', 'solve := "text"\nprintf "@%s@\\n",solve', ['text']),
    'permanent variable': ('', 'solve ::= 5\nprintf "@%g@\\n",solve', ['5']),
    'set': ('', 'set solve 7\nprintf "@%g@\\n",solve', ['7']),
    'upper case': ('', 'Solve := 3\nprintf "@%g@\\n",SOLVE', ['3']),
    'definition': ('', 'define solve real\nsolve := 4\nprintf "@%g@\\n",solve', ['4']),
    'array': ('', 'define solve real[3]\nsolve[2] := 4\nprintf "@%g@\\n",solve[2]', ['4']),
    'local variable': ('', 'aa := { local solve; solve := 5; printf "@%g@\\n",solve; }\naa', ['5']),
    'counter of a loop': ('', 'for ( solve := 0 ; solve < 2 ; solve++ ) { printf "@%g@\\n",solve; }', ['0', '1']),
    'argument': ('', 'function real ff(real solve) { return solve*3; }\nprintf "@%g@\\n",ff(2)', ['6']),
    'name in foreach': ('', 'foreach vertex solve where solve.id == 2 do printf "@%d@\\n",solve.id', ['2']),
    'attribute': ('', 'define vertex attribute solve real\nset vertex solve 2\nprintf "@%g@\\n",sum(vertex,solve)', ['8']),
    'parameter in the file': ('parameter solve = 3', 'printf "@%g@\\n",solve\nsolve := 4\nprintf "@%g@\\n",solve', ['3', '4']),
    'parameter in a formula': ('parameter solve = 3\nconstraint 1\nformula: x = solve', 'printf "@%g@\\n",solve', ['3']),
    'quantity in the file': ('quantity solve info_only method edge_length global',
                             'recalc; printf "@%d@\\n",solve.value > 2', ['1']),
}


@case
def own_names():
    def one(k, name):
        top, commands, wanted = OWN[name]
        out = run(STRING % top, commands + '\ndump "d.dmp"', 'own%d' % k, flags=('-w',) if top else ())
        ok = clean(out) and marks(out) == wanted and 'Solve ' not in out
        yield name, ok, out
        if ok:
            out = reload('own%d' % k, 'g')
            yield name + ', reloaded', clean(out) and '1. length' in out and 'Solve ' not in out, out
    with ThreadPoolExecutor(4) as inner:
        for r in inner.map(lambda t: list(one(*t)), enumerate(OWN)):
            yield from r


@case
def own_name_reloaded():
    run(STRING % '', 'solve := { printf "@mine@\\n" }\naa := { solve; solve }\ndump "d.dmp"', 'ownload')
    out = reload('ownload', 'solve\naa')
    yield 'dumped command solve runs', clean(out) and marks(out) == ['mine'] * 3, out
    # The right side of a new name cannot use the name, as before solve was a command.
    out = run(STRING % '', 'solve := { g 2; solve }', 'ownself')
    yield 'solve in its own definition is an error', 'ERROR 23' in out and 'Solve ' not in out, out
    # After the next surface the word is the command again.
    out = run(STRING % '', 'solve := 3\nload "n.fe"\nsolve\n' + SHOW, 'ownnext', {'n.fe': STRING % ''})
    yield 'command again after a load', marks(out)[-1:] and marks(out)[-1].startswith('s=0'), out


@case
def is_defined():
    out = run(STRING % '', 'printf "@%d %d %d@\\n",is_defined("solve"),is_defined("hessian_seek"),is_defined("solvex")\nsolve', 'isdef')
    yield 'is_defined as for other commands', marks(out) == ['1 1 0'] and 'Solve converged' in out, out


@case
def variables():
    out = run(STRING % '', '%s\nsolve\nprint solve_status\naa := solve_steps + solve_status\nprint aa\nload "m.fe"\n%s' % (SHOW, SHOW), 'vars')
    m = marks(out)
    yield 'zero at the start and after a load', len(m) == 2 and all(x.startswith('s=0 n=0 d=1') for x in m), out
    for v in ('solve_status', 'solve_steps', 'solve_decrement'):
        out = run(STRING % '', v + ' := 3', v)
        yield v + ' is read-only', 'ERROR 1414' in out, out


def number(mark, name):
    return float(re.search(r'\b%s=(\S+)' % name, mark).group(1))


@case
def unstable():
    out = run(RIDGE, 'solve\n%s\nprintf "@y=%%.12g@\\n",abs(vertex[2].y)' % SHOW, 'ridge')
    # 2y/sqrt(1+y^2) - 6y + 4y^3 = 0
    low, high = 0.5, 2.0
    for _ in range(80):
        y = (low+high)/2
        low, high = (y, high) if 2/(1+y*y)**.5 - 6 + 4*y*y < 0 else (low, y)
    m = marks(out)
    yield 'a string leaves the ridge', m[0].startswith('s=0') and abs(number(m[1], 'y') - y) < 1e-6, out
    yield 'and is lower', abs(number(m[0], 'e') - (2*(1+y*y)**.5 - 3*y*y + y**4)) < 1e-10, out
    out = run(wells([1, 2, 3]), 'solve\n' + SHOW, 'wells3')
    yield 'leaves three unstable states', marks(out)[0].startswith('s=0') and abs(number(marks(out)[0], 'e')) < 1e-10, out
    # The way down gains 2.5e-9, which is less than the roundoff allowance at this energy.
    out = run(wells([1]).replace('depth*(x^2-1)^2', '1e4 + x^4 - 1e-4*x^2'), 'solve\n' + SHOW, 'shallow')
    yield 'status 3 where no way down shows', marks(out)[0].startswith('s=3 n=1') and 'not a minimum' in out, out


@case
def pressures():
    out = run((root/'fe'/'cube.fe').read_text(errors='replace'), 'r\nsolve\n%s\ng 5\nsolve\n%s\nprintf "@vol=%%.12g@\\n",body[1].volume' % (SHOW, SHOW), 'cube')
    m = marks(out)
    yield 'needs no g before', clean(out) and m[0].startswith('s=0') and m[1].startswith('s=0'), out
    yield 'the volume is right', abs(number(m[2], 'vol') - 1) < 1e-9, out
    out = run((root/'fe'/'cube.fe').read_text(errors='replace'), 'solve 0\n%s\nhessian' % SHOW, 'cube0')
    yield 'no steps with limit 0', marks(out)[0].startswith('s=2 n=0') and 'ERROR 1606' in out, out


TOUCH = 'printf "@on=%d low=%.9g vol=%.9g@\\n",sum(vertex,y<1e-9),min(vertex,y),body[1].volume'


@case
def contacts():
    """hessian_normal off, since a mesh that may only move along its normals has other minima on each side of a wall."""
    free = run((DROP % ('', '0')).replace('constraint 1 nonnegative\nformula: y = 0\n', '').replace(' constraint 1', ''),
               'hessian_normal off\nr 2\nsolve\n' + SHOW, 'free')
    e0 = number(marks(free)[0], 'e')
    yield 'counts the zero eigenvalues of a free drop', 'free to slide: 3' in free and marks(free)[0].startswith('s=0'), free
    out = run(DROP % ('', '0'), 'hessian_normal off\nr 2\n%s\nsolve\n%s\n%s' % (TOUCH, SHOW, TOUCH), 'leaves')
    m = marks(out)
    yield 'a drop leaves the wall', m[1].startswith('s=0') and number(m[0], 'on') == 5 and number(m[2], 'on') <= 1, out
    yield 'and is as free as without it', abs(number(m[1], 'e') - e0) < 1e-9, out
    out = run(DROP % ('gravity_constant 1', '3'), 'hessian_normal off\nr 2\nsolve\n%s\n%s\ng 500\n%s' % (SHOW, TOUCH, SHOW), 'sits')
    m = marks(out)
    yield 'a heavy drop stays on it', m[0].startswith('s=0') and number(m[1], 'on') >= 2 and number(m[1], 'low') > -1e-9, out
    yield 'g finds nothing lower', number(m[2], 'e') > number(m[0], 'e') - 1e-7, out
    lifted = (DROP % ('gravity_constant 1', '3')).replace('2 1 0 c', '2 1 .2 c').replace('1 0 0 c', '1 0 .2 c').replace(
        '3 1 1 c', '3 1 1.2 c').replace('4 0 1 c', '4 0 1.2 c')
    out = run(lifted, 'hessian_normal off\nr 2\n%s\nsolve\n%s\n%s' % (TOUCH, SHOW, TOUCH), 'falls')
    n = marks(out)
    yield 'one above the wall reaches it', number(n[0], 'on') == 0 and n[1].startswith('s=0') and number(n[2], 'on') >= 2, out
    yield 'in the same state', abs(number(n[1], 'e') - number(m[0], 'e')) < 1e-6, out


QUALITY = 'printf "@low=%.9g all=%d@\\n",min(facet,area),facet_count'


@case
def slides():
    """Vertices also move along the film at the end, but no facet is squeezed to nothing."""
    # g squeezes facets of the catenoid to 1e-7, so it can go on for longer there
    for name, model, start, more in (('sphere', 'cube.fe', 'r 2\ng 5', 1e-6), ('mound', 'mound.fe', 'r 2\ng 5', 1e-6),
                               ('curved', 'cube.fe', 'r 2\ng 5\nM 2\ng 5', 1e-6), ('film', 'cat.fe', 'r 2\ng 5', 5e-4)):
        text = (root/'fe'/model).read_text(errors='replace')
        out = run(text, '%s\n%s\nsolve\n%s\n%s\nprintf "@normal=%%d@\\n",hessian_normal\nconj_grad on\ng 400\n%s' % (
            start, QUALITY, SHOW, QUALITY, SHOW), 'slide_' + name)
        m = marks(out)
        ok = len(m) == 5
        yield name + ' converges', ok and m[1].startswith('s=0') and clean(out), out
        yield name + ' leaves next to nothing to g', ok and number(m[4], 'e') > number(m[1], 'e')*(1-more), out
        yield name + ' keeps its facets', ok and number(m[2], 'low') > number(m[0], 'low')/8, out
        yield name + ' keeps hessian_normal', ok and m[3] == 'normal=1', out
    out = run(STRING % '' + 'read\nr 3\n', 'solve\n%s\nprintf "@short=%%.9g@\\n",min(edge,length)' % SHOW, 'slide_string')
    m = marks(out)
    yield 'string', m[0].endswith('e=2.000000000000') and number(m[1], 'short') > 0.01, out
    text = (root/'fe'/'cube.fe').read_text(errors='replace')
    for limit in (3, 8, 14):
        out = run(text, 'r 2\ng 5\nsolve %d\n%s' % (limit, SHOW), 'slide_limit%d' % limit)
        # each of the up to 4 slides may take as many steps again
        yield 'limit of %d' % limit, number(marks(out)[0], 'n') <= 5*limit and clean(out), out


@case
def no_hessian():
    out = run((root/'fe'/'knotty.fe').read_text(errors='replace'), 'set_insul\nset_hooke\ng 60\nsolve 200\n' + SHOW, 'knot')
    m = marks(out)[-1]
    yield 'knot converges with gradient steps', m.startswith('s=1') and 'converged with gradient steps' in out, out
    yield 'says why in one line', out.count('Solve uses gradient steps: Method edge_knot_energy has no Hessian') == 1, out
    out = run(STRING % '', 'scale := .3\nsolve\n%s\nprintf "@%%g %%d %%d@\\n",scale,conj_grad,'
              'solve_steps' % SHOW, 'noconvert', flags=('-a-',))
    m = marks(out)
    yield 'string without conversion', m[0].startswith('s=1') and m[0].endswith('e=2.000000000000'), out
    yield 'settings are back', m[1].startswith('0.3 0 '), out
    out = run((root/'fe'/'knotty.fe').read_text(errors='replace'), 'set_insul\nset_hooke\ng 60\n%s\nsolve 3\n%s' % (SHOW, SHOW), 'knot2')
    m = marks(out)[-2:]
    yield 'step limit holds for gradient steps', m[1].startswith('s=2 n=3') and number(m[1], 'e') < number(m[0], 'e'), out


# sqcurve_string and sqcurve_string_marked have a Hessian only for power 2 (FIX-597).
@case
def curvature_power():
    def model(line, head=''):
        return STRING.replace('1 1 2\n2 2 3\n3 3 4', '1 1 2 mark\n2 2 3 mark\n3 3 4 mark').replace(' mark', ' sqcurve_string_mark 1') % (
            head + 'define edge attribute sqcurve_string_mark integer\nquantity bend energy method ' + line)
    for k, (what, line, head, before, gradient) in enumerate((
            ('default', 'sqcurve_string global', '', '', False),
            ('parameter_1 2', 'sqcurve_string global parameter_1 2', 'parameter curvature_power = 3\n', '', False),
            ('parameter_1 3', 'sqcurve_string global parameter_1 3', '', '', True),
            ('parameter_1 1.5', 'sqcurve_string global parameter_1 1.5', '', '', True),
            ('global 3', 'sqcurve_string global', 'parameter curvature_power = 3\n', '', True),
            ('global set to 3', 'sqcurve_string global', '', 'curvature_power := 3', True),
            ('global set to 2', 'sqcurve_string global', 'parameter curvature_power = 3\n', 'curvature_power := 2', False),
            ('modulus 0', 'sqcurve_string global parameter_1 3', '', 'bend.modulus := 0', False),
            ('marked', 'sqcurve_string_marked global', '', '', False),
            ('marked 3', 'sqcurve_string_marked global parameter_1 3', '', '', True),
            ('marked global 3', 'sqcurve_string_marked global', '', 'curvature_power := 3', True))):
        out = run(model(line, head), '%s\nsolve 200\n%s' % (before, SHOW), 'power%d' % k)
        says = 'has a Hessian only for curvature power 2' in out
        yield 'curvature power, ' + what, says == gradient and clean(out) and marks(out)[-1].startswith('s=%d' % gradient), out
        yield 'straight, ' + what, abs(number(marks(out)[-1], 'e') - 2) < 1e-6, out


# The energy has a kink at its minimum, where the Hessian says nothing about it.
KINK = '''string
space_dimension 2
quantity kink energy method vertex_scalar_integral
scalar_integrand: abs(x-.3) + .1*x^2 + y^2
vertices
1 .5 .4 kink
2 5 0 fixed
3 6 0 fixed
edges
1 2 3 tension 0
'''


@case
def falls_back():
    out = run(KINK, '%s\nsolve\n%s' % (SHOW, SHOW), 'kink')
    m = marks(out)
    yield 'gradient steps after three rounds', 'Newton steps do not lower the energy' in out, out
    yield 'still ends near the minimum', number(m[1], 'e') < 0.05, out
    yield 'never above the start', number(m[1], 'e') < number(m[0], 'e'), out


def interrupted(model, commands, after):
    """Run in the directory of model and press Ctrl-C when step `after` is printed. Runs in a process of its own: Windows sends
    Ctrl-C to all processes of a console."""
    windows = os.name == 'nt'
    if windows:
        import ctypes
        ctypes.windll.kernel32.SetConsoleCtrlHandler(None, False)  # children inherit whether Ctrl-C is ignored
    p = subprocess.Popen([exe, '-p1', model], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
    p.stdin.write((commands + '\nq\nq\n').encode())
    p.stdin.flush()
    sent = False
    for line in p.stdout:
        sys.stdout.write(line.decode(errors='replace').replace('\r\n', '\n'))
        if not sent and re.search(rb'(?:^| )%d\. (?:length|area):.*decrement' % after, line):
            sent = True
            if windows:
                ctypes.windll.kernel32.SetConsoleCtrlHandler(None, True)
                ctypes.windll.kernel32.GenerateConsoleCtrlEvent(0, 0)
            else:
                p.send_signal(signal.SIGINT)
    p.stdin.close()
    p.wait()


@case
def stops():
    """The sleeve pinches off, so without a stop solve would go on."""
    sleeve = root/'research/aae518-project5/submission/p5_AR1.5_th40_sleeve.fe'
    state = 'recalc\nprintf "@e=%.12f vol=%d@\\n",total_energy,max(body where volfixed,abs(volume-target)/target) < 1e-4'
    for after in (2, 6):
        d = work/('stop%d' % after)
        d.mkdir()
        shutil.copy(sleeve, d/'m.fe')
        p = subprocess.run([sys.executable, __file__, exe, '--interrupt', str(after),
                            'g 10\nsolve 100000\n%s\n%s\nsolve 3\n%s' % (SHOW, state, SHOW)], stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, cwd=d, timeout=60, errors='replace',
                           creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        out, m = p.stdout, marks(p.stdout)
        steps = re.findall(r'energy: +(\S+)  scale: \S+  decrement', out.split('Solve stopped')[0])
        yield 'status 4 after step %d' % after, ('Solve stopped by the user' in out and len(m) == 3 and
                                                 m[0].startswith('s=4 n=%d ' % len(steps)) and after <= len(steps) < after+20), out
        yield 'the surface is that of the last step', len(m) == 3 and abs(number(m[1], 'e') - float(steps[-1])) < 1e-9 and \
            m[1].endswith('vol=1'), out
        yield 'and solve can go on', len(m) == 3 and m[2].startswith('s=2 n=3') and number(m[2], 'e') < number(m[1], 'e'), out


# The energy of vertex 2 cannot be evaluated beyond x = LIMIT, and Newton steps go there.
EDGE = '''string
space_dimension 2
quantity edge_of_range energy method vertex_scalar_integral
scalar_integrand: 0.01*sqrt(LIMIT-x) - 3*x
vertices
1 0 0 fixed
2 .5 .3 edge_of_range
3 .6 .9
4 2 0 fixed
edges
1 1 2
2 2 3
3 3 4
'''


@case
def errors():
    """An error inside a step must leave the last accepted surface, all settings and the conjugate gradient."""
    start = 'convert_to_quantities\nconj_grad on\nm .001\ng 4\n'
    state = 'printf "@%.17g %.17g %.17g %.17g %.17g@\\n",total_energy,vertex[2].x,vertex[2].y,vertex[3].x,scale\n'
    first = EDGE.replace('LIMIT', '0.6')
    out = run(first, start + state + 'solve\n' + state + SHOW + '\ng 3\n' + state, 'error1')
    m = marks(out)
    yield 'error in the first step', out.count('ERROR 1263') == 1 and len(m) == 4 and m[2].startswith('s=5 n=0'), out
    yield 'nothing has changed', m[0] == m[1], out
    yield 'g continues as without solve', m[3:] == marks(run(first, start + 'g 3\n' + state, 'error2')), out
    out = run(EDGE.replace('LIMIT', '1.0'), start + 'solve\n' + state + SHOW, 'error3')
    m, steps = marks(out), re.findall(r'energy: +(\S+)  scale: \S+  decrement', out)
    yield 'error in a later step', out.count('ERROR 1263') == 1 and len(steps) > 3 and m[1].startswith('s=5 n=%d' % len(steps)), out
    yield 'the last accepted surface is back', abs(float(m[0].split()[0]) - float(steps[-1])) < 1e-13, out


def decrements(out):
    return [float(x) for x in re.findall(r'decrement: (\S+)', out)]


def fast(d):
    """quadratic convergence of the last three steps, down to roundoff"""
    return len(d) > 2 and all(b < 1e-15 or b < a/100 for a, b in zip(d[-3:], d[-2:]))


@case
def settings():
    out = run((root/'fe'/'cube.fe').read_text(errors='replace'), 'r 3\ng 5\nm .123\nconj_grad on\nsolve\n%s\n'
              'printf "@%%g %%g %%g@\\n",scale,conj_grad,hessian_normal' % SHOW, 'settings')
    m = marks(out)
    energy = [float(x) for x in re.findall(r'energy: +(\S+)  scale: \S+  decrement', out)]
    yield 'converges fast', m[0].startswith('s=0') and fast(decrements(out)), out
    yield 'the energy never rises', all(b <= a + 1e-13 for a, b in zip(energy, energy[1:])), out
    yield 'step scale and toggles stay', m[1] == '0.123 1 1', out


# Energy after g 10; g 2000 (T19 build)
FLUID = {
    'plug': ('research/aae518-project5/submission/p5_AR1.5_th40_plug.fe', 0.456417646183525),
    'circleplug': ('research/jaron-2008/designs/circle-plug.fe', -1.06725758661375),
    'tankring': ('gui/fluid/templates/09-tank-ring.fe', 1.60606626236313),
    'sessile': ('gui/fluid/templates/01-sessile-drop.fe', 0.905637640478826),
    'bridge': ('gui/fluid/templates/05-plate-bridge.fe', 1.80080336863558),
}


@case
def fluid():
    def one(name):
        path, g2000 = FLUID[name]
        return name, g2000, run((root/path).read_text(errors='replace'), 'g 10\nsolve\n' + SHOW, name)
    with ThreadPoolExecutor(5) as inner:
        for name, limit, out in inner.map(one, FLUID):
            m = marks(out)
            energy = float(m[0].split('e=')[1]) if m else 1e30
            yield name + ' converges fast', bool(m) and m[0].startswith('s=0') and fast(decrements(out)), out
            yield name + ' is not above g 2000', energy <= limit, '%.12g above %.12g\n' % (energy, limit) + out


if '--interrupt' in sys.argv:
    interrupted('m.fe', sys.argv[4], int(sys.argv[3]))
    sys.exit()
bad = 0
with ThreadPoolExecutor(6) as pool:
    for name, found in zip(CASES, pool.map(lambda f: list(f()), CASES.values())):
        for what, ok, out in found:
            bad += not ok
            print(('ok   ' if ok else 'FAIL ') + name + ': ' + what + ('' if ok else '\n' + out[-900:]), flush=True)
shutil.rmtree(work, ignore_errors=True)
print('all passed' if not bad else '%d FAILED' % bad)
sys.exit(bad > 0)
