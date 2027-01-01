"""Check how values come in and go out: parameter files, attribute functions and printf near the end of the range.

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

# The first read of an attribute function runs it.
DEFINE = 'define edge attribute bbb real function { self.bbb := self.x + self.y + 1 }'
for read, value in (('print edge[1].bbb', '2'), ('printf "%g\\n", edge[2].bbb', '2'), ('print edge[1].bbb + 0', '2')):
    text = run([DEFINE, 'print "@"', read, 'print "@"'])
    got = re.findall(r'(?<![\w.])-?\d+(?![\w.])', text.split('@\n')[-2].replace('Enter command:', ''))
    check(got[-1:] == [value], f'first {read}', text[-600:])

print(f'{len(results)} checks, {results.count(False)} failed')
raise SystemExit(not all(results))
