"""Compare the forces of the legacy curvature energies with finite differences of the energy.

py -3 scripts/curvature-check.py <evolver CLI>

The surface is a small closed octahedron, alone and with a flat patch whose middle vertex comes first.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
work = Path(tempfile.mkdtemp(prefix='evcurve'))
OCTA = [(1, 0, 0), (.1, 1.2, 0), (-1.1, .2, .1), (0, -1, .2), (.2, .1, 1), (0, 0, -1.3)]
OCTA_F = [(1, 2, 5), (2, 3, 5), (3, 4, 5), (4, 1, 5), (2, 1, 6), (3, 2, 6), (4, 3, 6), (1, 4, 6)]
FLAT = [(5, 0, 0), (6, 0, 0), (5, 1, 0), (4, 0, 0), (5, -1, 0)]
FLAT_F = [(1, 2, 3), (1, 3, 4), (1, 4, 5), (1, 5, 2)]


def model(head, flat=False, scale=1.0, vertex='', fixed=0, on=None):
    points, faces = list(OCTA), list(OCTA_F)
    if flat:
        points = FLAT + points
        faces = FLAT_F + [tuple(i + 5 for i in f) for f in faces]
    edges, rows = {}, []
    for f in faces:
        row = []
        for a, b in zip(f, f[1:] + f[:1]):
            if (b, a) in edges:
                row.append(-edges[b, a])
            else:
                row.append(edges.setdefault((a, b), len(edges) + 1))
        rows.append(row)
    text = head + '\nvertices\n'
    for i, p in enumerate(points, 1):
        text += f"{i} {' '.join(repr(scale*c) for c in p)}{' fixed' if flat and 1 < i < 6 or i == fixed else ''} {vertex}{(on or {}).get(i, '')}\n"
    text += 'edges\n' + ''.join(f'{n} {a} {b}\n' for (a, b), n in edges.items())
    return text + 'faces\n' + ''.join(f"{n} {' '.join(map(str, r))}\n" for n, r in enumerate(rows, 1))


def run(name, text, commands, options=()):
    folder = work/re.sub(r'\W+', '-', name)
    folder.mkdir()
    (folder/'m.fe').write_text(text)
    p = subprocess.run([exe, '-p1', *options, 'm.fe'], input='\n'.join(commands) + '\nq\nq\n', text=True, cwd=folder,
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, errors='replace')
    return p.returncode, p.stdout


def values(text):
    return [float(x) for x in re.findall(r'@v=([-+]?(?:\d[\d.]*(?:e[-+]?\d+)?|\.\d+|nan|inf)\S*)', text)]


MEAN, SQ = 'mean_curvature_integral: 3', 'square_curvature: 7'
BOTH = MEAN + '\n' + SQ


def gradient(name, head, toggles=(), options=(), h=1e-3, **shape):
    def check():
        setup = ['set facet tension 0', *(t + ' on' for t in toggles), 'recalc', 'm 0', 'g 1']
        loop = [f'hh := {h*shape.get("scale", 1.0)}', 'ee := 0', 'define vertex attribute kf real[3]',
                'set vertex kf[1] __force[1]', 'set vertex kf[2] __force[2]', 'set vertex kf[3] __force[3]']
        for axis, i in (('x', 1), ('y', 2), ('z', 3)):
            # five-point difference, error O(h^4)
            loop.append(f'foreach vertex vv where not fixed do {{ vv.{axis} += 2*hh; recalc; ee := -total_energy; '
                        f'vv.{axis} -= hh; recalc; \\\n ee += 8*total_energy; vv.{axis} -= 2*hh; recalc; '
                        f'ee -= 8*total_energy; vv.{axis} -= hh; recalc; \\\n ee += total_energy; vv.{axis} += 2*hh; '
                        f'printf "@v=%.15g @v=%.15g\\n",-ee/12/hh,vv.kf[{i}]; }}')
        code, text = run(name, 'parameter hh = 0.0\nparameter ee = 0.0\n' + model(head, **shape), setup + loop, options)
        v = values(text)
        wanted, force = v[::2], v[1::2]
        size = max(map(abs, wanted), default=0)
        worst = max((abs(a - b) for a, b in zip(wanted, force)), default=9)
        good = code == 0 and 'ERROR' not in text and len(v) == (42 if shape.get('flat') else 30 if shape.get('fixed') else 36) \
            and size > 1e-3 and worst < 1e-6*size
        return good, f'largest {size:.6g}, worst difference {worst:.3g}' + ('' if v else text[:700])
    return check


cases = {}
for label, head in (('mean', MEAN), ('square', SQ), ('both', BOTH)):
    for flat in (False, True):
        cases[f"{label}{' after flat' if flat else ''}"] = gradient(f'g-{label}-{flat}', head, flat=flat)
    cases[f'{label} normal'] = gradient(f'g-{label}-normal', head, ['normal_curvature'])
    cases[f'{label} normal h0'] = gradient(f'g-{label}-normal-h0', 'parameter h_zero = 0.4\n' + head, ['normal_curvature'])
    cases[f'{label} h0'] = gradient(f'g-{label}-h0', 'parameter h_zero = 0.4\n' + head)
    cases[f'{label} area'] = gradient(f'g-{label}-area', head, ['effective_area'])
    cases[f'{label} kusner'] = gradient(f'g-{label}-kusner', head, ['kusner'])
cases['h0 attribute'] = gradient('g-h0-attr', 'define vertex attribute h_zero real\n' + SQ, vertex='h_zero 0.4')
for toggle in ((), ('boundary_curvature',)):
    for extra in ((), ('normal_curvature',), ('effective_area',), ('self_similar',)):
        cases[f"both fixed vertex {' '.join(toggle + extra)}"] = gradient(
            f'g-fixed-{toggle}-{extra}', BOTH, toggle + extra, fixed=1)
for scale in (1.0, .1, 10.0):
    for options in ((), ('-q',)):
        cases[f"self_similar scale {scale:g} {' '.join(options)}"] = gradient(
            f'g-self-{scale}-{len(options)}', 'parameter self_sim_coeff = 0.3\n' + SQ, ['self_similar'], options,
            scale=scale)


# FIX-428: the tangent plane of a vertex on a curved constraint turns when the vertex moves along the constraint.
WALLS = '''constraint 1
formula: x^2 + y^2 + z^2 = 1.05
constraint 2
formula: x*y + z + 0.2*x^3 = 1.02
constraint 3
formula: x + 2*y = 0.4
'''
ONE, TWO, FLATWALL = ' constraint 1', ' constraint 1 constraint 2', ' constraint 3'


def tangential(name, head, on, toggles=(), options=(), h=1e-3, first=()):
    """Vertex 5 is on the constraints. Compare its force with the energy along one or two curves in them, found by moving
    the vertex and projecting it back. The other vertices keep their places."""
    def check():
        loop = ['define vertex attribute kf real[3]', *(f'set vertex kf[{i}] __force[{i}]' for i in (1, 2, 3)),
                *(f'{c}0 := vertex[5].{c}' for c in 'xyz'), 'autorecalc off']
        for axis in 'xyz':
            for k in (-2, -1, 1, 2):
                loop += [f'set vertex[5] {c} {c}0{f" + ({k*h!r})" if c == axis else ""}' for c in 'xyz']
                loop += ['recalc', 'printf "@v=%.15g @v=%.15g @v=%.15g @v=%.15g\\n",vertex[5].x,vertex[5].y,vertex[5].z,total_energy']
        loop += ['printf "@v=%.15g @v=%.15g @v=%.15g\\n",vertex[5].kf[1],vertex[5].kf[2],vertex[5].kf[3]']
        setup = ['set facet tension 0', *(t + ' on' for t in toggles), *first, 'recalc', 'm 0', 'g 1']
        code, text = run(name, WALLS + head + '\n' + model('', on={5: on}), setup + loop, options)
        v = values(text)
        if code or 'ERROR' in text or len(v) != 51:
            return False, text[-700:]
        force, worst, size = v[48:], 0, 0
        for a in range(3):
            row = [v[16*a + 4*k:16*a + 4*k + 4] for k in range(4)]
            d = [(row[0][i] - 8*row[1][i] + 8*row[2][i] - row[3][i])/12/h for i in range(4)]
            size = max(size, abs(d[3]))
            worst = max(worst, abs(d[3] + sum(f*x for f, x in zip(force, d))))
        return size > 1e-2 and worst < 1e-6*size, f'largest {size:.6g}, worst difference {worst:.3g}'
    return check


for label, head in (('mean', MEAN), ('square', SQ), ('both', BOTH)):
    for place, on in (('sphere', ONE), ('two constraints', TWO), ('plane', FLATWALL)):
        for toggles in ((), ('normal_curvature',), ('effective_area',)):
            cases[f"{label} on {place} {' '.join(toggles)}"] = tangential(f't-{label}-{place}-{toggles}', head, on, toggles)
        cases[f'{label} on {place} h0'] = tangential(f't-{label}-{place}-h0', 'parameter h_zero = 0.4\n' + head, on)
        cases[f'{label} on {place} normal h0'] = tangential(f't-{label}-{place}-nh0', 'parameter h_zero = 0.4\n' + head, on,
                                                            ['normal_curvature'])
for place, on in (('sphere', ONE), ('two constraints', TWO)):
    cases[f'square on {place} self_similar'] = tangential(f't-self-{place}', 'parameter self_sim_coeff = 0.3\n' + SQ, on,
                                                          ['self_similar'])
    cases[f'square on {place} -q'] = tangential(f't-q-{place}', SQ, on, options=('-q',))

# FIX-449: the curvature methods of named quantities. Without a constraint all three directions are free.
H0 = 'parameter h_zero = 0.4\n'
for method in ('sq_mean_curvature', 'eff_area_sq_mean_curvature', 'normal_sq_mean_curvature'):
    line = f'quantity curve energy method {method} global\n'
    for place, on in (('nothing', ''), ('sphere', ONE), ('two constraints', TWO), ('plane', FLATWALL)):
        for label, head, toggles in (('', line, ()), (' h0', H0 + line, ()),
                                     (' h0 self_similar', H0 + 'parameter self_sim_coeff = 0.3\n' + line, ('self_similar',)),
                                     (' boundary_curvature', line, ('boundary_curvature',))):
            cases[f'{method} on {place}{label}'] = tangential(f't-{method}-{place}{label}', head, on, toggles)
        # FIX-450: each vertex has its own value
        cases[f'{method} on {place} h0 attribute'] = tangential(f't-{method}-{place}-attr', 'define vertex attribute h_zero real\n'
                                                                + line, on, first=['set vertex h_zero id/10'])


def energies(name, wanted):
    """wanted(e) judges the energies of the listed (head, commands) runs."""
    runs, judge = wanted

    def check():
        out = []
        for i, (head, commands) in enumerate(runs):
            code, text = run(f'{name}-{i}', model(head),
                             ['set facet tension 0', *commands, 'recalc', 'printf "@v=%.15g\\n",total_energy'])
            out.append(values(text)[0] if code == 0 and values(text) and 'ERROR' not in text else float('nan'))
        return judge(out), out
    return check


def close(a, b):
    return abs(a - b) <= 1e-12*max(1, abs(a))


MOD = 'mean_curvature_modulus := 0'
SMOD = 'sq_curvature_modulus := 0'
cases['terms add'] = energies('add', ([(BOTH, []), (MEAN, []), (SQ, [])], lambda e: close(e[0], e[1] + e[2])))
cases['zero mean modulus'] = energies('zm', ([(BOTH, [MOD]), (SQ, [])], lambda e: close(*e) and e[0] > 1))
cases['zero square modulus'] = energies('zs', ([(BOTH, [SMOD]), (MEAN, [])], lambda e: close(*e) and e[0] > 1))
cases['divergence modulus'] = energies('div', ([(SQ, ['div_normal_curvature on']),
                                               ('square_curvature: 1', ['div_normal_curvature on'])],
                                              lambda e: close(e[0], 7*e[1]) and e[0] > 1))


def text_case(name, text, commands, wanted, options=()):
    def check():
        code, out = run(name, text, commands, options)
        return code == 0 and all(w in out for w in wanted) and 'BAD' not in out, (code, out[-400:])
    return check


cases['info, self_similar unset'] = text_case('info', model(SQ), ['self_similar on', 'i', 'print "end"'],
                                              ['coefficient 1 (default)', 'end'])
cases['deturck on'] = text_case('deturck', model(SQ), ['deturck on', '2', 'deturck off', 'print "end"'],
                                ['Unit normal motion ON.', '(was off)', 'Unit normal motion OFF. (was on)', 'end'])
for kind, line in (('edge real', 8761), ('facet integer', 8761), ('vertex integer', 8760), ('vertex real[2]', 8760)):
    element, form = kind.split()
    for options in ((), ('-q',)):
        cases[f"h_zero on {kind} {' '.join(options)}"] = text_case(
            f'hz-{kind}-{len(options)}', model(f'define {element} attribute h_zero {form}\n' + SQ), ['recalc'],
            [f'ERROR {line}'], options)

with ThreadPoolExecutor(12) as pool:
    results = {n: pool.submit(c) for n, c in cases.items()}
failed = 0
for n, r in results.items():
    good, detail = r.result()
    failed += not good
    print('pass' if good else 'FAIL', n, detail if not good or 'worst' in str(detail) else '')
print(f'{len(cases) - failed} of {len(cases)} pass')
sys.exit(failed > 0)
