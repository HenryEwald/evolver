"""Check body volumes from content integrals after bodies, constraints or boundaries change, and content ranks.

py -3 scripts/content-check.py <evolver CLI>

Every surface case compares the live volumes with exact values and with a fresh load of the dump. The step cases move
a body with fixed volume, and compare the classic calculation with named quantities (-q) and the volume with its target.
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
work = Path(tempfile.mkdtemp(prefix='evcontent'))


def run(folder, file, commands, options):
    p = subprocess.run([exe, '-p1', *options, file], input='\n'.join(commands) + '\nq\nq\n', text=True, cwd=folder,
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15, errors='replace')
    return p.returncode, p.stdout


def show(count):
    return ['recalc'] + [f'printf "@v=%.15g\\n",body[{i}].volume' for i in range(1, count + 1)]


def volumes(text):
    return [float(x) for x in re.findall(r'@v=(\S+)', text)]


def near(a, b, count, tolerance=1e-12):
    return len(a) == len(b) == count and all(abs(x - y) < tolerance*max(1, abs(x)) for x, y in zip(a, b))


def compare(name, model, commands, wanted, options, fresh_options=None):
    """wanted: exact volumes, or None to compare only with the fresh load."""
    def check():
        folder = work/f"{list(cases).index(name)}-{re.sub(r'[^A-Za-z0-9]+', '-', name)}"
        folder.mkdir()
        (folder/'m.fe').write_text(model)
        count = len(re.search(r'^bodies\n(.*?)(?:\n\n|\Z)', model.strip(), re.S | re.M).group(1).split('\n'))
        code, text = run(folder, 'm.fe', [*commands, *show(count), 'dump "a.dmp"'], options)
        live, seen = volumes(text), []
        good = code == 0 and 'ERROR' not in text and 'Internal' not in text
        for o in fresh_options or [options]:
            code, again = run(folder, 'a.dmp', show(count), o)
            seen.append(volumes(again))
            good = good and code == 0 and 'ERROR' not in again and near(live, seen[-1], count)
        if wanted is not None:
            good = good and near(live, wanted, count)
        return good, ('live', live, 'fresh', seen, 'wanted', wanted, text[-400:] if not live else '')
    return check


# Integrals along edge 1, which has length 1 on the lines z = 1 and y = 0. Constraint 3 is also met there.
INTEGRAL = {1: 3.0, 2: 0.5, 3: 0.2}
PLANES = {1: ('z = 1', '3'), 2: ('y = 0', 'x'), 3: ('z + y = 1', '3*x^2/5')}


def film(ranks, reverse=False, attribute='', named=False, bodies='1 1\n2\n3', on=None, second=False):
    """A triangle at z = 1 with edge 1 on several constraints. Its own volume is 1/2 for the front body."""
    text = ''
    label = (lambda n: f'wall{n}') if named else str
    for n, rank in ranks.items():
        formula, content = PLANES[n]
        text += f'constraint {label(n)} content_rank {rank}\nformula: {formula}\ncontent\nc1: {content}\nc2: 0\nc3: 0\n'
    on = ' '.join(f'constraint {label(n)}' for n in (ranks if on is None else on))
    text += f'''vertices
1 0 0 1 fixed
2 1 0 1 fixed
3 0 1 1 fixed
{'4 0 -1 1 fixed' if second else ''}
edges
1 {'2 1' if reverse else '1 2'} {on}
2 2 3
3 3 1
{"""4 1 4
5 4 2""" if second else ''}
faces
1 {-1 if reverse else 1} 2 3 {attribute}
{"2 -1 4 5" if second else ''}
bodies
{bodies}
'''
    return re.sub(r'\n\n+', '\n', text)


def sides(ranks, reverse=False):
    """Exact volumes of the front and back body of the triangle."""
    high, low = max(ranks.values()), min(ranks.values())
    if reverse:
        high, low = low, high
    return (0.5 + sum(INTEGRAL[n] for n, r in ranks.items() if r == high),
            -0.5 - sum(INTEGRAL[n] for n, r in ranks.items() if r == low))


BOUNDARY = '''boundary 1 parameters 1
x1: p1
x2: 0
x3: 1
content
c1: 3
c2: 0
c3: 0
vertices
1 0 boundary 1 fixed
2 1 boundary 1 fixed
3 0 1 1 fixed
edges
1 1 2 boundary 1
2 2 3
3 3 1
faces
1 1 2 3
bodies
1 1
2
3
'''

# A closed string cell with a corner on two walls, and an open chain with one end there.
WALLS = '''string
space_dimension 2
constraint 1 content_rank RANK1
formula: y = 0
content
c1: 2*x+1
constraint 2 content_rank RANK2
formula: x = 0
content
c1: 5*y+7
'''
CORNER = WALLS + '''vertices
1 0 0 constraint 1 constraint 2 fixed
2 2 0 constraint 1 fixed
3 1 3 fixed
4 0 2 constraint 2 fixed
edges
1 1 2
2 2 3
3 3 4
4 4 1
faces
1 1 2 3 4
bodies
1 1
2
3
'''
CHAIN = WALLS + '''vertices
1 0 0 constraint 1 constraint 2 fixed
2 2 1 fixed
3 1 3 fixed
4 0 2 constraint 2 fixed
edges
1 1 2
2 2 3
3 3 4
faces
1 1 2 3
bodies
1 1
2
3
'''
STRING_BOUNDARY = '''string
space_dimension 2
boundary 1 parameters 1
x1: p1
x2: 0
content
c1: 4*x+1
vertices
1 0 boundary 1 fixed
2 2 boundary 1 fixed
3 1 1 fixed
edges
1 2 3
2 3 1
faces
1 1 2
bodies
1 1
2
3
'''

MOVE = 'set facet[1] frontbody 2'
BACK = 'set facet[1] backbody 3'
# Commands, then the numbers of the front and back body at the end.
EDITS = {
    'none': ([], 1, None),
    'front': ([MOVE], 2, None),
    'back': ([BACK], 1, 3),
    'both': ([MOVE, BACK], 2, 3),
    'front there and back': ([MOVE, 'set facet[1] frontbody 1'], 1, None),
    'removed': (['unset facet[1] frontbody'], None, None),
    'removed and set': (['unset facet[1] frontbody', MOVE], 2, None),
    'to the other side': ([BACK, 'set facet[1] frontbody 3', 'set facet[1] backbody 1'], 3, 1),
}


def expect(front, back, values):
    return [(values[0] if i == front else 0) + (values[1] if i == back else 0) for i in (1, 2, 3)]


RANKS = {'different': {1: 1, 2: 2}, 'descending': {1: 2, 2: 1}, 'equal': {1: 1, 2: 1}, 'negative': {1: -1, 2: -2},
         'equal negative': {1: -1, 2: -1}, 'one negative': {1: -1}, 'mixed': {1: -1, 2: 1}, 'three': {1: 2, 2: 1, 3: 3},
         'three negative': {1: -2, 2: -5, 3: -3}, 'far': {1: -2000000000, 2: 2000000000}}
Q = ('-q',)
cases = {}
for how, options in (('', ()), (', -q', Q)):
    for label, ranks in RANKS.items():
        for reverse in (False, True):
            for edit, (commands, front, back) in EDITS.items():
                if edit in ('none', 'front', 'back', 'both') or label in ('different', 'one negative'):
                    name = f'{label} ranks, {"reversed edge, " if reverse else ""}{edit}{how}'
                    cases[name] = compare(name, film(ranks, reverse), commands,
                                          expect(front, back, sides(ranks, reverse)), options, [(), Q])
    for edit, (commands, front, back) in EDITS.items():
        name = f'boundary, {edit}{how}'
        # A boundary integral counts against the front body, the opposite of a constraint.
        cases[name] = compare(name, BOUNDARY, commands, expect(front, back, (-2.5, 2.5)), options)
        for label, model in (('corner', CORNER), ('chain', CHAIN)):
            for ranks in ((1, 2), (2, 1), (1, 1), (-1, -2), (-1, -1)):
                name = f'string {label}, ranks {ranks}, {edit}{how}'
                text = model.replace('RANK1', str(ranks[0])).replace('RANK2', str(ranks[1]))
                cases[name] = compare(name, text, commands, None, options, [(), Q])
        name = f'string boundary, {edit}{how}'
        cases[name] = compare(name, STRING_BOUNDARY, commands, None, options)
    name = f'named constraints{how}'
    cases[name] = compare(name, film(RANKS['different'], named=True), [MOVE, BACK],
                          expect(2, 3, sides(RANKS['different'])), options)
    name = f'NONCONTENT facet{how}'
    cases[name] = compare(name, film(RANKS['different'], attribute='noncontent'), [MOVE, BACK], [0, 0, 0], options)
    name = f'refined after{how}'
    cases[name] = compare(name, film(RANKS['different']), [MOVE, BACK, 'r', 'r'],
                          expect(2, 3, sides(RANKS['different'])), options)
    # Facet 2 lies on the other side of edge 1, so that edge adds 3 or 0.5 with opposite signs.
    name = f'two facets{how}'
    front, back = sides(RANKS['different'])
    cases[name] = compare(name, film(RANKS['different'], second=True, bodies='1 1\n2 2\n3'),
                          ['set facet[1] backbody 2', 'set facet[2] backbody 3', 'set facet[1] frontbody 3',
                           'set facet[2] frontbody 1'], None, options)
    three = {1: 1, 2: 2, 3: 3}
    name = f'constraint removed{how}'
    cases[name] = compare(name, film(three), [BACK, 'unset edge[1] constraint 3', 'unset edge[1] constraint 1'],
                          expect(1, 3, sides({2: 2})), options)
    name = f'constraint added, rising{how}'
    cases[name] = compare(name, film(three, on=[1]), [BACK, 'set edge[1] constraint 2', 'set edge[1] constraint 3'],
                          expect(1, 3, sides(three)), options)
    name = f'constraint added, falling{how}'
    cases[name] = compare(name, film(three, on=[3]), [BACK, 'set edge[1] constraint 2', 'set edge[1] constraint 1'],
                          expect(1, 3, sides(three)), options)
    for label, before, wanted in (('removed', [], (0.5, -0.5)), ('removed and set', ['set edge[1] boundary 1'],
                                                                  (-2.5, 2.5))):
        name = f'boundary {label}{how}'
        cases[name] = compare(name, BOUNDARY, [BACK, 'unset edge[1] boundary 1', *before], expect(1, 3, wanted), options)
for label, setup in (('quadratic', ['M 2']), ('Lagrange 3', ['lagrange 3'])):
    for ranks in ('different', 'negative'):
        name = f'{label}, {ranks} ranks'
        cases[name] = compare(name, film(RANKS[ranks]), [*setup, MOVE, BACK], expect(2, 3, sides(RANKS[ranks])), Q)
    name = f'{label} boundary'
    cases[name] = compare(name, BOUNDARY, [*setup, MOVE, BACK], expect(2, 3, (-2.5, 2.5)), Q)


def step(name, model, target, setup=(), others=None):
    """Move with a fixed body volume. The gradients of the content integrals decide where the vertices go, so the first
    step must agree with the others, pairs of model and options, and four steps must reach the target. The small
    tolerance makes both modes project until they converge, because they count the default one differently."""
    def check():
        folder = work/f"{list(cases).index(name)}-{re.sub(r'[^A-Za-z0-9]+', '-', name)}"
        folder.mkdir()
        first, ends, texts = [], [], []
        for n, (text, options) in enumerate([(model, ()), *([(model, Q)] if others is None else others)]):
            (folder/f'm{n}.fe').write_text(text)
            code, out = run(folder, f'm{n}.fe', [
                *setup, 'target_tolerance := 1e-12', 'recalc', 'printf "@s=%.15g\\n",body[1].volume', 'm .01', 'g', 'recalc',
                'printf "@v=%.15g\\n",body[1].volume', 'printf "@v=%.15g\\n",body[1].pressure',
                'foreach vertex vv do printf "@v=%.15g\\n@v=%.15g\\n",vv.x,vv.y', 'g', 'g', 'g', 'recalc',
                'printf "@e=%.15g\\n",body[1].volume'], options)
            first.append(volumes(out))
            ends += [[float(x) for x in re.findall(f'@{mark}=(\\S+)', out)] for mark in 'se']
            texts.append((code, re.findall(r'^.*(?:WARNING|ERROR).*$', out, re.M)))
        good = [all(len(x) > 4 and near(x, first[0], len(x), 1e-10) for x in first),
                all(len(x) == 1 for x in ends) and all(abs(x[0] - target) > 1e-3 for x in ends[::2]) and
                all(abs(x[0] - target) < 1e-6 for x in ends[1::2]), all(t == (0, []) for t in texts)]
        return all(good), (good, target, ends, texts, first)
    return check


def loose(ranks, reverse=False, attribute='', back=False, change=lambda text: text):
    """The triangle of film() with free vertices, so that its edge slides along the line, and a fixed volume."""
    values = sides(ranks, reverse)
    target = (0 if attribute == 'noncontent' else values[1] if back else values[0]) + (0 if attribute else 0.05)
    text = film(ranks, reverse, attribute, bodies=f'1 {-1 if back else 1} volume {target}')
    text = re.sub(r'(?m)^([12] .*) fixed$', lambda m: m.group(1) + ' ' + ' '.join(f'constraint {n}' for n in ranks), text)
    return change(text), target


for order in ('M 1', 'M 2'):
    for label in ('different', 'descending', 'equal', 'negative', 'one negative', 'mixed'):
        for reverse in (False, True):
            for back in (False, True):
                for negative in (False, True):
                    name = f'step, {order}, {label} ranks{", reversed edge" if reverse else ""}' \
                           f'{", back body" if back else ""}{", orientation -1" if negative else ""}'
                    turn = (lambda text: re.sub(r'(?m)^(1 (?:1 2|2 1) .*)$', r'\1 orientation -1', text)) if negative \
                        else (lambda text: text)
                    model, target = loose(RANKS[label], reverse, back=back, change=turn)
                    if negative:  # the integrals change sign, the volume of the facet does not
                        plain = -0.5 if back else 0.5
                        old, target = target, 2*plain - (target - 0.05) + 0.05
                        model = model.replace(f'volume {old}', f'volume {target}')
                    cases[name] = step(name, model, target, [order])

# The end of an open chain slides on wall 1. Wall 2 is one-sided and not hit, so it changes nothing: the result must be
# the one without it, also with -q. A negative number turns the integral.
LOOSE = """string
space_dimension 2
constraint 1 content_rank RANK1
formula: y = 0
content
c1: 2*x+x^2
constraint 2 content_rank RANK2 nonnegative
formula: x = 0
content
c1: 5*y+7+x
vertices
1 .5 0 constraint WALL constraint 2
2 2 1 fixed
3 1 3 fixed
4 -1 2 fixed
edges
1 1 2
2 2 3
3 3 4
faces
1 1 2 3
bodies
1 SIDE1 volume TARGET
"""
for ranks in ((1, 2), (2, 1), (1, 1)):
    for side in (1, -1):
        for wall in (1, -1):
            # The integral of -y dx along the chain is 6.25, and the one at its end 1.25.
            target = side*(6.25 - wall*1.25) + .05
            text = LOOSE.replace('RANK1', str(ranks[0])).replace('RANK2', str(ranks[1])).replace('SIDE1', str(side))
            text = text.replace('WALL', str(wall)).replace('TARGET', str(target))
            alone = text.replace(f'constraint {wall} constraint 2', f'constraint {wall}')
            name = f'step, string, ranks {ranks}, side {side}, constraint {wall}'
            cases[name] = step(name, text, target, others=[(alone, ()), (alone, Q), (text, Q)])

            # The dump keeps the sign of a vertex, whether the number or a command gave it.
            for how, options in (('', ()), (', -q', Q)):
                name = f'chain end, ranks {ranks}, side {side}, constraint {wall}{how}'
                cases[name] = compare(name, text, [], [target - .05], options, [(), Q])
                if wall < 0:
                    name = f'chain end, ranks {ranks}, side {side}, orientation set{how}'
                    cases[name] = compare(name, text.replace('constraint -1', 'constraint 1'),
                                          ['set vertex[1] orientation -1'], [target - .05], options, [(), Q])


def slide(name, ranks, side, sign):
    """The end slides along wall 1 until it hits wall 2, whose integral then counts by its rank."""
    def check():
        folder = work/re.sub(r'\W+', '_', name.replace('-', 'm'))
        folder.mkdir()
        text = LOOSE.replace('RANK1', str(ranks[0])).replace('RANK2', str(ranks[1])).replace('SIDE1', str(side))
        text = text.replace('WALL', str(sign)).replace(' volume TARGET', '').replace('2 2 1 fixed', '2 -2 1 fixed')
        (folder/'m.fe').write_text(text)
        state = ['recalc', 'printf "@v=%.15g\\n@v=%.15g\\n@v=%d\\n",body[1].volume,vertex[1].x,'
                 'sum(vertex[1],hit_constraint 2)']
        rows, texts = [], []
        for options in ((), Q):
            _, out = run(folder, 'm.fe', [*state, 'm .1', *(['g', *state]*12), f'dump "d{len(rows)}.dmp"'], options)
            rows.append(volumes(out))
            texts += re.findall(r'^.*(?:WARNING|ERROR).*$', out, re.M)
        fresh = [volumes(run(folder, f'd{i}.dmp', state, o)[1]) for i in (0, 1) for o in ((), Q)]
        # Area of the polygon part, then the integrals of the constraints that count
        want = []
        for x, hit in zip(rows[0][1::3], rows[0][2::3]):
            inner = -((-2 - x)*.5 + 3*2 + (-2)*2.5)
            high = max(ranks) if hit else ranks[0]
            count = [r == high for r in ranks]        # the back body is the same region with the other sign
            want.append((inner, sign*((2*x + x*x)*count[0] + (7 + x)*(count[1] and bool(hit)))))
        volume = rows[0][0::3]
        # The end term has one sign for every step: found from the first, checked on the rest.
        good = [any(near(volume, [side*(a + s*b) for a, b in want], 13, 1e-10) for s in (1, -1)),
                near(rows[0], rows[1], 39, 1e-10), rows[0][2:3] == [0] and rows[0][-1:] == [1],
                all(near(f, rows[0][-3:], 3, 1e-10) for f in fresh), not texts]
        return all(good), (good, volume, want, fresh, texts[:3])
    return check


for ranks in ((1, 2), (2, 1), (1, 1)):
    for side in (1, -1):
        for sign in (1, -1):
            name = f'chain end meets a wall, ranks {ranks}, side {side}, constraint {sign}'
            cases[name] = slide(name, ranks, side, sign)


def end_energy(sign):
    """A constraint energy at a vertex takes its sign: energy, force and reload in both modes. Sign 0 is a boundary."""
    def check():
        folder = work/f'energy{sign}'.replace('-', 'm')
        folder.mkdir()
        wall, end = ('boundary 1 parameters 1\nx1: p1\nx2: 0', '.5 boundary 1') if not sign else \
            ('constraint 1\nformula: y = 0', f'.5 0 constraint {sign}')
        (folder/'m.fe').write_text(f"""string
