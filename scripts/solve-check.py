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
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evsolve'))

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
# A vertex at the top of a ridge: stationary but unstable.
HILL = '''string
space_dimension 2
quantity hill energy method vertex_scalar_integral
scalar_integrand: 3 - x^2 + y^2
vertices
1 0 0 hill
2 5 0 fixed
3 6 0 fixed
edges
1 2 3 tension 0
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


@case
def unstable():
    out = run(HILL, 'solve\n' + SHOW, 'hill')
    yield 'status 3 on a hill', marks(out)[0].startswith('s=3 n=1'), out


@case
def failed():
    out = run((root/'fe'/'cube.fe').read_text(errors='replace'), 'solve\n%s\ng 5\nsolve\n%s' % (SHOW, SHOW), 'cube')
    m = marks(out)
    yield 'status 5 after an error', 'ERROR 1606' in out and m[0].startswith('s=5 n=0'), out
    yield 'and 0 when it then converges', m[1].startswith('s=0') and m[1].split()[2] == 'd=1', out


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


# Energy after g 10; g 2000 (T19 build), and by how much solve may be above it. Motion along the normals keeps the mesh, while g
# also slides vertices along the film, which lowers the energy of a mesh without making it a better surface.
FLUID = {
    'plug': ('research/aae518-project5/submission/p5_AR1.5_th40_plug.fe', 0.456417646183525, 0),
    'circleplug': ('research/jaron-2008/designs/circle-plug.fe', -1.06725758661375, 0),
    'tankring': ('gui/fluid/templates/09-tank-ring.fe', 1.60606626236313, 0),
    'sessile': ('gui/fluid/templates/01-sessile-drop.fe', 0.905637640478826, 1.2e-5),
    'bridge': ('gui/fluid/templates/05-plate-bridge.fe', 1.80080336863558, 2e-6),
}


@case
def fluid():
    def one(name):
        path, g2000, slack = FLUID[name]
        return name, g2000 + slack, run((root/path).read_text(errors='replace'), 'g 10\nsolve\n' + SHOW, name)
    with ThreadPoolExecutor(5) as inner:
        for name, limit, out in inner.map(one, FLUID):
            m = marks(out)
            energy = float(m[0].split('e=')[1]) if m else 1e30
            yield name + ' converges fast', bool(m) and m[0].startswith('s=0') and fast(decrements(out)), out
            yield name + ' is not above g 2000', energy <= limit, '%.12g above %.12g\n' % (energy, limit) + out


bad = 0
with ThreadPoolExecutor(6) as pool:
    for name, found in zip(CASES, pool.map(lambda f: list(f()), CASES.values())):
        for what, ok, out in found:
            bad += not ok
            print(('ok   ' if ok else 'FAIL ') + name + ': ' + what + ('' if ok else '\n' + out[-900:]), flush=True)
shutil.rmtree(work, ignore_errors=True)
print('all passed' if not bad else '%d FAILED' % bad)
sys.exit(bad > 0)
