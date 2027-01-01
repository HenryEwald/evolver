"""Compare the forces of the legacy curvature energies with finite differences of the energy.

py -3 scripts/curvature-check.py <evolver CLI>

The surface is a small closed octahedron, alone and with a flat patch whose middle vertex comes first.
Strings: every order and direction of the edges of an open, a closed and a periodic string, and straight and collapsed corners.
Torsion and third derivative: an edge with its two neighbors, in every image of a torus, with masks and bad marks, and a helix.
"""
from concurrent.futures import ThreadPoolExecutor
import itertools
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

# Strings (FIX-590 to 593, 623). The reference sums over corners (one vertex with its two neighbors) in Python.
def corner(before, x, after, power):
    """4(1 - cos t)/(s1 + s2), t the exterior angle, with the added square term of the code."""
    a, b = [p - q for p, q in zip(before, x)], [p - q for p, q in zip(after, x)]
    s, r = math.hypot(*a), math.hypot(*b)
    bend = sum((p/s + q/r)**2 for p, q in zip(a, b))/2    # 1 - cos t without cancellation
    return a, b, s, r, bend, (s + r)/2


def plain(power):
    def energy(*points):
        *_, bend, mean = corner(*points, power)
        return mean*((2*bend + bend*bend/3)/mean**2)**(power/2) if bend > 1e-25 else 0.0
    return energy


def signed(h0):
    def energy(*points):
        a, b, s, r, _, mean = corner(*points, 2)
        return mean*((a[0]*b[1] - a[1]*b[0])/s/r/mean - h0)**2
    return energy


def third(*points):
    _, _, s, r, bend, _ = corner(*points, 2)
    return (2*bend + bend*bend/3)*(1/s + 1/r)/2


def turned(*points):
    """Surface of revolution about the x axis, h_zero 0."""
    a, b, s, r, *_ = corner(*points, 2)
    r0, r1, r2 = (p[1] for p in points)
    area = s*(r0 + r1)/2 + r*(r1 + r2)/2
    dx = -a[0]*(r0 + r1)/2/s - b[0]*(r1 + r2)/2/r
    dr = (r1*r1 - r0*r0)/s/2 + s/2 + (r1*r1 - r2*r2)/r/2 + r/2
    return math.pi*(dx*dx + dr*dr)/area


METHODS = {'pow2': ('sqcurve_string', plain(2)), 'pow15': ('sqcurve_string global parameter_1 1.5', plain(1.5)),
           'pow3': ('sqcurve_string global parameter_1 3', plain(3)), 'mark2': ('sqcurve_string_marked', plain(2)),
           'mark15': ('sqcurve_string_marked global parameter_1 1.5 parameter_2 2', plain(1.5)),
           'sign2': ('sqcurve2_string', signed(0)), 'len3': ('sqcurve3_string', third), 'cyl2': ('sq_mean_curv_cyl', turned)}
PERIOD = 4.0
STRINGS = {'open': ([(.1, 1), (1.2, 1.3), (1.5, 2.4), (.7, 2.9)], [(1, 2, 0), (2, 3, 0), (3, 4, 0)]),
           'closed': ([(.1, 1), (1.2, 1.3), (.7, 2.4)], [(1, 2, 0), (2, 3, 0), (3, 1, 0)]),
           'periodic': ([(.1, 1), (1.2, 1.7), (2.5, 1.2)], [(1, 2, 0), (2, 3, 0), (3, 1, 1)])}


def sums(points, edges, energy, skip=()):
    """edges: (tail, head, periods crossed in x), along the string. Corners at the vertices in skip count as 0."""
    total = 0.0
    for a, v, n in edges:
        for w, b, m in edges:
            if v == w and v not in skip:
                before = (points[a - 1][0] - n*PERIOD, *points[a - 1][1:])
                after = (points[b - 1][0] + m*PERIOD, *points[b - 1][1:])
                total += energy(before, points[v - 1], after)
    return total


