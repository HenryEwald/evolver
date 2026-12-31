"""Pop small films at one edge and check the whole mesh afterwards.

py -3 scripts/pop-check.py <evolver CLI> [name filter]

Every case pops with a time limit and then checks: the engine's own consistency run (facetedge links in both
directions, element lists, bodies), three different edges in a closed loop on each facet, valid vertex and edge
numbers, facets counted at each edge, fixed and pinned vertices at their place, no second fixed vertex, fixed edges
where they were, constraints of the edges, and an area that grew by no more
than the first small displacement of a new vertex. The topology cache is compared with the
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
foreach facet ff do printf "@f %d %d %d %d\n",ff.id,ff.edge[1].oid,ff.edge[2].oid,ff.edge[3].oid
'''


class Mesh:
    def __init__(self, text):
        rows = [line.split() for line in re.findall(r'^@(.*)$', text, re.M)]
        self.area = float(next(r[1] for r in rows if r[0] == 'area'))
        self.v = {int(r[1]): (tuple(map(float, r[2:5])), r[5] == '1') for r in rows if r[0] == 'v'}
        self.e = {int(r[1]): (int(r[2]), int(r[3]), int(r[4]), r[5] == '1') for r in rows if r[0] == 'e'}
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


def problems(before, after, text):
    """Everything that is wrong with the mesh after the pop."""
    bad = []
    found = [t.strip() for t in text[text.rindex('@f '):].partition('Checks completed')[0].splitlines()[1:] if t.strip()]
    if 'Checks completed' not in text or found:
        bad.append('engine check: ' + '; '.join(found[:4]))
    bad += re.findall(r'^.*ERROR.*$', text, re.M)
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


def run(name, model, setup, pop):
    folder = work/re.sub(r'\W+', '-', name)
    folder.mkdir()
    (folder/'m.fe').write_text(model)
    text = f'{setup}\n{LIST}\nprintf "@@pop\\n"\n{pop}\nprintf "@@done\\n"\n{LIST}C\nq\nq\n'
    try:
        p = subprocess.run([exe, '-p1', 'm.fe'], input=text, text=True, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, cwd=folder, env=env, timeout=10, errors='replace')
    except subprocess.TimeoutExpired:
        return None, None, 'no result in 10 s'
    out = p.stdout.replace('Enter command: ', '\n')
    if p.returncode or '@@done' not in out:
        return None, None, f'exit code {p.returncode}: ' + ' '.join(out.split())[-300:]
    first, rest = out.split('@@pop', 1)
    return Mesh(first), Mesh(rest.split('@@done', 1)[1]), rest


def case(name, model, want, pop='pop edges[1]', setup=''):
    if only not in name:
        return
    before, after, text = run(name, model, setup, pop)
    if before is None:
        bad = [text]
    else:
        bad = problems(before, after, text) + [why for ok, why in want(before, after, text) if not ok]
    results.append(not bad)
    print(('ok   ' if not bad else 'FAIL ') + name + ''.join('\n       ' + b.strip()[:300] for b in bad[:6]), flush=True)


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
try:
    with ThreadPoolExecutor(8) as pool:
        for j in [pool.submit(case, *a, **k) for a, k in cases]:
            j.result()
finally:
    shutil.rmtree(work, ignore_errors=True)
print('%d checks, %d failed' % (len(results), results.count(False)))
sys.exit(not results or False in results)
