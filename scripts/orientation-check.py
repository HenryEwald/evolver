"""Check reverse_orientation, and attaching edges to string bodies, on links, control points and integrals.

py -3 scripts/orientation-check.py <evolver CLI>

Every case dumps the surface before and after. The C command checks the links, and a fresh load of a dump gives
independent areas and volumes.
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
work = Path(tempfile.mkdtemp(prefix='evorient'))

# An open chain A B C D on facet 1, a facet with one edge, a bare edge, a square, and edges to attach.
STRING = '''string
space_dimension 2
quantity flow info_only method edge_vector_integral
vector_integrand:
q1: y^2
q2: x*y
vertices
1 0 0 fixed
2 1 1 fixed
3 2 1.5 fixed
4 3 0 fixed
5 5 5 fixed
6 6 5.5 fixed
7 8 8 fixed
8 9 8 fixed
9 0 4 fixed
10 1 4 fixed
11 1 5 fixed
12 0 5 fixed
edges
1 1 2 flow
2 2 3 flow
3 3 4 flow
4 5 6 flow
5 7 8 flow
6 9 10 flow
7 10 11 flow
8 12 11 flow
9 12 9 flow
10 4 1 flow
11 6 7 flow
faces
1 1 2 3
2 4
3 6 7 -8 9
bodies
1 1
2 2
3 3
'''
# Two cells that share edge 1.
CELLS = '''string
space_dimension 2
vertices
1 0 0 fixed
2 0 2 fixed
3 1 1 fixed
4 -2 1 fixed
edges
1 1 2
2 2 4
3 4 1
4 1 3
5 3 2
faces
1 1 2 3
2 4 5 -1
bodies
1 1
2 2
'''
# An edge that closes on itself through the period, bounding a facet by itself, and one without a facet.
LOOP = '''torus
string
space_dimension 2
periods
4 0
0 4
vertices
1 1 1 fixed
2 2 3 fixed
edges
1 1 1 + * color 4
2 2 2 * +
faces
1 1
'''
# A curved sheet of four facets around a point, with oriented integrals.
SHEET = '''quantity flux info_only method facet_vector_integral
vector_integrand:
q1: x*z+y
q2: y^2
q3: x+z^2
quantity turn info_only method edge_vector_integral
vector_integrand:
q1: y*z+1
q2: x^2
q3: x*y
vertices
1 0 0 0 fixed
2 1 0 0 fixed
3 1 1 0 fixed
4 0 1 0 fixed
5 .4 .6 .5
edges
1 1 2 turn
2 2 3 turn
3 3 4 turn
4 4 1 turn
5 1 5 turn
6 2 5 turn
7 3 5 turn
8 4 5 turn
9 1 3 turn
faces
1 1 6 -5 flux
2 2 7 -6 flux
3 3 8 -7 flux
4 4 5 -8 flux
5 -1 9 -2 flux
6 -3 -9 -4 flux
bodies
1 1 2 3 4 5 6
'''


class Run:
    def __init__(self, name, model, commands, options=()):
        folder = work/name
        folder.mkdir()
        (folder/'m.fe').write_text(model)
        # The CLI splits long input lines, so each command is short.
        text = '\n'.join(commands)
        text = re.sub(r'^@(\w+)$', r'dump "\1.dmp"' '\nprintf "@check \\1\\\\n"\nC\nprintf "@end\\\\n"', text, flags=re.M)
        p = subprocess.run([exe, '-p1', *options, 'm.fe'], input=text + '\nq\nq\n', text=True, cwd=folder, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15, errors='replace')
        self.code, self.text, self.folder, self.options = p.returncode, p.stdout, folder, options
        self.links = {k: re.sub(r'^(Enter command: )+', '', v, flags=re.M).strip()
                      for k, v in re.findall(r'@check (\w+)\n(.*?)@end', p.stdout, re.S)}

    def dump(self, name):
        path = self.folder/(name + '.dmp')
        return path.read_text() if path.exists() else ''

    def rows(self, name, section):
        """Element lines of a dump as {id: text without comments}."""
        found = re.search(r'^' + section + r'\b[^\n]*\n(.*?)(?=^(?:vertices|edges|faces|bodies|read)\b|\Z)',
                          self.dump(name), re.S | re.M)
        body = re.sub(r'\\\n', ' ', found.group(1)) if found else ''
        body = re.sub(r'/\*.*?\*/|//[^\n]*', '', body)
        return {int(l.split()[0]): ' '.join(l.split()[1:]) for l in body.splitlines() if l.split()}

    def edges_of(self, name, facet):
        row = self.rows(name, 'faces').get(facet)
        if row is None:
            return None
        return [int(x) for x in re.match(r'((?:[+-]?\d+(?:\s+|$))*)', row).group(1).split()]

    def points_of(self, name, facet):
        return [int(x) for x in re.search(r'vertices((?:\s+\d+)+)', self.rows(name, 'faces')[facet]).group(1).split()]

    def same(self, a, b):
        def rows(name, section):
            found = self.rows(name, section)
            # The facets of a body have no order.
            return {k: sorted(v.split()) for k, v in found.items()} if section == 'bodies' else found
        return bool(self.dump(a)) and all(rows(a, s) == rows(b, s) for s in ('vertices', 'edges', 'faces', 'bodies'))

    def alike(self, a, b):
        """same(), but a coordinate may have moved by a period and back, which rounds its last digits."""
        x, y = self.rows(a, 'vertices'), self.rows(b, 'vertices')
        return self.dump(a) != '' and list(x) == list(y) and all(
            near([float(v) for v in x[i].split()[:3]], [float(v) for v in y[i].split()[:3]], 3) and
            x[i].split()[3:] == y[i].split()[3:] for i in x) and all(
            self.rows(a, s) == self.rows(b, s) for s in ('edges', 'faces', 'bodies'))

    def clean(self, *names):
        """The C command reports nothing more than it did for the first dump."""
        first = self.links.get('a', 'missing')
        return self.code == 0 and 'Internal error' not in self.text and first.endswith('Checks completed.') and \
            all(self.links.get(n) == first for n in names)

    def values(self, name, items):
        """Values from a fresh load of a dump."""
        p = subprocess.run([exe, '-p1', *self.options, name + '.dmp'], text=True, cwd=self.folder, env=env,
                           input='\n'.join(f'printf "@v=%.15g\\n",{i}' for i in items) + '\nq\nq\n',
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15, errors='replace')
        return [float(x) for x in re.findall(r'@v=(\S+)', p.stdout)]

    def live(self, name):
        return [float(x) for x in re.findall(r'@' + name + r'=(\S+)', self.text)]


def show(name, items):
    return ['recalc'] + [f'printf "@{name}=%.15g\\n",{i}' for i in items]


def near(a, b, count):
    return len(a) == len(b) == count and all(abs(x - y) < 1e-12*max(1, abs(x)) for x, y in zip(a, b))


SURFACE = ['total_area', 'body[1].volume', 'flux.value', 'turn.value'] + [f'facet[{i}].area' for i in range(1, 7)]


def surface(name, setup, element, order=1, options=()):
    def check():
        # Bend every control point off its flat place.
        bend = ['foreach vertex vv do { vv.x += .03*sin(5*vv.y+vv.z) }',
                'foreach vertex vv do { vv.z += .04*sin(4*vv.x+3*vv.y) }']
        r = Run(f'{name}-{element}', SHEET, [*setup, *bend, *show('a', SURFACE), '@a',
                f'reverse_orientation {element}', *show('b', SURFACE), '@b',
                f'reverse_orientation {element}', *show('c', SURFACE), '@c'], options)
        a, b, c = (r.live(k) for k in 'abc')
        count = len(SURFACE)
        good = [r.clean('b', 'c'), r.same('a', 'c'), not r.same('a', 'b'), near(a, b, count), near(a, c, count),
                near(b, r.values('b', SURFACE), count)]
        edges, links = r.rows('b', 'edges'), []
        for f in r.rows('a', 'faces'):
            x, y = r.edges_of('a', f), r.edges_of('b', f)
            back = [-e for e in reversed(x)]
            links.append(y == [-e for e in x] if element == 'edges' else y in [back[i:] + back[:i] for i in range(3)])
            if order > 1:
                p, q = r.points_of('a', f), r.points_of('b', f)
                links.append(len(set(p)) == len(p) and sorted(p) == sorted(q) and (element == 'facets') == (p != q))
                # The sides of the control triangle hold the points of the edges, in the same direction.
                row = [q[sum(order + 1 - k for k in range(j)):][:order + 1 - j] for j in range(order + 1)]
                sides = [row[0], [x[-1] for x in row], [x[0] for x in reversed(row)]]
                for e, side in zip(y, sides):
                    held = [int(v) for v in edges[abs(e)].split()[:order + 1]]
                    links.append(side == (held if e > 0 else held[::-1]))
        return all(good) and all(links), (good, links.count(False), a, b, c)
    return check


def periodic(order, element):
    def check():
        # Control points inside an edge lie in the cell of its tail, and those inside a facet in the cell of its first
        # vertex. Each of the two bodies fills half of the unit cell.
        items = ['total_area', 'max(facet,area)', 'min(facet,area)', 'body[1].volume', 'body[2].volume']
        r = Run(f'periodic-{order}-{element}', (root/'fe/twointor.fe').read_text(),
                ['g 3', 'M 2' if order == 'quadratic' else f'lagrange {order}', 'g 2', *show('a', items), '@a', f'reverse_orientation {element}',
                 *show('b', items), '@b', f'reverse_orientation {element}', *show('c', items), '@c'])
        a, b, c = (r.live(k) for k in 'abc')
        same = r.alike if element == 'edges' and order != 1 else r.same
        good = [r.clean('b', 'c'), same('a', 'c'), near(a, b, 5), near(a, c, 5),
                near(b, r.values('b', items), 5), near([.5, .5], b[3:], 2)]
        return all(good), (good, a, b, c)
    return check


AREAS = [f'body[{i}].volume' for i in (1, 2, 3)] + ['flow.value']


def string(command, facet, expected, options=(), model=STRING, setup=()):
    """Reverse twice. The facet must list the expected edges after one reversal."""
    def check():
        items = AREAS if model is STRING else ['total_length']
        r = Run(name_of('string', command, options, setup), model, [*setup, *show('a', items), '@a', command,
                *show('b', items), '@b', command, *show('c', items), '@c'], options)
        a, b, c = (r.live(k) for k in 'abc')
        others = {f: v for f, v in r.rows('a', 'faces').items() if f != facet}
        good = [r.clean('b', 'c'), r.same('a', 'c'), r.edges_of('b', facet) == expected,
                all(r.rows('b', 'faces').get(f) == v for f, v in others.items()),
                near(a, b, len(items)), near(a, c, len(items)),
                near(b, r.values('b', items), len(items))]
        return all(good), (good, r.edges_of('b', facet), a, b, c, r.values('b', items), r.links)
    return check


names = {}


def name_of(*parts):
    name = re.sub(r'\W+', '-', ' '.join(map(str, parts)))[:60].strip('-')
    names[name] = names.get(name, 0) + 1
    return f'{name}-{names[name]}'


def attach(commands, facets, warning=None, options=(), model=STRING, unchanged=False, known=None, bodies=3):
    """Run body assignments. Facets {id: edges, or None when gone} are the lists wanted at the end.

    Known gives the volumes of a surface with a facet that lost all its edges. Its dump loads too (FIX-418)."""
    def check():
        items = [f'body[{i}].volume' for i in range(1, bodies + 1)]
        r = Run(name_of('attach', *commands, options), model, [*show('a', items), '@a', *commands, *show('b', items),
                '@b', 'dissolve edge[4]', '@c', 'r', '@d', 'reverse_orientation edges', '@e'], options)
        a, b = r.live('a'), r.live('b')
        wanted = r.values('b', items)
        if model is STRING:  # Vertex 5 is on edge 4 only, so removing the edge leaves it alone.
            for k in 'cde':
                r.links[k] = r.links.get(k, '').replace('Vertex 5 has no edges.\n', '', 1)
        good = [r.clean('b', 'c', 'd', 'e'), all(r.edges_of('b', f) == e for f, e in facets.items()),
                ('WARNING' in r.text) == bool(warning) and (not warning or f'WARNING {warning}' in r.text),
                near(b, wanted, bodies), not known or near(b, known, bodies)]
        if unchanged:
            good += [r.same('a', 'b'), near(a, b, bodies)]
        return all(good), (good, {f: r.edges_of('b', f) for f in facets}, a, b, wanted, r.links)
    return check


cases = {}
for how, options in (('', ()), (' with -q', ('-q',))):
    for element in ('facets', 'edges'):
        cases[f'linear sheet, {element}{how}'] = surface('linear' + how[-1:], ['r'], element, options=options)
        cases[f'quadratic sheet, {element}{how}'] = surface('quadratic' + how[-1:], ['r', 'M 2'], element,
                                                            options=options)
    cases.update({
        f'middle edge of an open chain{how}': string('reverse_orientation edge[2]', 1, [1, -2, 3], options),
        f'first edge of an open chain{how}': string('reverse_orientation edge[1]', 1, [-1, 2, 3], options),
        f'last edge of an open chain{how}': string('reverse_orientation edge[3]', 1, [1, 2, -3], options),
        f'edge of a closed facet{how}': string('reverse_orientation edge[7]', 3, [6, -7, -8, 9], options),
        f'first edge of a closed facet{how}': string('reverse_orientation edge[6]', 3, [-6, 7, -8, 9], options),
        f'bare edge{how}': string('reverse_orientation edge[5]', 1, [1, 2, 3], options),
        f'open facet{how}': string('reverse_orientation facet[1]', 1, [-3, -2, -1], options),
        f'closed facet{how}': string('reverse_orientation facet[3]', 3, [-6, -9, 8, -7], options),
        f'edge added at the end{how}': attach(['set edge[11] frontbody 2'], {2: [4, 11]}, options=options),
        f'back of an edge added at the end{how}': attach(['reverse_orientation edge[11]', 'set edge[11] backbody 2'],
                                                         {2: [4, -11]}, options=options),
        f'edge added at the start{how}': attach(['unset edge[1] frontbody', 'set edge[1] frontbody 1'],
                                                {1: [1, 2, 3]}, options=options, unchanged=True),
        f'edge that closes a chain{how}': attach(['set edge[10] frontbody 1'], {1: [10, 1, 2, 3]}, options=options),
        f'distant edge refused{how}': attach(['set edge[5] frontbody 1'], {1: [1, 2, 3]}, 2058, options,
                                             unchanged=True),
        f'edge of another facet refused{how}': attach(['set edge[4] frontbody 1'], {1: [1, 2, 3], 2: [4]}, 2058,
                                                      options, unchanged=True),
        f'edge refused by a closed facet{how}': attach(['set edge[1] frontbody 3'], {1: [1, 2, 3]}, 2058, options,
                                                       unchanged=True),
        f'sole side removed{how}': attach(['unset edge[4] frontbody'], {1: [1, 2, 3], 2: []}, options=options,
                                          known=[-2.5, 0, 1]),
        f'sole side removed and set again{how}': attach(['unset edge[4] frontbody', 'set edge[4] frontbody 2'],
                                                        {2: [4]}, options=options, unchanged=True),
        f'sole side of a closed facet removed{how}': attach(['unset edge[7] frontbody'], {3: [-8, 9, 6]},
                                                            options=options),
        f'freed links are reused{how}': attach(['unset edge[4] frontbody', 'set edge[5] frontbody 2',
                                                'reverse_orientation edge[4]', 'reverse_orientation edge[4]'],
                                               {1: [1, 2, 3], 2: [5]}, options=options),
        f'empty facet reversed{how}': attach(['unset edge[4] frontbody', 'reverse_orientation facet[2]',
                                              'reverse_orientation facet[2]'], {1: [1, 2, 3], 2: [], 3: [6, 7, -8, 9]},
                                             options=options, known=[-2.5, 0, 1]),
        f'empty facet dissolved{how}': attach(['unset edge[4] frontbody', 'dissolve facet[2]'],
                                              {1: [1, 2, 3], 2: None, 3: [6, 7, -8, 9]}, options=options),
        f'one side of a shared edge removed{how}': attach(['unset edge[1] frontbody'], {1: [2, 3], 2: [4, 5, -1]},
                                                          options=options, model=CELLS, bodies=2),
    })
cases['loop of one edge'] = string('reverse_orientation edge[1]', 1, [-1], model=LOOP)
cases['facet of one looped edge'] = string('reverse_orientation facet[1]', 1, [-1], model=LOOP)
cases['bare edge without links'] = string('reverse_orientation edge[4]', 1, [1, 2, 3],
                                          setup=['dissolve facet[2]'])
for order in (2, 3, 4, 5, 6):
    for element in ('facets', 'edges'):
        cases[f'order {order} sheet, {element}'] = surface(f'order{order}', [f'lagrange {order}'], element, order)
for order in (1, 'quadratic', 2, 3, 4):
    for element in ('facets', 'edges'):
        cases[f'order {order} periodic, {element}'] = periodic(order, element)


def attempt(name):
    try:
        return name, *cases[name]()
    except (Exception, subprocess.TimeoutExpired) as problem:
        return name, False, f'{type(problem).__name__}: {str(problem)[:300]}'


with ThreadPoolExecutor(8) as pool:
    results = list(pool.map(attempt, cases))
for name, ok, detail in results:
    print('PASS' if ok else 'FAIL', name, '' if ok else str(detail)[:1500])
print(f'{sum(r[1] for r in results)}/{len(results)} passed; files in {work}')
sys.exit(not all(r[1] for r in results))