def forces(points, edges, energy, skip=(), h=1e-3):
    out = []
    for v, p in enumerate(points):
        for k in range(len(p)):
            at = [sums([*points[:v], tuple(x + n*h*(i == k) for i, x in enumerate(p)), *points[v + 1:]], edges, energy, skip)
                  for n in (-2, -1, 1, 2)]
            out.append(-(at[0] - 8*at[1] + 8*at[2] - at[3])/12/h)
    return out


def string(name, points, edges, order, flips, methods, skip=(), h0=0.0, still=False, error=None, near=1e-8):
    """Each method alone and all together against the reference. still: all numbers are 0, the reference has no derivative."""
    def check():
        dim, wrapped = len(points[0]), any(n for *_, n in edges)
        text = 'string\n' + f'space_dimension {dim}\n' + (f'torus\nperiods\n{PERIOD} 0\n0 {PERIOD}\n' if wrapped else '')
        text += f'parameter h_zero = {h0}\ndefine edge attribute sqcurve_string_mark integer\n'
        for q in methods:
            method, _, rest = METHODS[q][0].partition(' global')
            text += f'quantity {q} energy method {method} global{rest}\n'
        text += 'vertices\n' + ''.join(f"{i} {' '.join(map(repr, p))}\n" for i, p in enumerate(points, 1)) + 'edges\n'
        for n, i in enumerate(order, 1):
            a, b, wrap = edges[i]
            if flips[i]:
                a, b, wrap = b, a, -wrap
            text += f"{n} {a} {b} {'*+-'[wrap] + ' *' if wrapped else ''} tension 0 sqcurve_string_mark 3\n"
        row = ', '.join(f'__force[{k + 1}]' for k in range(dim))
        show = ['recalc', 'printf "@v=%.15g\\n",total_energy', 'm 0; g',
                f'foreach vertex vv do printf "{"@v=%.15g "*dim}\\n",{row}']
        commands = [] if error else list(show)
        for q in () if error else methods:
            commands += [f'{p}.modulus := {int(p == q)}' for p in methods] + show
        code, out = run(name, text, commands)
        if error:
            return f'ERROR {error}' in out, out[-400:]
        size = 1 + dim*len(points)
        v, parts = values(out), []
        for q in methods:
            energy = METHODS[q][1] if q != 'sign2' else signed(-h0 if all(flips) else h0)
            parts.append([0.0]*size if still else [sums(points, edges, energy, skip), *forces(points, edges, energy, skip)])
        wanted = [*map(sum, zip(*parts)), *(x for p in parts for x in p)]
        if code or 'ERROR' in out or len(v) != len(wanted):
            return False, out[-700:]
        scale = max(1, *map(abs, wanted))
        bad = [(i//size, i % size, a, b) for i, (a, b) in enumerate(zip(v, wanted)) if not abs(a - b) <= near*scale]
        return not bad, bad[:4]
    return check


for shape, (points, edges) in STRINGS.items():
    for order in itertools.permutations(range(3)):
        for flips in itertools.product((0, 1), repeat=3):
            label = f"string {shape} {''.join(map(str, order))} {''.join(map(str, flips))}"
            cases[label] = string(label, points, edges, order, flips, METHODS)
            same_way = len(set(flips)) == 1
            cases[label + ' h0'] = string(label + ' h0', points, edges, order, flips, ['sign2'], h0=.4, error=None if same_way else 5914)
LINE = [(1, 2, 0), (2, 3, 0), (3, 4, 0)]
METHODS |= {'pow1': ('sqcurve_string global parameter_1 1', plain(1)), 'mark1': ('sqcurve_string_marked global parameter_1 1', plain(1)),
            'half': ('sqcurve_string global parameter_1 0.5', plain(.5))}
ANY = [q for q in METHODS if q != 'cyl2']
for order in ((0, 1, 2), (2, 1, 0), (1, 0, 2)):
    for flips in ((0, 0, 0), (1, 1, 1), (0, 1, 0)):
        tag = f"{''.join(map(str, order))} {''.join(map(str, flips))}"
        for dim in (2, 3):
            # exactly straight, along an axis and along a diagonal
            for way, step in (('axis', (1, 0, 0)), ('diagonal', (1, 1, 1))):
                row = [tuple(float(n*s) for s in step[:dim]) for n in (0, 1, 3, 4)]
                # Powers 1 and 0.5 take roots of the rounding error of 1 - cos t, which is exactly 0 only along the axis.
                cases[f'string straight {way} {dim}d {tag}'] = string(f'straight {way} {dim} {tag}', row, LINE, order, flips,
                                                                      [q for q in ANY if (dim == 2 or q != 'sign2') and (way == 'axis' or q != 'half')], still=True,
                                                                      near=1e-15 if way == 'axis' else 1e-7)
            # one collapsed side at two corners; the third corner keeps its energy and force
            tail = [(0, 0, 0), (0, 0, 0), (1, 0, 0), (1.5, 1, .3)]
            for way, row, skip in (('first', tail, (2,)), ('middle', [tail[3], tail[0], tail[0], tail[2]], (2, 3)), ('last', tail[::-1], (3,))):
                row = [tuple(float(x) for x in p[:dim]) for p in row]
                cases[f'string collapsed {way} {dim}d {tag}'] = string(f'collapsed {way} {dim} {tag}', row, LINE, order, flips,
                                                                       [q for q in ANY if dim == 2 or q != 'sign2'], skip=skip)

# The manual (FIX-594 to 596): its formulas in s1, s2 and the exterior angle t, its example, and the space dimension.
def bent(t, s1, s2, head, dim=2, attribute=''):
    points = [(-s1, 0, 0), (0, 0, 0), (s2*math.cos(t), s2*math.sin(t), 0)]
    return (f'string\nspace_dimension {dim}\n{head}\nvertices\n'
            + ''.join(f"{i} {' '.join(repr(float(x)) for x in p[:dim])}{attribute if i == 2 else ''}\n" for i, p in enumerate(points, 1))
            + 'edges\n1 1 2 tension 0 sqcurve_string_mark 1\n2 2 3 tension 0 sqcurve_string_mark 1\n')


def manual_example(name):
    page = (root/'doc'/'quants.htm').read_text(encoding='latin-1')
    return page.split(f'<a name="{name}">')[1].split('<pre>')[1].split('</pre>')[0].strip()


MARK = 'define edge attribute sqcurve_string_mark integer\n'
MANUAL = ''.join(f'quantity {n} energy method {m} global\n' for n, m in
                 (('qa', 'sqcurve_string'), ('qb', 'sqcurve_string global parameter_1 3'), ('qc', 'sqcurve_string_marked'),
                  ('qd', 'sqcurve_string_marked global parameter_1 1.5'), ('qe', 'sqcurve3_string'), ('qf', 'sqcurve2_string'))
                 ).replace(' global parameter_1 3 global', ' global parameter_1 3').replace(' global parameter_1 1.5 global', ' global parameter_1 1.5')


def near(got, wanted):
    return len(got) == len(wanted) and all(abs(a - b) < 1e-12*max(1, abs(b)) for a, b in zip(got, wanted)), (got, wanted)


def formulas(degrees, s1, s2):
    def check():
        t = math.radians(degrees)
        a, L = 1 - math.cos(t), (s1 + s2)/2
        bend = 2*a + a*a/3
        wanted = [bend/L, L*(bend/L**2)**1.5, bend/L, L*(bend/L**2)**.75, bend*(1/s1 + 1/s2)/2, L*(math.sin(t)/L)**2]
        code, out = run(f'manual {degrees % 360} {s1} {s2}', bent(t, s1, s2, MARK + MANUAL),
                        ['printf "' + '@v=%.15g '*6 + '\\n",' + ','.join(f'q{x}.value' for x in 'abcdef')])
        return near(values(out), wanted)
    return check


def offset(degrees, h0, everywhere):
    """The example of sqcurve2_string, with the attribute h_zero or with a global h_zero in its place."""
    def check():
        t = math.radians(degrees)
        head, attribute = MARK + manual_example('sqcurve2_string'), f' h_zero {h0}'
        if everywhere:
            head, attribute = head.replace('define vertex attribute h_zero real', f'parameter h_zero = {h0}'), ''
        code, out = run(f'example {degrees % 360} {h0} {everywhere}', bent(t, 1, 2, head, attribute=attribute), ['printf "@v=%.15g\\n",sq2.value'])
        return near(values(out), [1.5*(math.sin(-t)/1.5 - h0)**2])
    return check


for degrees in (0, 1, 30, -60, 90, 120, 150, 179):
    for s1, s2 in ((1, 1), (2, 2), (1, 3), (.25, 2)):
        cases[f'manual {degrees} degrees, sides {s1} {s2}'] = formulas(degrees, s1, s2)
for degrees in (-90, 20, 90):
    for h0 in (0, .5, -.7):
        for everywhere in (0, 1):
            cases[f"example {degrees} degrees, {'global' if everywhere else 'attribute'} h_zero {h0}"] = offset(degrees, h0, everywhere)
for name in ('sqcurve_string', 'sqcurve3_string', 'sqcurve_string_marked'):
    text = bent(1, 1, 2, ('' if name.endswith('marked') else MARK) + manual_example(name))
    cases[f'example of {name}'] = text_case(f'loads {name}', text, ['recalc', 'print "end"'], ['end'])
for dim in (1, 3, 4):
    for options in ((), ('-q',)):
        cases[f'sqcurve2_string in {dim}d {options}'] = text_case(
            f'dimension {dim} {len(options)}', bent(0, 1, 1, MARK + 'quantity sq energy method sqcurve2_string global', dim) if dim < 4 else
            bent(0, 1, 1, MARK + 'quantity sq energy method sqcurve2_string global', 3).replace('space_dimension 3', 'space_dimension 4'),
            [], ['ERROR 5915'], options)

# Methods for an edge and its two neighbors (FIX-598 to 602, 605). The middle edge has all quantities. Every vertex is moved by 0 or 1
# period in each direction, with the wraps that keep the curve. Energies and forces come from the unwrapped points.
def thirds(*p):
    """36 |third divided difference of the position over arc length|^2 times the middle length"""
    at = [0.0]
    for a, b in zip(p, p[1:]):
        at.append(at[-1] + math.dist(a, b))
    total = 0.0
    for x in zip(*p):
        row = list(x)
        for n in (1, 2, 3):
            row = [(row[i + 1] - row[i])/(at[i + n] - at[i]) for i in range(len(row) - 1)]
        total += (6*row[0])**2
    return total*math.dist(p[1], p[2])


def twisted(*p):
    a, b, c = ([y - x for x, y in zip(u, v)] for u, v in zip(p, p[1:]))
    cross = lambda u, v: [u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0]]
    m, n, long = cross(a, b), cross(b, c), math.hypot(*b)
    return math.atan2(abs(sum(x*y for x, y in zip(a, n)))*long, abs(sum(x*y for x, y in zip(m, n))))**2/long


TMARK = 'define edge attribute sq_torsion_mark integer\n'
AROUND = {'tors': ('sq_torsion', (0, 1, 2, 3), twisted), 'one': ('sq_torsion parameter_2 1', (0, 1, 2, 3), twisted),
          'two': ('sq_torsion parameter_2 2', (4, 1, 2, 5), twisted), 'ddd': ('ddd_gamma_sq', (0, 1, 2, 3), thirds),
          'len': ('edge_length', (1, 2), math.dist)}
CURVE = [(.3, .2, .1), (1.2, .5, .3), (1.6, 1.4, .2), (1.3, 1.9, 1.1), (1.1, -.4, -.2), (2.5, 1.5, .9)]
JOINED = [(0, 1, 1), (1, 2, 3), (2, 3, 1), (4, 1, 2), (2, 5, 2)]   # the marks; the second curve is 5 2 3 6


def around(name, points, moves, flips, quantities, near=1e-8, edges=JOINED):
    def check():
        text = f'torus\nstring\nperiods\n{PERIOD} 0 0\n0 {PERIOD} 0\n0 0 {PERIOD}\n' + TMARK
        text += ''.join(f'quantity {q} energy method {AROUND[q][0]}\n' for q in quantities) + 'vertices\n'
        text += ''.join(f"{i} {' '.join(repr(x - PERIOD*n) for x, n in zip(p, m))}\n" for i, (p, m) in enumerate(zip(points, moves), 1)) + 'edges\n'
        for i, (a, b, mark) in enumerate(edges):
            if flips[i]:
                a, b = b, a
            wrap = ' '.join('*+-'[n - m] for m, n in zip(moves[a], moves[b]))
            text += f"{i + 1} {a + 1} {b + 1} {wrap} tension 0 sq_torsion_mark {mark} {' '.join(quantities) if i == 1 else ''}\n"
        commands, wanted = [], []
        for q in (None, *quantities):
            if q:
                commands += [f'{p}.modulus := {int(p == q)}' for p in quantities]
            commands += ['recalc', 'printf "@v=%.15g\\n",total_energy', 'm 0; g',
                         'foreach vertex vv do printf "@v=%.15g @v=%.15g @v=%.15g\\n",__force[1],__force[2],__force[3]']
        def energy(p, used):
            return sum(AROUND[q][2](*(p[i] for i in AROUND[q][1])) for q in used)
        for used in (quantities, *([q] for q in quantities)):
            wanted.append(energy(points, used))
            for v, p in enumerate(points):
                for k in range(3):
                    at = [energy([*points[:v], tuple(x + n*1e-3*(i == k) for i, x in enumerate(p)), *points[v + 1:]], used) for n in (-2, -1, 1, 2)]
                    wanted.append(-(at[0] - 8*at[1] + 8*at[2] - at[3])/12e-3)
        code, out = run(name, text, commands)
        v = values(out)
        if code or 'ERROR' in out or len(v) != len(wanted):
            return False, out[-700:]
        bad = [(i, a, b) for i, (a, b) in enumerate(zip(v, wanted)) if not abs(a - b) <= near*max(1, *map(abs, wanted))]
        return not bad, bad[:4]
    return check


SIMPLE = JOINED[:3]
still = [(0, 0, 0)]*6
for n, moves in enumerate([still, *([(i >> v & 1, j >> v & 1, k >> v & 1) for v in range(6)]
                                    for i, j, k in ((2, 0, 0), (4, 0, 0), (6, 0, 0), (8, 0, 0), (1, 0, 0), (12, 2, 5), (37, 22, 49), (10, 53, 6), (3, 60, 41)))]):
    for flips in itertools.product((0, 1), repeat=3):
        label = f"edge {n} {''.join(map(str, flips))}"
        cases[label + ' chain'] = around(label + ' chain', CURVE[:4], moves, flips, ['tors', 'one', 'ddd', 'len'], edges=SIMPLE)
        cases[label + ' two curves'] = around(label + ' two', CURVE, moves, (*flips, *flips[:2]), ['one', 'two', 'len'])
LEDGER = [(.7, .1, .1), (.9, .1, .1), (1.1, .1, .1), (1.3, .1, .1)]
cases['edge straight, periodic'] = around('edge straight', LEDGER, [(0, 0, 0), (0, 0, 0), (1, 0, 0), (1, 0, 0)], (0, 0, 0), ['ddd', 'len'], edges=SIMPLE)


def single(name, points, wanted, more='', marks=(1, 1, 1), head=TMARK, parameter=''):
    """wanted(numbers): the value and the force of each vertex"""
    def check():
        text = 'string\nspace_dimension 3\n' + head + f'quantity qq energy method sq_torsion{parameter}\nvertices\n'
        text += ''.join(f"{i} {' '.join(map(repr, p))}\n" for i, p in enumerate(points, 1)) + 'edges\n'
        text += ''.join(f"{i} {i} {i + 1} tension 0 {f'sq_torsion_mark {m}' if 'edge' in head else ''} {'qq' if i == 2 else ''}\n" for i, m in enumerate(marks, 1)) + more
        code, out = run(name, text, ['recalc', 'printf "@v=%.15g\\n",qq.value', 'm 0; g',
                                     'foreach vertex vv do printf "@v=%.15g @v=%.15g @v=%.15g\\n",__force[1],__force[2],__force[3]'])
        if isinstance(wanted, int):
            return f'ERROR {wanted}' in out and 'Unrecoverable' not in out, out[-400:]
        v = values(out)
        return code == 0 and 'ERROR' not in out and len(v) == 13 and all(map(math.isfinite, v)) and wanted(v), (v, out[-300:] if not v else '')
    return check


SQUARE = [(0., 0., 0.), (1., 0., 0.), (1., 1., 0.), (1., 1., 1.)]    # FIX-601: a twist of a right angle
right = math.pi**2/4
# The end vertex 4 is pushed toward the plane of the first two edges, as for a twist just below a right angle.
cases['torsion right angle'] = single('right', SQUARE, lambda v: abs(v[0] - right) < 1e-14 and abs(abs(v[10]) - math.pi) < 1e-12 and v[10] > 0
                                      and all(abs(sum(v[1 + k::3])) < 1e-13 for k in range(3)))
for t in (1e-3, 1e-7, -1e-7, -1e-3):
    end = (1 - math.sin(t), 1., math.cos(t))
    cases[f'torsion right angle {t}'] = single(f'right {t < 0} {abs(t)}', [*SQUARE[:3], end], lambda v, t=t: abs(v[0] - (math.pi/2 - abs(t))**2) < 1e-12
                                               and abs(math.hypot(*v[10:]) - math.pi + 2*abs(t)) < 1e-10)
for what, p in (('plane arc', [(0., 0., 0.), (1., 0., 0.), (2., 1., 0.), (2., 2., 0.)]), ('plane zigzag', [(0., 0., 0.), (1., 1., 0.), (2., 0., 0.), (3., 1., 0.)]),
                ('straight', [(0., 0., 0.), (.1, .3, .7), (.2, .6, 1.4), (.3, .9, 2.1)]), ('half straight', [(0., 0., 0.), (.1, .3, .7), (.2, .6, 1.4), (1., 0., 0.)]),
                ('no length', [(0., 0., 0.), (1., 0., 0.), (1., 0., 0.), (1., 1., 1.)])):
    cases[f'torsion {what}'] = single(what, p, lambda v: all(abs(x) < 1e-13 for x in v))
value = twisted(*CURVE[:4])
equal = lambda v: abs(v[0] - value) < 1e-13
zero = lambda v: not any(v)
VMARK = 'define vertex attribute sq_torsion_mark integer\n'
cases['torsion mark of vertices'] = single('mark vertex', CURVE[:4], 2184, head=VMARK)
cases['torsion mark of facets'] = single('mark facet', CURVE[:4], 2184, head=VMARK.replace('vertex', 'facet'))
cases['torsion mark missing'] = single('mark missing', CURVE[:4], 2184, head='')
cases['torsion mark real'] = single('mark real', CURVE[:4], 5916, head=TMARK.replace('integer', 'real'))
cases['torsion mark array'] = single('mark array', CURVE[:4], 5916, head=TMARK.replace('integer', 'integer[2]'), marks=('{1,1}',)*3)
cases['torsion mask 2 of marks 3'] = single('mask 2', CURVE[:4], equal, marks=(3, 2, 6), parameter=' parameter_2 2')
cases['torsion mask 0'] = single('mask 0', CURVE[:4], equal, marks=(4, 2, 1), parameter=' parameter_2 0')
cases['torsion other mark'] = single('other mark', CURVE[:4], zero, marks=(1, 2, 1), parameter=' parameter_2 1')
cases['torsion no mark'] = single('no mark', CURVE[:4], zero, marks=(1, 0, 1))
cases['torsion neighbor without mark'] = single('bare tail', CURVE[:4], 6589, marks=(2, 1, 1), parameter=' parameter_2 1')
cases['torsion second neighbor without mark'] = single('bare head', CURVE[:4], 6590, marks=(1, 1, 0))


def helix(rise):
    """The sum over the edges of an inscribed polygon tends to torsion^2 times length, with an error of second order."""
    def check():
        errors, exact = [], (rise/(1 + rise*rise))**2
        for n in (40, 80, 160):
            h = 2*math.pi/n
            text = 'string\nspace_dimension 3\n' + TMARK + 'quantity qq energy method sq_torsion\nvertices\n'
            text += ''.join(f'{i} {math.cos(i*h)!r} {math.sin(i*h)!r} {rise*i*h!r}\n' for i in range(1, n + 4)) + 'edges\n'
            text += ''.join(f"{i} {i} {i + 1} tension 0 sq_torsion_mark 1 {'qq' if 1 < i < n + 2 else ''}\n" for i in range(1, n + 3))
            code, out = run(f'helix {rise} {n}', text, ['printf "@v=%.15g\\n",qq.value'])
            errors.append((values(out) or [9e9])[0]/(exact*2*math.pi*math.sqrt(1 + rise*rise)) - 1)
        return abs(errors[2]) < 2e-3 and all(3.9 < a/b < 4.1 for a, b in zip(errors, errors[1:])), errors
    return check


for rise in (.3, 1, -2):
    cases[f'torsion helix {rise}'] = helix(rise)
cases['example of sq_torsion'] = text_case('loads sq_torsion', bent(1, 1, 2, MARK + manual_example('sq_torsion'), dim=3), ['recalc', 'print "end"'], ['end'])
cases['example of ddd_gamma_sq'] = text_case('loads ddd', bent(1, 1, 2, MARK + manual_example('ddd_gamma_sq'), dim=3), ['recalc', 'print "end"'], ['end'])


def shared_gravity():
    """string_gravity of an edge is the same with and without a method that adds neighbors (FIX-598)"""
    out = []
    for extra in ('', 'ddd'):
        text = 'string\nspace_dimension 2\ngravity_constant 1\nquantity gg info_only method string_gravity\nquantity ddd info_only method ddd_gamma_sq\nvertices\n'
        text += '1 0 1\n2 1 2\n3 2 1.5\n4 3 3\nedges\n' + ''.join(f"{i} {i} {i % 4 + 1} tension 0 {'gg ' + extra if i == 2 else ''}\n" for i in (1, 2, 3, 4))
        text += 'faces\n1 1 2 3 4\nbodies\n1 1 density 1\n'
        out.append(run('gravity ' + extra, text, ['recalc', 'printf "@v=%.15g\\n",gg.value']))
    a, b = (values(o) for _, o in out)
    return len(a) == 1 and a == b and a[0] != 0, out
cases['string_gravity with ddd_gamma_sq'] = shared_gravity


def shared_film():
    """Edges of a film: methods for the wings, the string and the length have their values alone and together"""
    names, out = ('dihedral_hooke', 'ddd_gamma_sq', 'edge_length'), []
    for used in (*((n,) for n in names), names):
        text = model(''.join(f'quantity q{names.index(n)} energy method {n} global\n' for n in used))
        commands = ['set facet tension 0', 'recalc', *(f'printf "@v=%.15g\\n",q{names.index(n)}.value' for n in used), 'm 0; g',
                    'foreach vertex vv do printf "@v=%.15g @v=%.15g @v=%.15g\\n",__force[1],__force[2],__force[3]']
        out.append(values(run('film ' + ' '.join(used), text, commands)[1]))
    alone, both = out[:3], out[3]
    if [len(v) for v in out] != [19]*3 + [21] or not all(any(v[1:]) for v in alone):
        return False, [len(v) for v in out]
    wanted = [v[0] for v in alone] + [sum(x) for x in zip(*(v[1:] for v in alone))]
    worst = max(abs(a - b) for a, b in zip(both, wanted))
    return worst < 1e-11*max(map(abs, wanted)), worst


cases['film edges, three methods'] = shared_film

def poles(name, points, h0, attribute):
    """FIX-735: sq_mean_curv_cyl on a chain with both ends on the axis, in both directions."""
    def energy(p):
        total = 0.0
        for i, (x, y) in enumerate(p):
            near = [p[j] for j in (i - 1, i + 1) if 0 <= j < len(p)]
            s = [math.hypot(a - x, b - y) for a, b in near]
            if not all(s):
                continue
            if len(near) == 1:
                total += math.pi*s[0]**2/4*(2*abs(near[0][0] - x)/s[0]**2 - h0)**2
                continue
            r0, r2 = near[0][1], near[1][1]
            area = s[0]*(r0 + y)/2 + s[1]*(y + r2)/2
            dx = (x - near[0][0])*(r0 + y)/2/s[0] + (x - near[1][0])*(y + r2)/2/s[1]
            dr = (y*y - r0*r0)/s[0]/2 + s[0]/2 + (y*y - r2*r2)/s[1]/2 + s[1]/2
            total += math.pi*(math.copysign(math.hypot(dx, dr), dr)/area - h0)**2*area
        return total

    def check():
        got = []
        for order in (range(len(points)), range(len(points))[::-1]):
            text = 'string\n' + ('define vertex attribute h_zero real\n' if attribute else f'parameter h_zero = {h0}\n')
            text += 'quantity qq energy method sq_mean_curv_cyl global\nvertices\n'
            text += ''.join(f"{i} {x!r} {y!r}{f' h_zero {h0}' if attribute else ''}\n" for i, (x, y) in enumerate(points, 1))
            text += 'edges\n' + ''.join(f'{n} {i + 1} {j + 1} tension 0\n' for n, (i, j) in enumerate(zip(order, order[1:]), 1))
            code, out = run(f'{name} {"back" if order.step < 0 else "forth"}', text, ['recalc', 'printf "@v=%.15g\\n",total_energy'])
            got += values(out)
            if code or 'ERROR' in out:
                return False, out[-300:]
        wanted = energy(points)
        return len(got) == 2 and all(abs(v - wanted) < 1e-11*wanted for v in got), (got, wanted)
    return check


CAPS = [(0.0, 0.0), (0.5, 0.9), (1.5, 0.9), (2.0, 0.0)]
for attribute in (False, True):
    tag = 'attribute' if attribute else 'parameter'
    cases[f'cylinder poles h_zero {tag}'] = poles(f'poles {tag}', CAPS, 0.5, attribute)
    cases[f'cylinder collapsed side {tag}'] = poles(f'collapsed {tag}', [*CAPS[:2], CAPS[1], *CAPS[2:]], 0.5, attribute)
    cases[f'cylinder collapsed pole side {tag}'] = poles(f'collapsed pole {tag}', [CAPS[0], *CAPS], 0.5, attribute)


def star_pair():
    """FIX-736: a star method at a film vertex does not change the pair of sqcurve_string without an error."""
    got = {}
    for turn in range(4):
        corners = [(1.0, 0.0, 0.3), (0.2, 1.0, 0.0), (-1.0, 0.1, 0.2), (0.0, -1.0, -0.1)]
        corners = corners[turn:] + corners[:turn]
        text = 'quantity qq energy method sqcurve_string\nquantity ss info_only method star_sq_mean_curvature\nvertices\n'
        text += '1 0.1 0.05 0.4 qq ss\n' + ''.join(f'{i} {x!r} {y!r} {z!r}\n' for i, (x, y, z) in enumerate(corners, 2))
        text += 'edges\n1 1 2\n2 1 3\n3 1 4\n4 1 5\n5 2 3\n6 3 4\n7 4 5\n8 5 2\nfaces\n1 1 5 -2\n2 2 6 -3\n3 3 7 -4\n4 4 8 -1\n'
        alone = run(f'pair {turn}', text.replace('quantity ss info_only method star_sq_mean_curvature\n', '').replace(' qq ss\n', ' qq\n'),
                    ['recalc', 'printf "@v=%.15g\\n",qq.value'])[1]
        both = run(f'star {turn}', text, ['recalc', 'printf "@v=%.15g\\n",qq.value'])[1]
        got[turn] = (values(alone), 'ERROR 5921' in both, values(both))
    good = all(a and (refused or a == b) for a, refused, b in got.values()) and any(r for _, r, _ in got.values())
    return good, got


cases['star method with sqcurve_string'] = star_pair

with ThreadPoolExecutor(12) as pool:
    results = {n: pool.submit(c) for n, c in cases.items()}
failed = 0
for n, r in results.items():
    good, detail = r.result()
    failed += not good
    print('pass' if good else 'FAIL', n, detail if not good or 'worst' in str(detail) else '')
print(f'{len(cases) - failed} of {len(cases)} pass')
sys.exit(failed > 0)
