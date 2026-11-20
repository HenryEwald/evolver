"""Q-3. Stretch the last accepted AR 1.5, 10-degree end drop axially.

Positive axial scaling preserves incidence and wall contact in this prism.
Compare the trial and relaxed energies with the frozen map at equal V*.
Read the inertia with the campaign's gap-off probe. These CLI diagnostics
do not run the production continuation or the full geometry classifier.
"""
import argparse
import csv
import json
from pathlib import Path
import re
import subprocess

import numpy as np

from plug_pressure_probe import PROJECT, digest


def branch(map_file, family):
    with (PROJECT/'data/results/ellipse-map-4'/map_file).open(encoding='utf-8') as stream:
        rows = csv.DictReader(stream)
        return sorted((float(r['v [volume]']), float(r['energy [energy]']), r['run_id [1]'])
                      for r in rows if r['geometry [1]'] == '1.5' and r['theta [deg]'] == '10'
                      and r['family [1]'].startswith(family))


def stretch(cli, volume):
    inputs = json.loads((PROJECT/'data/inputs/P5-3.json').read_text(encoding='utf-8'))
    factor = inputs['estar_per_energy']['1.5']
    start, _, run_id = branch('points.csv', inputs['end_id'])[-1]
    dump = PROJECT/'runs/20261115-210158-1/v20.dmp'
    measure = r'printf "SAMPLE %.17g %.17g %.17g %d\n",total_energy,body[1].volume,body[1].pressure,count(vertex where hit_constraint 2,1)'
    commands = ['autorecalc off', f'foreach vertex vv do set vv.z vv.z*({volume/start:.17g})',
                'recalc', 'body[1].target := body[1].volume', 'autorecalc on', measure,
                'conj_grad on', 'g 300', 'conj_grad off', 'g 5', measure,
                'gap_constant := 0', 'set gap_quant info_only', 'g 5', 'eigenprobe 0', 'ritz(-1e-3,6)',
                'set gap_quant energy', 'gap_constant := 1', 'g 5', measure, 'q', 'q']
    proc = subprocess.run([str(cli.resolve()), '-p1', '-x', str(dump)], input='\n'.join(commands)+'\n',
                          capture_output=True, text=True, timeout=900)
    log = proc.stdout + proc.stderr
    if proc.returncode or re.search(r'(?:ERROR|WARNING)\s+\d+', log, re.I):
        raise RuntimeError(log[-2000:])
    samples = {}
    for label, line in zip(('trial', 'relaxed', 'restored'),
                           re.findall(r'SAMPLE ([-+\d.][^\r\n]*)', log), strict=True):
        e, v, pressure, hits = map(float, line.split())
        samples[label] = dict(energy_star=e*factor, volume_star=v*factor**1.5,
                              pressure_star=pressure/factor**0.5, guard_hits=int(hits))
    counts = re.search(r'Eigencounts:\s*(\d+)\s*<,\s*(\d+)\s*==,\s*(\d+)\s*>', log)
    ritz = [float(value) for value in re.findall(r'^\s*[1-6]\.\s+([-+\d.eE]+)\s*$', log, re.M)]
    if not counts or len(ritz) != 6:
        raise ValueError('Incomplete gap-off stability readout')
    result = dict(v_star=volume, source_v_star=start, source_run=run_id,
                  dump=dump.relative_to(PROJECT).as_posix(), dump_sha256=digest(dump), cli_sha256=digest(cli),
                  samples=samples, gap_off_inertia=list(map(int, counts.groups())), ritz_near_minus_0_001=ritz)
    for name, filename, family in (('split', 'derived-points.csv', 'split_sleeve'),
                                   ('plug', 'points.csv', inputs['plug_id'])):
        points = branch(filename, family)
        v, e, _ = zip(*points)
        if not v[0] <= volume <= v[-1]:
            raise ValueError('Comparison outside sampled range')
        result[name+'_energy_star'] = float(np.interp(volume, v, e)*factor)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('volume', type=float)
    args = parser.parse_args()
    print(json.dumps(stretch(args.cli, args.volume), indent=2))
