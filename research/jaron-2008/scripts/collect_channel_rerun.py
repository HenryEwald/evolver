"""Collect the rerun evidence without modifying the frozen existence or winner tables."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import re

from scipy.special import ellipe

from plug_rim_pilot import AXES, PROJECT, geometry


ROOT = PROJECT.parents[1]
CONTROLS = {'5.6875': '20261115-225658-1', '5.7875': '20261115-230615-1'}
PILOTS = (
    'solve-60-5.6875-0', 'solve-60-5.6875-1', 'solve-60-5.7875-0', 'solve-60-5.7875-1',
    'solve-40-4-0', 'solve-40-4-1', 'warm40-2.16-0', 'warm40-2.15-0', 'warm40-2.14-0',
    'warm40-2.06-1', 'warm40-2.05-1', 'warm40-2.04-1',
    'extra-40-1.98-0', 'extra-40-1.965-0', 'extra-40-1.965-1', 'warm40-1.95-0', 'warm40-1.95-1',
    'extra-60-1.22-1', 'extra-60-1.17-1', 'extra-60-1.12-1',
    'extra-80-0.46-1', 'extra-80-0.415-1', 'extra-80-0.365-1', 'extra-20-8-1',
    'fil2-v20-4.0875', 'fil2-v17-4.1', 'fil2-v20-4.1-ramp', 'fil2-v17-4.0875-ramp',
    'fil2-v20-4.0875-fine', 'fil2-v17-4.1-fine', 'fil2-v20-4.5', 'fil2-v17-4.5',
    'fil2-v20-4.5-fine', 'fil2-v17-4.5-fine',
)


def read(path):
    return path.read_text(encoding='utf-8')


def load(path):
    return json.loads(read(path))


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def job_results(scratch, state):
    source = scratch/f'{state}.json'
    if not source.exists():
        return {}
    return {key: load(ROOT/item['result']) for key, item in load(source)['jobs'].items() if 'result' in item}


def replay(source, jobs):
    tool = jobs.get(f'replay-{source}', {}).get('result', {})
    if 'evidence' not in tool:
        return {'verdict': tool.get('replay', 'not_run')}
    transcript = Path(tool['evidence'])
    energy = float(re.findall(r'EVOLVER_REPLAY_ENERGY\s+([-+\d.eE]+)', read(transcript))[-1])
    reference = float(load(PROJECT/'runs'/source/'results.json')['engine_energy'])
    return dict(verdict=tool['replay'], run_id=transcript.parent.name, energy=energy,
                relative_energy_error=abs(energy-reference)/abs(reference), transcript_sha256=digest(transcript))


def plug_contact(folder, state):
    seed = read(folder/'model.fe')
    section = seed.split('\nvertices\n', 1)[1].split('// <<< design vertices', 1)[0]
    upper = {int(row.split()[0]) for row in section.strip().splitlines() if float(row.split()[3]) > 0}
    listing = [row.split() for row in read(folder/'interface.txt').splitlines() if row.strip()]
    vertices = [row[1:]+['0'] for row in listing if row[0]=='v']
    facets = [list(map(int, row[1:4])) for row in listing if row[0]=='f']
    edge_counts = Counter(tuple(sorted((a, b))) for f in facets for a, b in zip(f, f[1:]+f[:1]))
    boundary = [e for e, count in edge_counts.items() if count==1]
    body = next(row for row in state['bodies'] if row['ordinal']=='1')
    sample = ' '.join(map(str, (state['total_energy'], body['volume'], body['pressure'],
                                state['solver']['scale'], len(vertices), len(facets))))
    result = geometry(sample, vertices, boundary, (AXES[0]*AXES[1])**.5, upper)
    report = read(folder/'report.txt')
    angle = re.search(r'wall 1 body 1 mean (\S+) min (\S+) max (\S+) length (\S+)', report)
    fold = re.search(r'fold wall 1 body 1 length (\S+) facets (\d+)', report)
    stability = read(folder/'stability.txt')
    inertia = re.search(r'Eigencounts:\s*(\d+)\s*<,\s*(\d+)\s*==,\s*(\d+)\s*>', stability)
    gap = next(q for q in state['quantities'] if q['name']=='gap_quant')
    result.update(angle_deg=dict(zip(('mean', 'min', 'max'), map(float, angle.groups()[:3]))),
                  guard_hits=int(re.search(r'guard 1 count (\d+)', report)[1]),
                  fold_length_fraction=float(fold[1])/float(angle[4]), wall_facets=int(fold[2]),
                  reporting_gap_constant=float(gap['modulus']), reporting_gap_kind=gap['kind'],
                  gap_off_inertia=list(map(int, inertia.groups())),
                  gap_off_ritz=[float(x) for x in re.findall(r'^fluid_ritz \d+ (\S+)', stability, re.M)])
    return result


def collect(scratch):
    pilot = {}
    for name in PILOTS:
        folder = scratch/name
        if not (folder/'result.json').is_file():
            continue
        result = load(folder/'result.json')
        if (folder/'geometry.json').exists():
            result['geometry'] = load(folder/'geometry.json')
        pilot[name] = result
    drops = {}
    replay_jobs = job_results(scratch, 'drop-replay-state')
    for volume, run in CONTROLS.items():
        drop = load(PROJECT/'runs'/run/'results.json')
        drops[volume] = dict(run_id=run, energy_star=float(drop['e_star']), replay=replay(run, replay_jobs))
    production = {}
    for phase in ('production-state', 'grouped-state', 'anchor40-state'):
        jobs = job_results(scratch, phase)
        production[phase] = {}
        for name, job in jobs.items():
            if name.startswith('replay-'):
                continue
            result = job.get('result', {})
            for row in result.get('rows', []):
                run = row['run_id']
                folder = PROJECT/'runs'/run
                record = dict(job_state=result['state'], row=row, replay=replay(run, jobs))
                if (folder/'interface.txt').exists():
                    point = load(folder/'results.json')
                    status = load(folder/'status.json')
                    record['contact'] = plug_contact(folder, point['engine_state'])
                    record['provenance'] = point['provenance']
                    record['provenance']['engine_sha256'] = status['engine_build']
                    if 'replay_cli_sha256' in status:
                        record['provenance']['replay_cli_sha256'] = status['replay_cli_sha256']
                    volume = float(row['v'])
                    contact = record['contact']
                    contact['volume_error_star'] = contact['volume_star']-volume
                    a, b = AXES
                    perimeter = 4*a*ellipe(1-(b/a)**2)
                    contact['prism_pressure_star'] = -math.cos(math.radians(row['theta']))*perimeter/(math.pi*math.sqrt(a*b))
                    contact['pressure_relative_error'] = abs(contact['pressure_star']/contact['prism_pressure_star']-1)
                    control = drops.get(str(volume))
                    if control:
                        record['drop_minus_plug_energy_star'] = control['energy_star']-float(row['e_star'])
                production[phase][name] = record
    return dict(scope='Rerun evidence. Use production IDs only after their geometry and replay gates pass.',
                end_drop_controls=drops, production=production, pilot=pilot)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scratch', type=Path)
    args = parser.parse_args()
    output = PROJECT/'data/results/plug-diagnostics/production-rerun.json'
    output.write_text(json.dumps(collect(args.scratch), indent=2)+'\n', encoding='utf-8')
