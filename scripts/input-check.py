"""Check how values come in and go out: parameter files, attribute functions, printf near the end of the range and the order of top lines.

py -3 scripts/input-check.py <evolver CLI>
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

arg = argparse.ArgumentParser()
arg.add_argument('evolver')
exe = Path(arg.parse_args().evolver).resolve()
work = Path(tempfile.mkdtemp(prefix='evinput'))
results = []
CUBE = (Path(__file__).resolve().parents[1]/'fe'/'cube.fe').read_text()


def check(good, name, detail=''):
    results.append(bool(good))
    if not good:
        print('FAIL', name, str(detail)[-400:])


def run(commands, top=''):
    (work/'model.fe').write_text(top + CUBE)
    p = subprocess.run([str(exe), '-p1', 'model.fe'], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=work,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace')
    return p.stdout + (f'\nEXIT CODE {p.returncode}' if p.returncode else '')


def seen(text):
    """The words after each '~' that a command printed."""
    return re.findall(r'~ (\S+)', text)


# printf writes every finite number.
for form in ('%g', '%e', '%f', '%G', '%E'):
    for value in ('1.2e300', '-1.5e305', '1.7e308', '0.5'):
        text = run([f'printf "~ {form}\\n", {value}'])
        got = seen(text)
        check(len(got) == 1 and got[0] != '(NaN)' and abs(float(got[0])/float(value) - 1) < 1e-5,
              f'printf {form} of {value}', text)

# A letter command that asks for a number and gets something else keeps its value, and the next commands run.
for first, times in (('m', 1), ('{ m }', 1), ('{ m } 4', 4)):
    for answer in ('q', ')', 'vertex'):
        text = run([first, *[answer]*times, 'printf "~ %g\\n", scale'])
        got = seen(text)
        check('EXIT CODE' not in text and len(got) == 1 and float(got[0]) <= 1, f'{first} answered with {answer}', text)

# A parameter file: lines without a number and a value are skipped, numbers outside 0 to 999 are refused.
# The edges 1 and 2 of the cube are on a constraint whose energy is the value of each; edge 1 adds its x step, 2 its y step.
TOP = 'parameter pp parameter_file "p.par"\nconstraint 1 formula: x = x\nenergy: e1: pp e2: pp e3: 0\n'
for name, lines, energy, warns in (
        ('plain', '1 2.5\n2 1\n', 9.5, False),
        ('blank line', '1 2.5\n\n', 8.5, False),
        ('number alone', '1 2.5\n2\n', 8.5, False),
        ('words', '1 2.5\nnote\n', 8.5, False),
        ('negative number', '1 2.5\n-3 7\n', 8.5, True),
        ('number too high', '1 2.5\n1000 7\n', 8.5, True)):
    (work/'p.par').write_text(lines)
    text = run(['set edge constraint 1 where id <= 2', 'recalc', 'printf "~ %.17g\\n", total_energy'], TOP)
    got = seen(text)
    check(len(got) == 1 and abs(float(got[0]) - energy) < 1e-12 and ('WARNING 1677' in text) == warns
          and 'EXIT CODE' not in text, f'parameter file, {name}', text)

# Named methods and constraint projection use the value of the element being done, also past number 999.
(work/'p.par').write_text('1 2.5\n2 1\n')
TOP = ('parameter pp parameter_file "p.par"\nquantity qq energy method vertex_scalar_integral global\n'
       'scalar_integrand: pp\nconstraint 2 formula: z = pp\n')
text = run(['printf "~ %.17g\\n", qq.value', 'r; r; r; r; r', 'recalc', 'printf "~ %.17g\\n", qq.value',
            'set vertex constraint 2 where id == 1', 'printf "~ %.17g\\n", vertex[1].z'], TOP)
check(seen(text) == ['3.5', '3.5', '2.5'] and 'EXIT CODE' not in text, 'parameter file, method and projection', text)

# The first read of an attribute function runs it.
DEFINE = 'define edge attribute bbb real function { self.bbb := self.x + self.y + 1 }'
for read, value in (('print edge[1].bbb', '2'), ('printf "%g\\n", edge[2].bbb', '2'), ('print edge[1].bbb + 0', '2')):
    text = run([DEFINE, 'print "@"', read, 'print "@"'])
    got = re.findall(r'(?<![\w.])-?\d+(?![\w.])', text.split('@\n')[-2].replace('Enter command:', ''))
    check(got[-1:] == [value], f'first {read}', text[-600:])

# The order of symmetry_group "torus" and space_dimension does not matter.
for dim in (4, 2):
    rows = ''.join(' '.join('1' if i == j else '0' for j in range(dim)) + '\n' for i in range(dim))
    model = (f'symmetry_group "torus"\nspace_dimension {dim}\nstring\nperiods\n{rows}vertices\n1{" 0.1"*dim}\n2{" 0.5"*dim}\n'
             'edges\n1 1 2 wrap 0\n')
    (work/'torus.fe').write_text(model)
    p = subprocess.run([str(exe), '-p1', 'torus.fe'], input='printf "~ %.17g\\n", total_length\nq\nq\n', text=True, cwd=work,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace')
    got = seen(p.stdout)
    check(not p.returncode and len(got) == 1 and abs(float(got[0]) - 0.4*dim**0.5) < 1e-12, f'space_dimension {dim} after the torus group', p.stdout)

print(f'{len(results)} checks, {results.count(False)} failed')
raise SystemExit(not all(results))
