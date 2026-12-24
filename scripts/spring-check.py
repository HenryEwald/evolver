"""Compare hooke_energy, hooke2_energy and hooke3_energy with the exact energy, force and stiffness of one spring.

py -3 scripts/spring-check.py <evolver CLI>
"""
from concurrent.futures import ThreadPoolExecutor
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evspring'))
NUMBER = r'[-+]?(?:\d[\d.]*(?:e[-+]?\d+)?|nan|inf)'
SIZE = 'define edge attribute hooke_size real\n'


def model(method, end, power=2.0, rest=None, head='', one_free=True):
    """One edge from the origin. rest None leaves the rest length to the program."""
    value = ''
    if rest is not None and method == 'hooke':
        head += f'parameter hooke_length = {rest!r}\n'
    elif rest is not None:
        head += SIZE
        value = f'hooke_size {rest!r}'
    return (f'space_dimension 2\nparameter {method}_power = {power!r}\n{head}'
            f'quantity spring energy method {method}_energy global\nvertices\n1 0 0 {"fixed" if one_free else ""}\n'
            f'2 {end[0]!r} {end[1]!r}\nedges\n1 1 2 {value}\n')


def run(name, text, commands):
    folder = Path(tempfile.mkdtemp(prefix=re.sub(r'[^\w.]+', '-', name) + '-', dir=work))
    (folder/'m.fe').write_text(text)
    p = subprocess.run([exe, '-p1', 'm.fe'], input='\n'.join(commands) + '\nq\nq\n', text=True, cwd=folder, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, errors='replace')
    return p.stdout


ENERGY = ['printf "@e=%.15g\\n",spring.value']
FORCE = ['m 0', 'g 1', 'printf "@f=%.15g @f=%.15g\\n",vertex[2].__force[1],vertex[2].__force[2]']


def got(tag, text):
    return [float(x) for x in re.findall(f'@{tag}=({NUMBER})', text)]


def eigenvalues(text):
    return sorted(float(x) for x in re.findall(rf'^\s+\d+\.\s+({NUMBER})\s*$', text, re.M))


def law(method, d, rest, power):
    """Energy and its first two derivatives by the length."""
    x, c = d - rest, 0.5/rest if method == 'hooke3' else 1.0
    if power == 0:
        return -math.log(abs(x)), -1/x, 1/x**2
    if x == 0:
        return 0.0, 0.0, 2*c if power == 2 else 0.0
    a, s = abs(x), math.copysign(1, x)
    return c*a**power, c*power*a**(power-1)*s, c*power*(power-1)*a**(power-2)


def near(a, b, bound):
    return len(a) == len(b) and all(abs(x - y) <= bound*max(1, *map(abs, b)) for x, y in zip(a, b))


cases = {}


def exact(method, d, rest, power, one_free=True, head='', want=None):
    angle = 0.4 if d != rest else 0.0     # along the axis the length at rest is exact
    end = (d*math.cos(angle), d*math.sin(angle))
    name = f"{method} power {power:g} rest {rest:g} length {d:.9g}{'' if one_free else ' both free'}{' one-sided' if head else ''}"

    def check():
        e, e1, e2 = want or law(method, d, rest, power)
        across = e1/d if d else e2
        n = 2 if one_free else 4
        text = run(name, model(method, end, power, rest, head, one_free),
                   ENERGY + FORCE + ['hessian_normal off', f'ritz(-1000.5,{n})'])
        eig = sorted([e2, across]) if one_free else sorted([0, 0, 2*e2, 2*across])
        force = [-e1*math.cos(angle), -e1*math.sin(angle)]
        good = 'ERROR' not in text and near(got('e', text), [e], 1e-13) and near(got('f', text), force, 1e-8) \
            and near(eigenvalues(text), eig, 1e-7)
        return good, f'want {e} {force} {eig}, got {got("e", text)} {got("f", text)} {eigenvalues(text)}'
    cases[name] = check


for m in ('hooke', 'hooke2', 'hooke3'):
    for length in (2.0, 2 + 1e-6, 2 - 1e-6, 2.5, 1.2):
        exact(m, length, 2.0, 2.0)
        exact(m, length, 2.0, 2.0, one_free=False)
    for p in (3.0, 1.0, 1.5, 0.0, -1.0):
        for length in (2.5, 1.2) + ((2.0,) if p > 0 else ()):
            exact(m, length, 2.0, p)