space_dimension 2
{wall}
energy
e1: x^2+1
vertices
1 {end}
2 2 1 fixed
edges
1 1 2
""")
        show = ['recalc', 'printf "@v=%.15g\\n",total_energy', 'm 0', 'g 1', 'printf "@v=%.15g\\n",vertex[1].__force[1]']
        seen = []
        for i, options in enumerate(((), Q)):
            seen.append(volumes(run(folder, 'm.fe', [*show, f'dump "d{i}.dmp"'], options)[1]))
            seen += [volumes(run(folder, f'd{i}.dmp', show, o)[1]) for o in ((), Q)]
        want = [3.25**.5 + (sign or 1)*1.25, 1.5/3.25**.5 - (sign or 1)]
        return all(near(s, want, 2) for s in seen), (want, seen)
    return check


for sign in (1, -1, 0):
    cases[f'energy at a chain end, {f"constraint {sign}" if sign else "boundary"}'] = end_energy(sign)


def declared(rank, value, boundary=False):
    """value: the integer in the dump, or None for a refused declaration."""
    def check():
        folder = work/re.sub(r'\W+', '_', f'rank{rank}{boundary}'.replace('-', 'm').replace('.', 'p'))
        folder.mkdir()
        model = film({1: 5}).replace('content_rank 5', f'content_rank {rank}')
        if boundary:
            model = BOUNDARY.replace('parameters 1', f'parameters 1 content_rank {rank}')
        (folder/'m.fe').write_text(model)
        _, text = run(folder, 'm.fe', ['dump "a.dmp"'], ())
        dump = (folder/'a.dmp').read_text() if (folder/'a.dmp').exists() else ''
        found = re.findall(r'content_rank\s+(\S+)', dump)
        if value is None:
            return f'ERROR {3467 if boundary else 1911}' in text and not dump, text[-500:]
        return bool(dump) and 'ERROR' not in text and found == ([str(value)] if value else []), (found, text[-300:])
    return check


for boundary in (False, True):
    for rank, value in (('1.2', None), ('1.8', None), ('-0.5', None), ('1e12', None), ('-3e9', None), ('0/0', None),
                        ('2', 2), ('-7', -7), ('2.0', 2), ('(0.1*3*10)', 3), ('(1-4)', -3), ('0', 0)):
        cases[f'{"boundary" if boundary else "constraint"} content_rank {rank}'] = declared(rank, value, boundary)


def attempt(name):
    try:
        return name, *cases[name]()
    except (Exception, subprocess.TimeoutExpired) as problem:
        return name, False, f'{type(problem).__name__}: {str(problem)[:300]}'


with ThreadPoolExecutor(8) as pool:
    results = list(pool.map(attempt, cases))
for name, ok, detail in results:
    if not ok:
        print('FAIL', name, str(detail)[:700])
print(f'{sum(r[1] for r in results)}/{len(results)} passed; files in {work}')
sys.exit(not all(r[1] for r in results))
