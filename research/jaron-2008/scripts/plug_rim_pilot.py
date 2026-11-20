"""Test the fixed-azimuth plug seed on the archived production wall integrals."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess

import numpy as np

from plug_graph_release import PROJECT, plug_seed


SOURCE = PROJECT / 'runs/20261115-083609-1'
AXES = np.array([1.4103783405127812, 0.47012611350447636])
SAMPLE = (
    r'{ printf "\npilot_sample %.17g %.17g %.17g %.17g %d %d\n",'
    'total_energy,body[1].volume,body[1].pressure,scale,vertex_count,facet_count;'
    r'foreach vertex vv do printf "pilot_vertex %d %.17g %.17g %.17g %d\n",'
    'vv.id,vv.x,vv.y,vv.z,vv.hit_constraint 2;'
    r'foreach edge ee where on_constraint 1 do printf "pilot_edge %d %d\n",'
    'ee.vertex[1].id,ee.vertex[2].id; }'
)


def refine_source(model):
    """Subdivide before adding radial planes, projecting rim midpoints to the ellipse."""
    def section(name):
        pattern = rf'(?<=\n{name}\n).*?(?=\n// <<< design {name})'
        return pattern, re.search(pattern, model, re.S).group().strip().splitlines()

    vp, vertices = section('vertices')
    ep, edges = section('edges')
    fp, faces = section('faces')
    xy = [None] + [np.array(row.split()[1:4], dtype=float) for row in vertices]
    old_edges, new_edges, edge_ids = {}, [], {}
    new_faces = []

    def edge(a, b, attributes):
        key = (min(a, b), max(a, b))
        if key not in edge_ids:
            edge_ids[key] = len(new_edges) + 1 if a < b else -(len(new_edges) + 1)
            new_edges.append(f'{len(new_edges)+1} {a} {b} {attributes}')
        return edge_ids[key] if a < b else -edge_ids[key]

    for row in edges:
        ordinal, a, b, attributes = row.split(maxsplit=3)
        a, b = int(a), int(b)
        attributes = attributes.split('//', 1)[0].strip()
        midpoint = (xy[a] + xy[b]) / 2
        on_rim = attributes.startswith('constraint 1 ')
        if on_rim:
            midpoint[:2] /= np.linalg.norm(midpoint[:2] / AXES)
        middle = len(xy)
        xy.append(midpoint)
        coords = ' '.join(format(value, '.17g') for value in midpoint)
        vertices.append(f'{middle} {coords} constraint {1 if on_rim else 2} // pilot midpoint')
        old_edges[int(ordinal)] = a, b, middle
        edge(a, middle, attributes)
        edge(middle, b, attributes)

    for row in faces:
        _, *fields, attributes = row.split(maxsplit=4)
        side = [int(value) for value in fields]
        oriented = [old_edges[abs(e)] for e in side]
        a, b, c = [ends[0 if e > 0 else 1] for e, ends in zip(side, oriented)]
        ab, bc, ca = [ends[2] for ends in oriented]
        for i, j, k in ((a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)):
            triangle = [edge(i, j, 'constraint 2'), edge(j, k, 'constraint 2'), edge(k, i, 'constraint 2')]
            new_faces.append(f'{len(new_faces)+1} ' + ' '.join(map(str, triangle)) + ' ' + attributes)
    for pattern, rows in ((vp, vertices), (ep, new_edges), (fp, new_faces)):
        model = re.sub(pattern, lambda _: '\n'.join(rows) + '\n', model, count=1, flags=re.S)
    body_faces = ' '.join(map(str, range(1, len(new_faces)+1)))
    return re.sub(r'(\nbodies\n1 )[^\n]+?(?= volume )', lambda m: m[1]+body_faces, model, count=1)


def geometry(sample, vertices, edges, lref, upper):
    energy, volume, pressure, scale, count, facets = map(float, sample.split())
    coords = {int(row[0]): np.array(row[1:4], dtype=float) for row in vertices}
    if len(coords) != count:
        raise ValueError('Incomplete vertex sample')
    connections = {}
    for a, b in edges:
        connections.setdefault(a, []).append(b)
        connections.setdefault(b, []).append(a)
    loops = []
    pending = set(connections)
    while pending:
        first = min(pending)
        cycle = [first]
        previous = None
        vertex = first
        while True:
            neighbors = connections[vertex]
            if len(neighbors) != 2:
                raise ValueError('Contact edge incidence does not form a loop')
            following = neighbors[0] if neighbors[0] != previous else neighbors[1]
            if following == first:
                break
            if following in cycle:
                raise ValueError('Contact loop repeats a vertex')
            cycle.append(following)
            previous, vertex = vertex, following
        pending.difference_update(cycle)
        rim = np.array([coords[v] for v in cycle])
        phi = np.arctan2(rim[:, 1]/AXES[1], rim[:, 0]/AXES[0])
        increments = (np.roll(phi, -1) - phi + math.pi) % math.tau - math.pi
        loops.append(dict(vertices=len(cycle), largest_interval_deg=float(np.degrees(abs(increments).max())),
                          winding=float(increments.sum()/math.tau),
                          reversed_edges=int(np.sum(increments * increments.sum() <= 0)),
                          wall_residual=float(abs(np.linalg.norm(rim[:, :2]/AXES, axis=1)-1).max())))
    positive_sheet = [point[2]/lref for i, point in coords.items() if i in upper]
    negative_sheet = [point[2]/lref for i, point in coords.items() if i not in upper]
    return dict(energy_star=energy/lref**2, volume_star=volume/lref**3, pressure_star=pressure*lref,
                scale=scale, vertices=int(count), facets=int(facets),
                guard_hits=sum(int(row[4]) for row in vertices),
                axial_extents_star=[float(min(negative_sheet)), float(max(positive_sheet))],
                axial_gap_endpoints_star=[float(max(negative_sheet)), float(min(positive_sheet))],
                axial_clearance_star=float(min(positive_sheet)-max(negative_sheet)),
                loops=loops)


def execute(cli, folder, name):
    raw = (folder/'run.cmd').read_text(encoding='utf-8')
    proc = subprocess.run([str(cli), '-p1', '-x', 'model.fe'], cwd=folder,
                          input=raw, capture_output=True, text=True, timeout=1800)
    log = proc.stdout + proc.stderr
    (folder/f'{name}.txt').write_text(log, encoding='utf-8')
    if proc.returncode or re.search(r'(?:ERROR|WARNING)\s+\d+', log, re.I):
        raise RuntimeError(f'Engine diagnostic in {folder/name}.txt')
    return log


def pilot(cli, folder, theta, volume, fine, previous=None):
    folder.mkdir(parents=True, exist_ok=False)
    original = (SOURCE/'model.fe').read_text(encoding='utf-8')
    source = refine_source(original) if fine else original
    vertices = source.split('\nvertices\n', 1)[1].split('// <<< design vertices', 1)[0]
    upper = {int(row.split()[0]) for row in vertices.strip().splitlines() if float(row.split()[3]) > 0}
    shift = []
    if previous is None:
        model, graph, lref = plug_seed(theta, True, volume, source)
    else:
        prior = json.loads((previous/'result.json').read_text(encoding='utf-8'))
        if prior['theta_deg'] != theta or prior['fine'] != fine:
            raise ValueError('Warm start angle and mesh must match')
        graph = {'pressure_star': prior['graph_pressure_star'], 'v_touch': prior['graph_touch_v_star']}
        lref = AXES[0]/math.sqrt(3)
        model = (previous/'solution.dmp').read_text(encoding='utf-8')
        displacement = (volume-prior['v_star'])*lref/(2*math.pi)
        # The two sheets retain their IDs throughout the fixed-mesh solve.
        # Starting from a separated predecessor lets us identify each by sign.
        if prior['stages']['reported']['axial_clearance_star'] <= 0:
            raise ValueError('Warm source must have positive axial clearance')
        shift = ['autorecalc off',
                 f'foreach vertex vv do set vv.z vv.z + (vv.z > 0 ? 1 : -1)*({displacement:.17g})',
                 'autorecalc on', 'recalc']
    (folder/'model.fe').write_text(model, encoding='utf-8')
    raw = (SOURCE/'run.cmd').read_text(encoding='utf-8')
    fold = raw[raw.index('{ local foldtotal'):raw.index('} >>', raw.index('{ local foldtotal'))+1]
    stability = re.search(r'^\{ gap_constant := 0; .*? \} >>>', raw, re.M)[0].removesuffix(' >>>')
    target = volume*lref**3
    conversion = ['convert_to_quantities'] if previous is None else []
    steps = 400 if previous is None else 60
    commands = [*shift, f'cc_theta := {theta}', f'volume_Water := {target:.17g}', 'body[1].target := volume_Water',
                'set pin_Water_axis target pin_Water_axis.value', SAMPLE,
                'g 1', 'conj_grad on', f'g {steps}', 'conj_grad off', 'g 5', SAMPLE,
                *conversion, stability, SAMPLE,
                'fluid_report() >>> "report.txt"', fold+' >> "report.txt"', 'dump "solution.dmp"', 'q', 'q']
    (folder/'run.cmd').write_text('\n'.join(commands)+'\n', encoding='utf-8')
    logs = [execute(cli, folder, name) for name in ('solve', 'replay')]
    samples = []
    for log in logs:
        blocks = re.split(r'\npilot_sample ', '\n'+log)[1:]
        if len(blocks) != 3:
            raise ValueError('Incomplete engine samples')
        samples.append([geometry(block.splitlines()[0],
                                 [v.split() for v in re.findall(r'^pilot_vertex (.*)$', block, re.M)],
                                 [tuple(map(int, e.split())) for e in re.findall(r'^pilot_edge (.*)$', block, re.M)],
                                 lref, upper) for block in blocks])
    # A plug is two separated sheets. Use the smallest absolute z on each
    # original sheet, with vertex identities preserved by a fixed topology.
    final = samples[0][-1]
    replay_error = abs(samples[1][-1]['energy_star']/final['energy_star'] - 1)
    final['volume_error_star'] = final['volume_star'] - volume
    report = (folder/'report.txt').read_text()
    angle = re.search(r'wall 1 body 1 mean (\S+) min (\S+) max (\S+) length (\S+)', report)
    folded = re.search(r'fold wall 1 body 1 length (\S+) facets (\d+)', report)
    inertia = re.search(r'Eigencounts:\s*(\d+)\s*<,\s*(\d+)\s*==,\s*(\d+)\s*>', logs[0])
    ritz = re.findall(r'^fluid_ritz \d+ (\S+)', logs[0], re.M)
    if not (angle and folded and inertia and len(ritz) == 6):
        raise ValueError('Incomplete contact or stability report')
    return dict(theta_deg=theta, v_star=volume, fine=fine, source_run=SOURCE.name, reporting_gap_constant=1,
                warm_start=previous.name if previous else None,
                hashes={p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                        for p in (SOURCE/'model.fe', cli)} |
                       {f'pilot_{name}': hashlib.sha256((folder/name).read_bytes()).hexdigest()
                        for name in ('model.fe', 'run.cmd', 'solution.dmp')},
                graph_pressure_star=graph['pressure_star'], graph_touch_v_star=graph['v_touch'],
                stages=dict(zip(('seeded', 'relaxed', 'reported'), samples[0], strict=True)),
                replay_relative_energy_error=replay_error, angle_deg=dict(zip(('mean', 'min', 'max'), map(float, angle.groups()[:3]))),
                fold_length_fraction=float(folded[1])/float(angle[4]), wall_facets=int(folded[2]),
                gap_off_inertia=list(map(int, inertia.groups())), gap_off_ritz=list(map(float, ritz)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('folder', type=Path)
    parser.add_argument('theta', type=float)
    parser.add_argument('volume', type=float)
    parser.add_argument('--fine', action='store_true')
    parser.add_argument('--warm-start', type=Path)
    args = parser.parse_args()
    result = pilot(args.cli.resolve(), args.folder.resolve(), args.theta, args.volume, args.fine,
                   args.warm_start.resolve() if args.warm_start else None)
    output = json.dumps(result, indent=2) + '\n'
    (args.folder/'result.json').write_text(output, encoding='utf-8')
    print(output)