for m in ('hooke', 'hooke2'):             # zero rest length: the energy is length^p
    for p in (2.0, 3.0):
        exact(m, 1.5, 0.0, p)
        exact(m, 0.0, 0.0, p)
FLAG = 'parameter frickenhaus_flag = 1\n'
exact('hooke3', 1.2, 2.0, 2.0, head=FLAG, want=(0, 0, 0))
exact('hooke3', 0.0, 2.0, 2.0, head=FLAG, want=(0, 0, 0))
exact('hooke3', 2.5, 2.0, 2.0, head=FLAG)


def stops(name, text, energy, number, commands=()):
    """The energy is right, and force and Hessian stop with the numbered error."""
    def check():
        out = {k: run(f'{name} {k}', text, [*commands, 'print spring.value', *c])
               for k, c in (('force', FORCE[:2]), ('hessian', ['hessian_normal off', 'ritz(-1000.5,2)']))}
        good = all(re.search(rf'command:\s+{energy:g}\s', t) and f'ERROR {number}' in t for t in out.values())
        return good, {k: t[-300:] for k, t in out.items()}
    cases[name] = check


for m in ('hooke', 'hooke2', 'hooke3'):
    for p in (0.0, -1.0):
        stops(f'{m} power {p:g} at rest', model(m, (2.0, 0.0), p, 2.0), math.inf, 8762)
    stops(f'{m} collapsed', model(m, (0.0, 0.0), 2.0, 1.0), 0.5 if m == 'hooke3' else 1.0, 8763)


def says(name, text, commands, wanted, values=()):
    def check():
        out = run(name, text, commands)
        return all(w in out for w in wanted) and ('ERROR' in ''.join(wanted) or 'ERROR' not in out) and got('e', out) == list(values), out[-1500:]
    cases[name] = check


says('hooke3 zero size on load', model('hooke3', (1.0, 0.0), 2.0, 0.0), [], ['ERROR 2143'])
for what, commands in (('energy', ['recalc']), ('force', FORCE[:2]), ('hessian', ['hessian_normal off', 'ritz(-1,2)'])):
    says(f'hooke3 zero size, {what}', model('hooke3', (1.0, 0.0), 2.0, 1.0),
         ['autorecalc off', 'set edge hooke_size 0', *commands], ['ERROR 2143'])
SHOW = ['printf "@e=%.15g @e=%.15g\\n",spring.value,edge[1].hooke_size']
for m in ('hooke2', 'hooke3'):
    says(f'{m} size not declared', model(m, (3.0, 4.0)), SHOW, [], (0, 5))
says('hooke2 size declared, no value', model('hooke2', (3.0, 4.0), head=SIZE), SHOW, [], (25, 0))

# The manual's examples and its redefined r, on a film whose refinement makes new edges.
CUBE = (root/'fe'/'cube.fe').read_text().split('\nread')[0]
for m, off, on in (('hooke2', '', ''), ('hooke3', 'slinky.modulus := 0;', 'slinky.modulus := 1')):
    head = (SIZE if off else '') + f'quantity slinky energy modulus {0 if off else 1} method {m}_energy global\n'
    says(f'{m} manual example', head + CUBE + '\nread\nr;r;set edge hooke_size length\n' + on + '\n',
         ["r :::= { %s 'r'; set edge hooke_size hooke_size/2; \\\nset edge hooke_size length where hooke_size == 0; %s }"
          % (off, on), 'recalc', 'printf "@e=%.12g\\n",slinky.value', 'r', 'recalc',
          'printf "@e=%g @e=%d\\n",abs(slinky.value) < 1e-12,sum(edge,hooke_size == 0)', 'g', 'hessian_seek', 'print "end"'],
         ['end'], (0, 1, 0))

with ThreadPoolExecutor(12) as pool:
    results = {n: pool.submit(c) for n, c in cases.items()}
failed = 0
for n, r in results.items():
    good, detail = r.result()
    failed += not good
    print('pass' if good else 'FAIL', n, '' if good else detail)
print(f'{len(cases) - failed} of {len(cases)} pass')
sys.exit(failed > 0)
