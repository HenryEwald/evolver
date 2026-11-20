"""RV-10. Relax a saved map-4 plug and measure pressure on the same mesh.

Run with a local Evolver CLI and the campaign dumps available under runs/.
The last two samples displace the menisci apart/together by 2e-4, without
relaxing them, to measure dE/dV along the prism translation independently.
"""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess

from scipy.special import ellipe

PROJECT = Path(__file__).resolve().parents[1]
FIELDS = ('energy', 'volume', 'pressure', 'target', 'min_abs_z', 'straddling_facets',
          'guard_hits', 'wall_facets')
MEASURE = r'''procedure sample_probe() {
  printf "P_SAMPLE %.17g %.17g %.17g %.17g %.17g %d %d %d\n", total_energy,
    body[1].volume, body[1].pressure, body[1].target, min(vertex,abs(z)),
    count(facet ff where min(ff.vertex,z) <= 0 and max(ff.vertex,z) >= 0,1),
    count(vertex where hit_constraint 2,1), count(facet ff where sum(ff.vertex,on_constraint 1)==3,1);
}'''


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def probe(cli, ar, theta, volume):
    table = PROJECT/'data/results/ellipse-map-4/points.csv'
    with table.open(encoding='utf-8') as stream:
        rows = csv.DictReader(stream)
        point, = [row for row in rows if row['class [1]'] == 'Plug'
                  and float(row['geometry [1]']) == ar and float(row['theta [deg]']) == theta
                  and float(row['v [volume]']) == volume]
    source = Path(point['dump [1]'])
    dump = PROJECT/'runs'/source.parent.name/source.name
    commands = [MEASURE, 'g 1', 'sample_probe()', 'conj_grad on']
    for steps in (100, 300, 600):
        commands.extend((f'g {steps}', 'sample_probe()'))
    commands.extend(('conj_grad off', 'g 1', 'sample_probe()', 'autorecalc off',
                     'foreach vertex vv do set vv.z vv.z + (vv.z>0 ? 0.0001 : -0.0001)',
                     'recalc', 'sample_probe()',
                     'foreach vertex vv do set vv.z vv.z - (vv.z>0 ? 0.0002 : -0.0002)',
                     'recalc', 'sample_probe()', 'q', 'q'))
    proc = subprocess.run([str(cli.resolve()), '-p1', '-x', str(dump)], input='\n'.join(commands)+'\n',
                          capture_output=True, text=True, check=True, timeout=1800)
    log = proc.stdout + proc.stderr
    if re.search(r'(?:ERROR|WARNING)\s+\d+', log, re.I):
        raise RuntimeError('\n'.join(s for s in log.splitlines() if re.search(r'(?:ERROR|WARNING)\s+\d+', s, re.I)))
    samples = [dict(zip(FIELDS, map(float, match.split()), strict=True))
               for match in re.findall(r'P_SAMPLE ([-+\d.][^\r\n]*)', log)]
    if len(samples) != 7:
        raise RuntimeError(f'Expected seven samples; got {len(samples)}.\n{log[-2000:]}')
    if any(s['straddling_facets'] or s['min_abs_z'] <= 0.0002 for s in samples):
        raise ValueError('The midplane does not separate these menisci.')
    upper, lower = samples[-2:]
    lref = math.pi/(2*ellipe(1-1/ar**2)*math.sqrt(ar))
    return dict(aspect_ratio=ar, theta_deg=theta, v_star=volume, l_ref=lref,
                map_run=point['run_id [1]'], dump=dump.relative_to(PROJECT).as_posix(),
                dump_sha256=digest(dump), map_pressure_star=float(point['pressure [Pa]'])*lref,
                prism_pressure_star=-2*math.cos(math.radians(theta))/lref,
                translation_pressure_star=lref*(upper['energy']-lower['energy'])/(upper['volume']-lower['volume']),
                samples=dict(zip(('g1', 'cg100', 'cg400', 'cg1000', 'gradient_readout', 'apart', 'together'), samples)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('ar', type=float)
    parser.add_argument('theta', type=float)
    parser.add_argument('volume', type=float)
    args = parser.parse_args()
    record = probe(args.cli, args.ar, args.theta, args.volume)
    record['cli_sha256'] = digest(args.cli)
    print(json.dumps(record, indent=2))
