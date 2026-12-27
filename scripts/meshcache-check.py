"""Check that the topology cache of src/meshcache.c follows every change of the mesh.

py -3 scripts/meshcache-check.py <evolver CLI> [name filter]

Each case runs mesh commands with EVOLVER_MESHCACHE=check. The engine then compares the whole cache with the live links
after each command and before each energy, force and quantity pass, and reports error 8774 at the first difference.
A step must also change the links in a dump, so that it tests something, and the run must print and dump the same with
EVOLVER_MESHCACHE=off.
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
only = sys.argv[2] if len(sys.argv) > 2 else ''
work = Path(tempfile.mkdtemp(prefix='evmesh'))
SAME = '='   # before a command that leaves the links alone

GRID = '''string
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
PERIODIC = '''torus
string
space_dimension 2
periods
4 0
0 4
vertices
1 1 1
2 3 1
3 3 3
4 1 3
edges
1 1 2 * *
2 2 3 * *
3 3 4 * *
4 4 1 * *
5 2 1 + *
6 4 1 * +
faces
1 1 2 3 4
bodies
1 1
'''
# Two unit cubes side by side with a wall between them.
CUBES = '''vertices
1 0 0 0
2 1 0 0
3 1 1 0
4 0 1 0
5 0 0 1
6 1 0 1
7 1 1 1
8 0 1 1
9 2 0 0
10 2 1 0
11 2 0 1
12 2 1 1
edges
1 1 2
2 2 3
3 3 4
4 4 1
5 5 6
6 6 7
7 7 8
8 8 5
9 1 5
10 2 6
11 3 7
12 4 8
13 2 9
14 9 10
15 10 3
16 6 11
17 11 12
18 12 7
19 9 11
20 10 12
faces
1 1 10 -5 -9
2 2 11 -6 -10
3 3 12 -7 -11
4 4 9 -8 -12
5 5 6 7 8
6 -4 -3 -2 -1
7 13 19 -16 -10
8 14 20 -17 -19
9 15 11 -18 -20
10 16 17 18 -6
11 2 -15 -14 -13
bodies
1 1 2 3 4 5 6 volume 1
2 7 8 9 10 11 -2 volume 1
'''
# Four cells that meet at two triple points.
FOAM = '''string
space_dimension 2
vertices
1 0 0 fixed
2 3 0 fixed
3 3 2 fixed
4 0 2 fixed
5 1 1
6 2 1
edges
1 1 2 fixed
2 2 3 fixed
3 3 4 fixed
4 4 1 fixed
5 1 5
6 4 5
7 5 6
8 6 2
9 6 3
faces
1 1 -8 -7 -5
2 3 6 7 9
3 2 -9 8
4 4 5 -6
bodies
1 1
2 2
3 3
4 4
'''


def film(points, edges, faces, bodies=()):
    return ('vertices\n' + ''.join(f'{i} {p}\n' for i, p in enumerate(points, 1)) +
            'edges\n' + ''.join(f'{i} {a} {b}\n' for i, (a, b) in enumerate(edges, 1)) +
            'faces\n' + ''.join(f'{i} {" ".join(map(str, e))}\n' for i, e in enumerate(faces, 1)) +
            'bodies\n'*bool(bodies) + ''.join(f'{i} {b}\n' for i, b in enumerate(bodies, 1)))


def pair():
    """Two separate tetrahedra that are one body."""
    points = [f'{x + s} {y} {z}' for s in (0, 1.5) for x, y, z in ((0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1))]
    edges = [(a + s, b + s) for s in (0, 4) for a, b in ((1, 2), (2, 3), (3, 1), (1, 4), (2, 4), (3, 4))]
    faces = [[e + (s if e > 0 else -s) for e in f] for s in (0, 6)
             for f in ((-3, -2, -1), (1, 5, -4), (4, -6, 3), (2, 6, -5))]
    return film(points, edges, faces, ['1 2 3 4 5 6 7 8'])


def book():
    """Four sheets that meet along one line, which is not minimal."""
    points, edges, faces = ['0 0 0', '0 0 1'], [(1, 2)], []
    for x, y in ((1, 0), (0, 1), (-1, 0), (0, -1)):
        v, e = len(points) + 1, len(edges) + 1
        points += [f'{x} {y} 0 fixed', f'{x} {y} 1 fixed']
        edges += [(1, v), (v, v + 1), (2, v + 1)]
        faces.append((e, e + 1, -e - 2, -1))
    return film(points, edges, faces)


def cone():
    """The sheets from the edges of a cube to its center, a point that is not minimal."""
    corners = [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    edges = [(9, i) for i in range(1, 9)]
    faces = []
    for i, a in enumerate(corners, 1):
        for j, b in enumerate(corners, 1):
            if i < j and sum(p != q for p, q in zip(a, b)) == 1:
                edges.append((i, j))
                faces.append((i, len(edges), -j))
    return film([f'{x} {y} {z} fixed' for x, y, z in corners] + ['0 0 0'], edges, faces)


# One tetrahedron surface as simplices, with a body on one side, and a sheet without bodies.
TETRA = '''simplex_representation
space_dimension 3
surface_dimension 2
vertices
1 0 0 0
2 1 0 0
3 0 1 0
4 0 0 1
faces
1 1 3 2
2 1 2 4
3 1 4 3
4 2 3 4
'''
BODY = 'bodies\n1 1 2 3 4\n'
KEYS = ''.join(f'define {t} attribute {t}_order_key real\n' for t in ('vertex', 'edge', 'facet', 'body', 'facetedge'))
ORDER = [SAME + ' '.join(f'set {t} {t}_order_key -id;' for t in ('vertex', 'edge', 'facet', 'body')) +
         ' set facetedge facetedge_order_key -id; reorder_storage']
FLIP = ['reverse_orientation edges[1]', 'reverse_orientation edges', 'reverse_orientation facets[1]',
        'reverse_orientation facets']
RELOAD = ['dump "r.fe"', 'load "r.fe"']


def sample(name):
    return (root/'fe'/name).read_text(errors='replace')


BUMP = SAME + 'foreach vertex vv do { vv.x += .15*sin(9*vv.y+5*vv.z); vv.y += .15*sin(8*vv.x+7*vv.z) }'
FREE = SAME + 'unset bodies target'
CASES = {
    'string': (GRID, ['r', 'r', *ORDER, 'reverse_orientation edges[1]', 'reverse_orientation facets[1]', 'l .1', 't .2',
                      'refine edges[1]', 'delete edges[3]', 'set facets[1] frontbody 2', 'dissolve facets[2]',
                      'dissolve bodies[2]', 'new_vertex_id := new_vertex(3,3)', 'dissolve vertices[new_vertex_id]',
                      'dissolve edges[1]', 'reload']),
    'string-pop': (sample('popstr.fe'), ['o', 'r', 'reverse_orientation edges', 'refine edges', 'dissolve edges[1]']),
    'string-t1': (FOAM, ['t1_edgeswap edges[7]', 'r', 'reload']),
    'string-quadratic': (GRID, ['r', 'quadratic', *ORDER, 'r', 'reverse_orientation edges', 'delete edges[1]',
                                'refine edges[2]', 'linear', 'r', 'reload']),
    'string-lagrange': (GRID, ['r', 'lagrange 3', 'r', *ORDER, 'reverse_orientation edges', 'lagrange 2', 'quadratic',
                               'lagrange 2', 'linear', 'lagrange 1', 'linear', 'reload']),
    'string-torus': (PERIODIC, ['r', 'y 1', *ORDER, 'y 2', 'reverse_orientation edges', 'reverse_orientation facets',
                                'reload', 'detorus']),
    'linear': (sample('cube.fe'), ['r', 'r', *ORDER, BUMP, 'u', *FLIP, 'l .3', 't .1', 'w .01', 'K .8', 'reload', BUMP,
                                   'n .5', 'refine edges[1]', 'refine facets[1]', 'delete edges[5]', 'delete facets[7]',
                                   'edgeswap edges[9]', 'dissolve facets[1]', 'dissolve facets[2]', 'dissolve bodies[1]',
                                   'renumber_all']),
    'linear-bodies': (CUBES, ['r', *ORDER, 'set facets[2] frontbody 2', 'set facets[2] backbody 1',
                              'new_body_id := new_body', 'set facets[5] frontbody new_body_id',
                              'dissolve bodies[new_body_id]', 'reload', 'dissolve facets[1]']),
    'linear-rebody': (pair(), ['r', 'rebody', *ORDER, 'vertex_merge(2,5)', 'reload']),
    'linear-merge': (pair(), ['edge_merge(5,10)', 'reload']),
    'linear-merge-facets': (pair(), ['facet_merge(4,-7)', 'reload']),
    'linear-pop-edges': (book(), ['r', 'O', *FLIP, 'reload']),
    'linear-pop-vertex': (cone(), ['o', 'r', 'reload']),
    'quadratic': (sample('cube.fe'), ['r', 'quadratic', *ORDER, 'r', BUMP, 'u', *FLIP, 'l .4', 't .1', 'refine edges[1]',
                                      'delete edge ee where ee.id == min(edge,id)',
                                      'delete facet ff where ff.id == min(facet,id)',
                                      'dissolve facet ff where ff.id == min(facet,id)', 'reload', 'linear', 'quadratic']),
    'quadratic-pop': (book(), ['r', 'quadratic', 'O', 'reload']),
    'lagrange': (sample('cube.fe'), ['r', 'lagrange 3', *ORDER, *FLIP, 'r', 'dissolve facets[1]', 'reload', 'lagrange 2',
                                     'quadratic', 'lagrange 2', 'linear', 'lagrange 1', 'linear', 'r']),
    'simplex-body': (TETRA + BODY, ['r', *ORDER, 'reverse_orientation facets[1]', 'reverse_orientation facets', 'l .3',
                                    't .2', 'reload', 'dissolve facets[1]', 'simplex_to_fe', 'r']),
    'simplex-free': (TETRA, ['r', *ORDER, 'reverse_orientation facets[1]', 'l .3', 'reverse_orientation facets',
                             'dissolve facets[1]', 'l .2', 't .15', 'reload', 'lagrange 2',
                             'reverse_orientation facets']),
    'simplex-3d': (sample('simplex3.fe'), ['r', 'u', *ORDER, 'reverse_orientation facets', 'l .5', 't .3', 'reload']),
    'torus': (sample('twointor.fe'), ['r', *ORDER, 'y 1', *FLIP, 'l .15', 't .15', 'reload', 'delete edges[5]']),
    'torus-wraps': (sample('twointor.fe'), ['r', SAME + 'wrap_vertex(1,1)', SAME + 'wrap_vertex(9,2)', FREE,
                                        SAME + 'set edges[3] wrap 1', 'reload']),
    'torus-open': (sample('twointor.fe'), ['r', FREE, BUMP, 'u', 'n .5', 'dissolve facets[3]', 'detorus']),
    'torus-quadratic': (sample('twointor.fe'), ['quadratic', 'r', 'y 2', *ORDER, *FLIP, 'reload']),
    'torus-lagrange': (sample('twointor.fe'), ['lagrange 3', FREE, *ORDER, *FLIP, 'y 3', 'reload']),
}


def links(path):
    """The element lists of a dump, without coordinates and other values."""
    text = re.sub(r'\\\n', ' ', path.read_text(errors='replace'))
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', text)
    out = []
    for section in ('edges', 'faces', 'bodies'):
        found = re.search(r'^' + section + r'\b[^\n]*\n(.*?)(?=^(?:edges|faces|bodies|read)\b|\Z)', text, re.S | re.M)
        out.append([re.match(r'\s*[-\d\s]*(?![\d.])(?:vertices[\d\s]*)?', line).group(0).split()
                    for line in (found.group(1) if found else '').splitlines()])
    model = re.search(r'^\s*(LAGRANGE_ORDER\s+\d+|QUADRATIC|SIMPLEX_REPRESENTATION)', text, re.M | re.I)
    return out, model and model.group(1).split(), len(re.findall(r'^\s*\d+', text, re.M))


def run(name, mode):
    model, steps = CASES[name]
    folder = work/f'{name}-{mode}'
    folder.mkdir()
    (folder/'m.fe').write_text(KEYS + model)
    lines = ['quietload on', *['convert_to_quantities']*('lagrange' in name), 'dump "0.dmp"']
    for i, step in enumerate(steps, 1):
        step = step.removeprefix(SAME)
        lines.append(f'printf "@step {i}\\n"')
        if step == 'reload':
            lines += ['dump "r.fe"', 'load "r.fe"']
        else:
            lines.append(step)
        lines += ['recalc', 'printf "@at %.15g %d %d %d\\n",total_energy,vertex_count,edge_count,facet_count',
                  f'dump "{i}.dmp"', 'g 1']
    env = dict(os.environ, EVOLVER_MESHCACHE=mode, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
    (folder/'in.txt').write_text('\n'.join(lines + ['printf "@end\\n"', 'q', 'q', '']))
    with open(folder/'in.txt') as commands, open(folder/'out.txt', 'w') as out:
        try:
            code = subprocess.run([exe, '-p1', 'm.fe'], stdin=commands, stdout=out, stderr=subprocess.STDOUT, cwd=folder,
                                  env=env, timeout=30).returncode
        except subprocess.TimeoutExpired:
            code = 'timeout'
    # The cache itself takes memory.
    text = re.sub(r'(Total data|Element) memory:.*', '', (folder/'out.txt').read_text(errors='replace'))
    return folder, code, text


def case(name):
    steps = CASES[name][1]
    (folder, code, out), (plain, _, old) = run(name, 'check'), run(name, 'off')
    bad = []
    parts = re.split(r'@step (\d+)\n', out)
    said = {int(parts[i]): parts[i + 1] for i in range(1, len(parts), 2)}
    if code or '@end' not in out:
        bad.append(f'exit {code} at {steps[max(said, default=1) - 1]!r}')
    if out != old:
        bad.append('prints differently with the cache off')
    if 'ERROR' in parts[0]:
        bad.append('start: ' + re.search(r'.*ERROR.*(?:\n.*)?', parts[0]).group(0))
    for i, step in enumerate(steps, 1):
        text = said.get(i, '')
        wrong = re.findall(r'(?:.*ERROR.*|.*nternal error.*|.*Mesh cache.*)', text)
        a, b, c = folder/f'{i-1}.dmp', folder/f'{i}.dmp', plain/f'{i}.dmp'
        if wrong:
            bad.append(f'{step}: {wrong[:2]}')
        elif not (a.exists() and b.exists() and c.exists()):
            bad.append(f'{step}: no dump')
        elif b.read_bytes() != c.read_bytes():
            bad.append(f'{step}: dumps differently with the cache off')
        elif step != 'reload' and not step.startswith(SAME) and links(a) == links(b):
            bad.append(f'{step}: changed nothing')
    return len(steps), bad


names = [n for n in CASES if only in n]
steps = 0
failed = []
with ThreadPoolExecutor(8) as pool:
    for name, (count, bad) in zip(names, pool.map(case, names)):
        steps += count
        if bad:
            failed.append(name)
            print(f'FAIL {name}')
            for b in bad:
                print('    ' + b)
print(f'{len(names) - len(failed)} of {len(names)} cases pass, {steps} steps')
if failed:
    print(f'Output is in {work}')
else:
    shutil.rmtree(work, ignore_errors=True)
sys.exit(1 if failed else 0)
