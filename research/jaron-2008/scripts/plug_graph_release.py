"""Release the RV-12 graph seed in the AR 3 campaign model.

Use the original free vertices, constraints, wall integrals and contact-fold
diagnostic. Only the initial vertex heights and solve schedule change.
Reads the original run artifacts locally; all engine output goes to scratch.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess
import tempfile

import numpy as np
from scipy.interpolate import LinearNDInterpolator
from scipy.special import ellipe

from plug_graph_check import PROJECT, graph


def plug_seed(theta, fixed_rim, volume, original, plane_groups=None):
    ar = 3.
    prefix, rest = original.split('\nvertices\n', 1)
    vertices, suffix = rest.split('// <<< design vertices', 1)
    line, xy, h = graph(ar, theta, 32)
    if not math.isfinite(volume) or volume <= line['v_touch']:
        raise ValueError('The two graph menisci need positive clearance')
    interpolate = LinearNDInterpolator(xy, h)
    lref = math.pi/(2*ellipe(1-1/ar**2)*math.sqrt(ar))
    records = vertices.strip().splitlines()
    coords = np.array([list(map(float, row.split()[1:4])) for row in records])/lref
    heights = interpolate(coords[:, :2])
    # The original wall and the graph polygon sample the same ellipse at
    # different angles. Interpolate the rim periodically for outside points.
    outside = ~np.isfinite(heights)
    phi = np.arctan2(coords[outside, 1]*math.sqrt(ar), coords[outside, 0]/math.sqrt(ar))
    rim = 6*line['rings']
    heights[outside] = np.interp(phi, np.arange(rim)*math.tau/rim, h[-rim:], period=math.tau)
    planes = {}
    for row in records:
        fields = row.split(maxsplit=4)
        if fixed_rim and fields[4].startswith('constraint 1 '):
            x, y = fields[1:3]
            planes.setdefault((x, y), len(planes))
    formulas = [f'({x})*y-({y})*x' for x, y in planes]
    if plane_groups and planes:
        # Opposite stations share one radial line. Partition the remaining
        # lines around the ellipse so the factors in each constraint have
        # well-separated simple roots. This keeps the numerical state within
        # the bridge's constraint-detail frame budget.
        a, b = lref*math.sqrt(ar), lref/math.sqrt(ar)
        angles = {point: round(math.atan2(float(point[1])/b, float(point[0])/a) % math.pi, 13)
                  for point in planes}
        unique = sorted(set(angles.values()))
        group_by_angle = {phi: index % plane_groups for index, phi in enumerate(unique)}
        groups = [[] for _ in range(min(plane_groups, len(unique)))]
        for phi in unique:
            cx, cy = 2*math.cos(phi)/b, -2*math.sin(phi)/a
            groups[group_by_angle[phi]].append(f'(({cx:.17g})*y+({cy:.17g})*x)')
        formulas = ['*'.join(factors) for factors in groups]
        planes = {point: group_by_angle[phi] for point, phi in angles.items()}
    for i, row in enumerate(records):
        fields = row.split(maxsplit=4)
        fields[3] = format(np.sign(coords[i, 2])*lref*(volume/(2*math.pi)+heights[i]), '.17g')
        if fixed_rim and fields[4].startswith('constraint 1 '):
            # Preserve the original ellipse constraint. A radial plane fixes
            # only the azimuth of this mesh station; its height remains free.
            x, y = fields[1:3]
            index = 3+planes[x, y]
            fields[4] = fields[4].replace('constraint 1 ', f'constraints 1 {index} ', 1)
        records[i] = ' '.join(fields)
    for index, formula in enumerate(formulas, 3):
        prefix += f'\nconstraint {index} formula: {formula}=0\n'
    model = prefix+'\nvertices\n'+'\n'.join(records)+'\n// <<< design vertices'+suffix
    return model, line, lref


def release(cli, theta, fixed_rim, volume=8.):
    ar = 3.
    run = PROJECT/'runs/20261115-083609-1'
    original = (run/'model.fe').read_text(encoding='utf-8')
    model, line, lref = plug_seed(theta, fixed_rim, volume, original)
    # Copy only the original fold diagnostic, redirecting its output locally.
    source = (run/'run.cmd').read_text(encoding='utf-8')
    fold = source[source.index('{ local foldtotal'):source.index('} >>', source.index('{ local foldtotal'))+1]
    target = volume*lref**3
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        (work/'seed.fe').write_text(model, encoding='utf-8')
        commands = [f'cc_theta := {theta}', f'body[1].target := {target:.17g}',
                    'set pin_Water_axis target pin_Water_axis.value',
                    'g 1', 'conj_grad on', 'g 400', 'conj_grad off', 'g 1',
                    'printf "R_SAMPLE %.17g %.17g %.17g\\n",total_energy,body[1].volume,body[1].pressure',
                    'foreach edge ee where on_constraint 1 do printf "R_EDGE %.17g %.17g %.17g %.17g\\n",'
                    'ee.vertex[1].x,ee.vertex[1].y,ee.vertex[2].x,ee.vertex[2].y',
                    'fluid_report() >>> "report.txt"', fold+' >> "report.txt"', 'q', 'q']
        proc = subprocess.run([str(cli.resolve()), '-p1', '-x', 'seed.fe'], cwd=work,
                              input='\n'.join(commands)+'\n', capture_output=True, text=True, timeout=900)
        log = proc.stdout + proc.stderr
        diagnostics = re.findall(r'[^\n]*(?:ERROR|WARNING)\s+\d+[^\n]*', log, re.I)
        if diagnostics or proc.returncode:
            raise RuntimeError('\n'.join(diagnostics) + '\n' + log[-2500:])
        match = re.search(r'R_SAMPLE ([-+\d.eE]+) ([-+\d.eE]+) ([-+\d.eE]+)', log)
        if not match:
            raise RuntimeError(log[-2000:])
        energy, actual, pressure = map(float, match.groups())
        report = (work/'report.txt').read_text()
    fold_length, wall_facets = re.search(r'fold wall 1 body 1 length (\S+) facets (\d+)', report).groups()
    mean, low, high, length = map(float, re.search(
        r'wall 1 body 1 mean (\S+) min (\S+) max (\S+) length (\S+)', report).groups())
    edges = np.array([list(map(float, s.split())) for s in re.findall(r'R_EDGE ([-+\d.][^\r\n]*)', log)])
    x1, y1, x2, y2 = edges.T
    span = abs(np.arctan2(ar*(x1*y2-x2*y1), x1*x2+ar**2*y1*y2))
    return dict(source_run=run.name, model_sha256=hashlib.sha256((run/'model.fe').read_bytes()).hexdigest(),
                cli_sha256=hashlib.sha256(cli.read_bytes()).hexdigest(), theta_deg=theta, v_star=volume,
                fixed_rim_azimuth=fixed_rim, largest_rim_interval_deg=float(np.degrees(span.max())),
                graph_energy_star=line['energy_intercept']+volume*line['pressure_star'],
                cli_energy_star=energy/lref**2, cli_pressure_star=pressure*lref,
                volume_error_star=(actual-target)/lref**3, angle_deg=dict(mean=mean, min=low, max=high),
                guard_hits=int(re.search(r'guard 1 count (\d+)', report)[1]),
                fold_length_fraction=float(fold_length)/length, wall_facets=int(wall_facets))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('theta', type=float, choices=(20, 40, 60, 80))
    parser.add_argument('--fixed-rim', action='store_true')
    parser.add_argument('--volume', type=float, default=8., help='dimensionless V*')
    args = parser.parse_args()
    print(json.dumps(release(args.cli, args.theta, args.fixed_rim, args.volume), indent=2))
