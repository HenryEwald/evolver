"""Pop small films at one edge and check the whole mesh afterwards.

py -3 scripts/pop-check.py <evolver CLI> [name filter]

Every case pops with a time limit and then checks: the engine's own consistency run (facetedge links in both
directions, element lists, bodies), three different edges in a closed loop on each facet, valid vertex and edge
numbers, facets counted at each edge, fixed and pinned vertices at their place, no second fixed vertex, fixed edges
where they were, constraints of the edges, and an area that grew by no more
than the first small displacement of a new vertex. Cases in turned frames must pop as in the first one. The topology cache is compared with the
links after each command (EVOLVER_MESHCACHE=check).
"""
from concurrent.futures import ThreadPoolExecutor
from math import cos, radians, sin
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
only = sys.argv[2] if len(sys.argv) > 2 else ''
work = Path(tempfile.mkdtemp(prefix='evpop'))
env = dict(os.environ, EVOLVER_MESHCACHE='check', EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
results = []

LIST = r'''
printf "@area %.15g\n",total_area
foreach vertex vv do printf "@v %d %.15g %.15g %.15g %d\n",vv.id,vv.x,vv.y,vv.z,vv.fixed
foreach edge ee do printf "@e %d %d %d %d %d\n",ee.id,ee.vertex[1].id,ee.vertex[2].id,ee.valence,ee.fixed
foreach facet ff do printf "@b %d %d %d\n",ff.id,ff.frontbody,ff.backbody
foreach facet ff do printf "@f %d %d %d %d\n",ff.id,ff.edge[1].oid,ff.edge[2].oid,ff.edge[3].oid
'''


class Mesh:
    def __init__(self, text):
        rows = [line.split() for line in re.findall(r'^@(.*)$', text, re.M)]
        self.area = float(next(r[1] for r in rows if r[0] == 'area'))
        self.v = {int(r[1]): (tuple(map(float, r[2:5])), r[5] == '1') for r in rows if r[0] == 'v'}
        self.e = {int(r[1]): (int(r[2]), int(r[3]), int(r[4]), r[5] == '1') for r in rows if r[0] == 'e'}
        self.b = {int(r[1]): {int(r[2]), int(r[3])} for r in rows if r[0] == 'b'}
        self.f = {int(r[1]): tuple(map(int, r[2:5])) for r in rows if r[0] == 'f'}

    def ends(self, e):
        a, b = self.e[abs(e)][:2]
        return (a, b) if e > 0 else (b, a)

    def degree(self, v):
        return sum(v in e[:2] for e in self.e.values())

    def at(self, point, tol=1e-9):
        return [v for v, (x, _) in self.v.items() if max(abs(p - q) for p, q in zip(x, point)) < tol]


def film(angles, *, head='', tail='', edge='', wings=None, facets=None, top='', bodies='', apex=None, length=1,
         refine=()):
    """Triangles that share edge 1, which runs from vertex 1 to vertex 2 along x. Facet i has its third vertex at
    angles[i] in the yz plane; its other edges are 2i (from vertex 2) and 2i+1 (back to vertex 1), i from 1."""
    wings, facets, apex = wings or {}, facets or {}, apex or {}
    out = [top, 'vertices', f'1 0 0 0 {tail}', f'2 {length} 0 0 {head}']
    for i, a in enumerate(angles):
        out.append(f'{i + 3} {length/2} {cos(radians(a)):.15g} {sin(radians(a)):.15g} {apex.get(i + 1, "")}')
    out += ['edges', f'1 1 2 {edge}']
    for i in range(1, len(angles) + 1):
        out += [f'{2*i} 2 {i + 2} {wings.get(2*i, "")}', f'{2*i + 1} {i + 2} 1 {wings.get(2*i + 1, "")}']
    out.append('faces')
    out += [f'{i} 1 {2*i} {2*i + 1} {facets.get(i, "")}' for i in range(1, len(angles) + 1)]
    return '\n'.join(out + [bodies, ''])


def problems(before, after, text, error=None):
    """Everything that is wrong with the mesh after the pop. The pop must end with this error number, if any."""
    bad = []
    found = [t.strip() for t in text[text.rindex('@f '):].partition('Checks completed')[0].splitlines()[1:] if t.strip()]
    if 'Checks completed' not in text or found:
        bad.append('engine check: ' + '; '.join(found[:4]))
    errors = re.findall(r'^.*ERROR.*$', text, re.M)
    if error and any(f'ERROR {error}:' in line for line in errors):
        errors = [line for line in errors if f'ERROR {error}:' not in line]
    elif error:
        errors.append(f'no error {error}')
    bad += errors
    count = dict.fromkeys(after.e, 0)
    for e, (a, b, *_) in after.e.items():
        if a not in after.v or b not in after.v or a == b:
            bad.append(f'edge {e} joins vertices {a} and {b}')
    for f, edges in after.f.items():
        if len({abs(e) for e in edges}) != 3 or any(abs(e) not in after.e for e in edges):
            bad.append(f'facet {f} has edges {edges}')
            continue
        for e, n in zip(edges, edges[1:] + edges[:1]):
            count[abs(e)] += 1
            if after.ends(e)[1] != after.ends(n)[0]:
                bad.append(f'facet {f} is open between edges {e} and {n}')
    bad += [f'edge {e} has valence {after.e[e][2]} and {n} facets' for e, n in count.items() if n != after.e[e][2]]
    for v, (x, fixed) in before.v.items():
        if fixed and (v not in after.v or after.v[v] != (x, True)):
            bad.append(f'fixed vertex {v} changed')
    old = [x for x, fixed in before.v.values() if fixed]
    for v, (x, fixed) in after.v.items():
        if fixed and v not in before.v and not on_wire(before, x):
            bad.append(f'new fixed vertex {v} at {x}')
        elif fixed and v not in before.v and x in old:
            bad.append(f'second fixed vertex {v} at {x}')
    if after.area > before.area*1.005:
        bad.append(f'area grew from {before.area} to {after.area}')
    return bad


def on_wire(mesh, x):
    """x is on a fixed edge, where a refinement may put a fixed vertex"""
    for a, b, _, fixed in mesh.e.values():
        if fixed:
            p, q = mesh.v[a][0], mesh.v[b][0]
            d = [j - i for i, j in zip(p, q)]
            t = sum((k - i)*s for i, k, s in zip(p, x, d))/sum(s*s for s in d)
            if -1e-9 < t < 1 + 1e-9 and max(abs(i + t*s - k) for i, k, s in zip(p, x, d)) < 1e-9:
                return True
    return False


def run(name, model, setup, pop, table='', earlier=''):
    folder = work/re.sub(r'\W+', '-', name)
    folder.mkdir()
    (folder/'m.fe').write_text(model)
    (folder/'t.phase').write_text(table)
    (folder/'earlier.fe').write_text(earlier)
    if earlier:
        setup = 'pop edges[1]\nload "m.fe"\n' + setup
    text = f'{setup}\n{LIST}\nprintf "@@pop\\n"\n{pop}\nprintf "@@done\\n"\n{LIST}C\nq\nq\n'
    try:
        p = subprocess.run([exe, '-p1', 'earlier.fe' if earlier else 'm.fe'], input=text, text=True, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, cwd=folder, env=env, timeout=10, errors='replace')
    except subprocess.TimeoutExpired:
        return None, None, 'no result in 10 s'
    out = p.stdout.replace('Enter command: ', '\n')
    if p.returncode or '@@done' not in out:
        return None, None, f'exit code {p.returncode}: ' + ' '.join(out.split())[-300:]
    first, rest = out.split('@@pop', 1)
    return Mesh(first), Mesh(rest.split('@@done', 1)[1]), rest


def case(name, model, want, pop='pop edges[1]', setup='', table='', earlier='', error=None, frame=None):
    """earlier: a model that pops its edge 1 in the same process first. frame: axes in which the model is popped too, with
    the same mesh as the result."""
    if only not in name:
        return
    before, after, text = run(name, model, setup, pop, table, earlier)
    if before is None:
        bad = [text]
    else:
        bad = problems(before, after, text, error) + [why for ok, why in want(before, after, text) if not ok]
        if frame:
            start, other, text = run(name + ' turned', turned(model, frame), setup, pop, table, earlier)
            bad += [text] if start is None else problems(start, other, text, error) + unlike(after, other, frame)
    results.append(not bad)
    print(('ok   ' if not bad else 'FAIL ') + name + ''.join('\n       ' + b.strip()[:300] for b in bad[:6]), flush=True)


def turn(frame, x):
    return [sum(a*b for a, b in zip(axis, x)) for axis in frame]


def turned(model, frame):
    """the model with its vertices turned"""
    head, rest = model.split('vertices\n', 1)
    rows, rest = rest.split('edges\n', 1)
    out = []
    for row in rows.splitlines():
        n, x, y, z, *more = row.split()
        out.append(' '.join([n, *('%.16g' % q for q in turn(frame, (float(x), float(y), float(z)))), *more]))
    return head + 'vertices\n' + '\n'.join(out) + '\nedges\n' + rest


def unlike(one, other, frame):
    """differences between the results in the first frame and in the turned one"""
    if (one.e, one.f, one.b, set(one.v)) != (other.e, other.f, other.b, set(other.v)):
        return ['another pop in the turned frame']
    return [f'vertex {v} is at {other.v[v][0]} in the turned frame' for v, (x, _) in one.v.items()
            if max(abs(p - q) for p, q in zip(turn(frame, x), other.v[v][0])) > 1e-9]


def rotation(axis, angle):
    n = sum(a*a for a in axis)**.5
    x, y, z = (a/n for a in axis)
    c, s = cos(radians(angle)), sin(radians(angle))
    return [[c + x*x*(1 - c), x*y*(1 - c) - z*s, x*z*(1 - c) + y*s],
            [x*y*(1 - c) + z*s, c + y*y*(1 - c), y*z*(1 - c) - x*s],
            [x*z*(1 - c) - y*s, y*z*(1 - c) + x*s, c + z*z*(1 - c)]]


def same(before, after, text=''):
    return [(before.v == after.v and before.e == after.e and before.f == after.f, 'the mesh changed')]


def counts(v, e, f):
    def want(before, after, text):
        got = len(after.v) - len(before.v), len(after.e) - len(before.e), len(after.f) - len(before.f)
        return [(got == (v, e, f), f'{got} new vertices, edges and facets, not {(v, e, f)}')]
    return want


def both(*wants):
    return lambda b, a, t: [r for w in wants for r in w(b, a, t)]


def whole(*vertices):
    """these vertices keep every facet that met them"""
    def want(before, after, text):
        def fan(m, v):
            return sum(v in {x for e in f for x in m.ends(e)} for f in m.f.values())
        return [(fan(after, v) >= fan(before, v), f'vertex {v} has {fan(after, v)} facets, not {fan(before, v)}')
                for v in vertices]
    return want


def split(*vertices):
    """these vertices are parted"""
    def want(before, after, text):
        return [(len(after.v) > len(before.v), 'no vertex was split')] + [
            (after.degree(v) < before.degree(v) or any(
                w not in before.v and max(abs(p - q) for p, q in zip(after.v[w][0], after.v[v][0])) < .1
                for w in after.v), f'vertex {v} was not split') for v in vertices]
    return want


def single(*vertices):
    """no copy of these vertices exists near them"""
    def want(before, after, text):
        return [(after.at(after.v[v][0], .1) == [v], f'vertices {after.at(after.v[v][0], .1)} at vertex {v}')
                for v in vertices]
    return want


def attached(*edges):
    """these edges keep their ends"""
    def want(before, after, text):
        return [(after.e[e][:2] == before.e[e][:2], f'edge {e} joins {after.e[e][:2]}, not {before.e[e][:2]}')
                for e in edges]
    return want


def septa(n, *bodies):
    """n facets part these two bodies, where none did"""
    def want(before, after, text):
        got = [sum(b == set(bodies) for b in m.b.values()) for m in (before, after)]
        return [(got == [0, n], f'{got[1]} facets are between bodies {bodies}, not {n}')]
    return want


def pulled(*facets):
    """edge 1 went with these facets of the old ones"""
    def want(before, after, text):
        got = sorted(f for f in before.f if 1 in map(abs, after.f[f]))
        return [(got == sorted(facets), f'facets {got} came off the edge, not {sorted(facets)}')]
    return want


def on_old(*vertices):
    """every new vertex is at one of these old ones, and each of these has one"""
    def want(before, after, text):
        got = sorted(x for v, (x, _) in after.v.items() if v not in before.v)
        return [(got == sorted(before.v[v][0] for v in vertices), f'new vertices are at {got}')]
    return want


def on_four(*edges):
    """these edges are on constraint 4 after the pop, and no others"""
    def want(before, after, text):
        got = sorted(int(e) for e in re.findall(r'^@c e (\d+)', text, re.M))
        return [(got == sorted(edges), f'edges {got} are on constraint 4, not {sorted(edges)}'),
                ('@c v' not in text, 'a vertex is on constraint 4')]
    return want


def says(*lines):
    """verbose output names these edges as the next ones, in this order"""
    def want(before, after, text):
        got = re.findall(r'Propagating pop to edge (\S+)', text)
        return [(got == list(lines), f'the pop goes on to edges {got}, not {list(lines)}')]
    return want


FOUR = (0, 40, 180, 220)           # one narrow wedge between facets 1 and 2, one between 3 and 4
NARROW = (0, 40, 150, 260)         # one narrow wedge
WALLS = '''constraint 1
formula: z = 0
constraint 2
formula: x = 0
constraint 3
formula: y = 0
constraint 4 nonwall
formula: z = 0
constraint 5
formula: x = 1
'''
WIDE = (20, 160)                   # two facets on the wall z = 0, more than 90 degrees apart
ON = 'constraint 1'
PIN = 'constraints 1 2 3'
PINHEAD = 'constraints 1 3 5'
TWO = 'bodies\n1 1 -2 3 -4\n'   # opposite wedges are one body
CON4 = """foreach edge ee where on_constraint 4 do printf "@c e %d\\n",ee.id
foreach vertex vv where on_constraint 4 do printf "@c v %d\\n",vv.id
"""


def strip(n, angles=WIDE, *, closed=False, edge=None, ends=('', '')):
    """Two films along n edges of the wall z = 0, or around a square with four. Wall vertices are 1 to m, the outer rims
    of the two films follow. Wall edge i runs from vertex i to i + 1."""
    m = n if closed else n + 1
    ring = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    where = [(*[3*q for q in ring[i]], 0) if closed else (i, 0, 0) for i in range(m)]
    rows = [list(where)]
    for k, a in enumerate(angles):
        c, h = cos(radians(a)), sin(radians(a))
        rows.append([((3 + c)*ring[i][0], (3 + c)*ring[i][1], h) if closed else (i, c, h) for i in range(m)])
    out = [WALLS, 'vertices']
    for k, row in enumerate(rows):
        for i, x in enumerate(row):
            pin = ends[0] if i == 0 else ends[1] if i == m - 1 else ''
            out.append(f'{k*m + i + 1} {x[0]:.15g} {x[1]:.15g} {x[2]:.15g} ' + (f'{edge or ON} {pin}' if k == 0 else ''))
    edges, faces, seen = [], [], {}

    def oid(a, b, more=''):
        if (b, a) in seen:
            return -seen[b, a]
        if (a, b) not in seen:
            seen[a, b] = len(edges) + 1
            edges.append(f'{len(edges) + 1} {a} {b} {more}')
        return seen[a, b]
    for i in range(n):
        oid(i + 1, (i + 1) % m + 1, edge or ON)
    for k in (1, 2):
        for i in range(n):
            a, b = i + 1, (i + 1) % m + 1
            c, d = k*m + b, k*m + a
            faces.append((oid(a, b), oid(b, c), oid(c, a)))
            faces.append((oid(a, c), oid(c, d), oid(d, a)))
    out += ['edges', *edges, 'faces', *(f'{i + 1} {a} {b} {c}' for i, (a, b, c) in enumerate(faces))]
    return '\n'.join(out + [''])


cases = []


def add(*a, **k):
    cases.append((a, k))


# FIX-614: a free edge with four films
add('free edge, free ends', film(NARROW), split(1, 2))
for end, key in (('head', 2), ('tail', 1)):
    add(f'FIX-614 fixed {end}', film(NARROW, **{end: 'fixed'}), both(whole(key), single(key), split(3 - key)))
    add(f'FIX-614 fixed {end}, disjoin', film(FOUR, **{end: 'fixed'}, bodies=TWO),
        both(whole(key), single(key), split(3 - key)), setup='pop_disjoin on')
add('FIX-614 both ends fixed', film(NARROW, head='fixed', tail='fixed'), both(whole(1, 2), single(1, 2), counts(2, 8, 6)))
add('FIX-614 five films, fixed head', film((0, 40, 110, 180, 270), head='fixed'), both(whole(2), single(2), split(1)))
add('FIX-614 pinned tail', film(NARROW, tail=PIN, top=WALLS), both(whole(1), single(1), split(2)))
add('FIX-614 pinned head', film(NARROW, head=PINHEAD, top=WALLS), both(whole(2), single(2), split(1)))
add('FIX-614 refined, fixed ends', film(NARROW, head='fixed', tail='fixed'), both(whole(1, 2), single(1, 2)),
    setup='refine edges[1]', pop='pop edges')
# a film on a wire comes off with free vertices, and the wire stays
add('FIX-614 wire', film((0, 40, 180), head='fixed', tail='fixed', edge='fixed'), split(1, 2))
add('FIX-614 wire of two edges', film((0, 40, 180), head='fixed', tail='fixed', edge='fixed'),
    both(split(1), counts(2, 5, 3)), setup='refine edges[1]')
add('FIX-614 wire of two edges, four films', film(NARROW, head='fixed', tail='fixed', edge='fixed'),
    both(split(1, 2), counts(3, 7, 4)), setup='refine edges[1]')
add('FIX-614 wire, fixed outer edges', film((0, 40, 180), head='fixed', tail='fixed', edge='fixed',
    wings={i: 'fixed' for i in range(2, 8)}, apex={i: 'fixed' for i in (1, 2, 3)}), both(single(1, 2), attached(*range(2, 8))))
# FIX-613: disjoin of four films
add('disjoin, no constraint', film(FOUR, bodies=TWO), counts(2, 1, 0), setup='pop_disjoin on')
add('FIX-613 one facet constrained', film(FOUR, bodies=TWO, top=WALLS, facets={1: 'constraint 4'},
    wings={8: 'constraint 4'}), same, setup='pop_disjoin on')
add('FIX-613 both facets constrained', film(FOUR, bodies=TWO, top=WALLS, facets={i: 'constraint 4' for i in (1, 2, 3, 4)},
    wings={8: 'constraint 4'}), counts(2, 1, 0), setup='pop_disjoin on')
# FIX-620, FIX-624: two films on a wall
add('wall, free ends', film(WIDE, head=ON, tail=ON, edge=ON, top=WALLS), both(split(1, 2), counts(2, 1, 0)))
for end, key, pin in (('tail', 1, PIN), ('head', 2, PINHEAD)):
    for angles in (WIDE, WIDE[::-1]):
        ends = {'head': ON, 'tail': ON, end: pin}
        add(f'FIX-620 pinned {end}, first film at {angles[0]}', film(angles, **ends, edge=ON, top=WALLS),
            both(whole(key), single(key), split(3 - key), counts(1, 1, 0)))
        for film_no in (1, 2):
            wing = 2*film_no + (end == 'tail')
            add(f'FIX-624 fixed edge at the {end}, film {film_no}, first film at {angles[0]}',
                film(angles, head=ON, tail=ON, edge=ON, top=WALLS, wings={wing: 'fixed'}),
                both(attached(wing), split(3 - key)))
add('FIX-620 both ends pinned', film(WIDE, head=PINHEAD, tail=PIN, edge=ON, top=WALLS), both(whole(1, 2), single(1, 2)))
add('FIX-624 both ends fixed', film(WIDE, head=ON + ' fixed', tail=ON + ' fixed', edge=ON, top=WALLS), both(whole(1, 2), single(1, 2)))
# FIX-617: the last split has no next edge
add('FIX-617 free ends', film(NARROW), both(split(1, 2), says()), setup='verbose on')
add('FIX-617 one free end', film(NARROW, head='fixed'), both(split(1), says()), setup='verbose on')
add('FIX-617 next edge', film(NARROW, head='fixed', tail='fixed'), both(split(), says('10')), setup='verbose on; refine edges[1]')
# FIX-618: only the facets are on a constraint, and no edge has a list yet. Edge 1 is released, 13 is inside the septum.
ALL4 = {i: 'constraint 4' for i in (1, 2, 3, 4)}
add('FIX-618 constrained facets', film(NARROW, facets=ALL4, top=WALLS), both(split(1, 2), on_four(1, 13)),
    pop='pop edges[1]\n' + CON4)
add('FIX-618 pop twice', film(NARROW, facets=ALL4, top=WALLS), on_four(1, 13), pop='pop edges[1]\npop edges\n' + CON4)
add('FIX-618 five constraints', film(NARROW, facets={i: 'constraints 4 6 7 8 9' for i in ALL4}, wings={8: 'constraint 4'},
    top=WALLS + ''.join(f'constraint {i} nonwall\nformula: z = {i}\n' for i in (6, 7, 8, 9))), split(1, 2))
# FIX-621: two films less than 90 degrees apart come off the wall as a Y
ACUTE = (60, 100)
REGIONS = 'bodies\n1 -1 2\n2 1\n3 -2\n'
for angles, regions in ((ACUTE, REGIONS), (ACUTE[::-1], 'bodies\n1 1 -2\n2 2\n3 -1\n')):
    first = f', first film at {angles[0]}'
    add('FIX-621 free ends' + first, film(angles, head=ON, tail=ON, edge=ON, top=WALLS, bodies=regions),
        both(split(1, 2), counts(2, 4, 2), septa(2, 2, 3)))
    add('FIX-621 fixed head' + first, film(angles, head=ON + ' fixed', tail=ON, edge=ON, top=WALLS, bodies=regions),
        both(split(1), whole(2), single(2), counts(1, 2, 1), septa(1, 2, 3)))
    add('FIX-621 fixed ends' + first, film(angles, head=ON + ' fixed', tail=ON + ' fixed', edge=ON, top=WALLS, bodies=regions),
        both(split(), whole(1, 2), single(1, 2), septa(2, 2, 3)))
add('FIX-621 three films', film((50, 90, 150), head=ON, tail=ON, edge=ON, top=WALLS,
    bodies='bodies\n1 -1 2\n2 1\n3 -2 3\n4 -3\n'), both(split(1, 2), septa(2, 2, 3)))
add('FIX-621 three films, wedge first', film((30, 90, 130), head=ON, tail=ON, edge=ON, top=WALLS,
    bodies='bodies\n1 -1 2\n2 1\n3 -2 3\n4 -3\n'), both(split(1, 2), septa(2, 1, 4)))
add('FIX-621 wire', film(ACUTE, head='fixed', tail='fixed', edge='fixed'), both(split(1, 2), counts(2, 4, 2)))
add('FIX-621 wire, wide', film(WIDE, head='fixed', tail='fixed', edge='fixed'), same)
add('FIX-621 line on two walls', film(ACUTE, head='constraints 1 3', tail='constraints 1 3', edge='constraints 1 3', top=WALLS),
    both(split(1, 2), counts(2, 4, 2)))
for n in (2, 3, 5):
    for e in {1, (n + 1)//2, n}:
        add(f'FIX-621 {n} wall edges, from edge {e}', strip(n, ACUTE), counts(n + 1, 3*n + 1, 2*n), pop=f'pop edges[{e}]')
add('FIX-621 closed line', strip(4, ACUTE, closed=True), counts(4, 12, 8), pop='pop edges[2]')
add('FIX-621 wire of three edges', strip(3, ACUTE, edge='fixed'), counts(4, 10, 6), pop='pop edges[2]')
# FIX-622: the wall split goes along all edges, wherever it starts
for n in (2, 3, 4, 7, 24):
    for e in {1, 2, (n + 1)//2, n - 1, n}:
        for angles in (WIDE, WIDE[::-1]):
            add(f'FIX-622 {n} wall edges, from edge {e}, first film at {angles[0]}', strip(n, angles), counts(n + 1, n, 0),
                pop=f'pop edges[{e}]')
add('FIX-622 fixed ends', strip(5, ends=('fixed', 'fixed')), both(single(1, 6), counts(4, 5, 0)), pop='pop edges[3]')
add('FIX-622 fixed start', strip(5, ends=('fixed', '')), both(single(1), counts(5, 5, 0)), pop='pop edges[4]')
for e in (1, 3):
    add(f'FIX-622 closed line, from edge {e}', strip(4, closed=True), counts(4, 4, 0), pop=f'pop edges[{e}]')
# FIX-610: the wedge does not depend on the axes. Body i is between facets i and i + 1; a wedge that comes off leaves two
# septa between the bodies on its sides.
FRAMES = {'half turn': [[-1, 0, 0], [0, -1, 0], [0, 0, 1]], 'axes exchanged': [[0, 1, 0], [0, 0, 1], [1, 0, 0]],
          'quarter turn': [[0, -1, 0], [1, 0, 0], [0, 0, 1]], 'oblique': rotation((1, 2, 3), 77),
          'oblique 2': rotation((-3, 1, 1), 200)}
SECTORS, PHASES = ('bodies\n' + ''.join(f'{i} {i} -{i % 4 + 1} {phase.format(i)}\n' for i in (1, 2, 3, 4))
                   for phase in ('', 'phase {}'))


def tensions(**more):
    """1 between all phases, but for these"""
    return '4\n' + ''.join(f'{i} {j} {more.get(f"t{i}{j}", 1)}\n' for i in range(5) for j in range(i + 1, 5))


CROSS = (0, 90, 180, 270)
KRAYNIK = 'define facet attribute edge_pop_attribute integer'
for turn_name, frame in FRAMES.items():
    for name, model, want, more in (
            ('narrow wedge', film(NARROW, bodies=SECTORS), septa(2, 2, 4), {}),
            ('two equal wedges', film(FOUR, bodies=SECTORS), septa(2, 2, 4), {}),
            ('right angles', film(CROSS, bodies=SECTORS), split(1, 2), {}),
            ('phases', film(NARROW, bodies=PHASES, top='phasefile "t.phase"'), septa(2, 2, 4), {'table': tensions()}),
            ('phases, right angles', film(CROSS, bodies=PHASES, top='phasefile "t.phase"'), septa(2, 2, 4),
             {'table': tensions(t13=1.2)}),
            ('phases, costly septum', film(NARROW, bodies=PHASES, top='phasefile "t.phase"'), septa(2, 1, 3),
             {'table': tensions(t24=1.8)}),
            ('phases, no septum pays', film(NARROW, bodies=PHASES, top='phasefile "t.phase"'), same,
             {'table': tensions(t24=1.95, t13=1.95), 'error': 1299}),
            ('kraynikpopedge', film(NARROW, bodies=SECTORS, top=KRAYNIK,
             facets={i: f'edge_pop_attribute {i // 3}' for i in (1, 2, 3, 4)}), septa(2, 1, 3), {'setup': 'kraynikpopedge on'}),
            ('disjoin', film(FOUR, bodies=TWO), counts(2, 1, 0), {'setup': 'pop_disjoin on'})):
        add(f'FIX-610 {name}, {turn_name}', model, want, frame=frame, **more)
# FIX-611: one facet that cannot come off, at every place in the ring; the narrow wedge is between two free facets
for kind, more in (('fixed', {}), ('on a wall', {'top': WALLS + 'constraint 6\nformula: x = x\n'})):
    for k in range(5):
        ring = [(0, None), (30, None), (100, None), (180, None), (270, 'fixed' if kind == 'fixed' else 'constraint 6')]
        ring = ring[k:] + ring[:k]
        near = [i + 1 for i, (a, _) in enumerate(ring) if a in (0, 30)]
        add(f'FIX-611 facet {5 - k} {kind}', film([a for a, _ in ring], facets={i + 1: w for i, (_, w) in enumerate(ring) if w},
            **more), both(split(1, 2), pulled(*near)))
add('FIX-611 no two free facets side by side', film(range(0, 360, 45), facets={i: 'fixed' for i in (2, 4, 6, 8)}), same, error=1299)
# FIX-612: the new vertices of a disjoin do not depend on an earlier pop
for name, earlier in (('first pop', ''), ('after a pop', film(NARROW)), ('after another pop', film((90, 130, 200, 300)))):
    add(f'FIX-612 disjoin, {name}', film(FOUR, bodies=TWO), both(counts(2, 1, 0), on_old(1, 2)), setup='pop_disjoin on',
        earlier=earlier)
    add(f'FIX-612 disjoin at one end, {name}', film(FOUR, bodies=TWO, head='fixed'), both(counts(1, 1, 0), on_old(1)),
        setup='pop_disjoin on', earlier=earlier)
try:
    with ThreadPoolExecutor(8) as pool:
        for j in [pool.submit(case, *a, **k) for a, k in cases]:
            j.result()
finally:
    shutil.rmtree(work, ignore_errors=True)
print('%d checks, %d failed' % (len(results), results.count(False)))
sys.exit(not results or False in results)
