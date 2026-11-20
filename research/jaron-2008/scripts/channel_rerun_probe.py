"""Native CLI checks for capillary-channel trial meshes, with production geometry tests."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from plug_rim_pilot import AXES, PROJECT, execute


INTERFACE = (
    r'{ foreach facet ff where ff.frontbody == 1 or ff.backbody == 1 do '
    r'printf "f %d %d %d %d\n",ff.vertex[1].id,ff.vertex[2].id,ff.vertex[3].id,ff.frontbody == 1; '
    r'foreach vertex vv do printf "v %d %.17g %.17g %.17g\n",vv.id,vv.x,vv.y,vv.z; '
    r'printf "end\n"; } >>> "interface.txt"'
)
FILAMENT_RUNS = {'v20': '20261115-231928-1', 'v17': '20261115-224234-1'}
SAMPLE = r'printf "\ntrial_sample %.17g %.17g %.17g %.17g %d %d\n",total_energy,body[1].volume,body[1].pressure,scale,count(vertex where hit_constraint 2,1),facet_count'


def geometry(exe, axes, listing):
    proc = subprocess.run([str(exe), *map(str, axes), str(listing)], check=True,
                          capture_output=True, text=True, timeout=600)
    return json.loads(proc.stdout)


def inspect_plug(cli, classifier, folder):
    # Inspect the retained reporting-gap surface in a separate process.
    proc = subprocess.run([str(cli), '-p1', '-x', 'solution.dmp'], cwd=folder,
                          input=INTERFACE+'\nq\nq\n', capture_output=True, text=True, timeout=120)
    if proc.returncode or not (folder/'interface.txt').is_file():
        raise RuntimeError(proc.stdout[-1000:] + proc.stderr)
    return geometry(classifier, AXES, folder/'interface.txt')


def filament(cli, classifier, folder, source, source_volume, volume, fine, ramp):
    folder.mkdir(parents=True, exist_ok=False)
    axes = (1.18808910496651, .792059403310791)
    lref = (axes[0]*axes[1])**.5
    (folder/'model.fe').write_bytes(source.read_bytes())
    archived = PROJECT/'runs'/FILAMENT_RUNS['v17']/'run.cmd'
    raw = archived.read_text(encoding='utf-8')
    stability = re.search(r'^\{ gap_constant := 0; .*? \} >>>', raw, re.M)[0].removesuffix(' >>>')
    fold = raw[raw.index('{ local foldtotal'):raw.index('} >>', raw.index('{ local foldtotal'))+1]
    commands = [SAMPLE]
    if volume != source_volume and not ramp:
        commands += ['autorecalc off', f'foreach vertex vv do set vv.z vv.z*({volume/source_volume:.17g})',
                     'recalc', 'body[1].target := body[1].volume', 'autorecalc on']
    if fine:
        commands += ['r']
    if ramp and volume != source_volume:
        for index in range(1, 6):
            target = (source_volume + (volume-source_volume)*index/5)*lref**3
            commands += [f'body[1].target := {target:.17g}', 'optimize 0.01', 'g 5']
    commands += [SAMPLE, 'm 0.00001', 'g 25', SAMPLE, 'optimize 0.01',
                 'conj_grad on', 'g 300', 'conj_grad off', 'g 5', SAMPLE, stability, SAMPLE,
                 'fluid_report() >>> "report.txt"', fold+' >> "report.txt"', INTERFACE,
                 'dump "solution.dmp"', 'q', 'q']
    (folder/'run.cmd').write_text('\n'.join(commands)+'\n', encoding='utf-8')
    log = execute(cli, folder, 'solve')
    replay = execute(cli, folder, 'replay')

    def samples(log):
        result = {}
        stages = ('start', 'seeded', 'fixed_scale', 'relaxed', 'reported')
        for label, row in zip(stages, re.findall(r'^trial_sample (.*)$', log, re.M), strict=True):
            e, v, p, scale, guard, faces = map(float, row.split())
            result[label] = dict(energy_star=e/lref**2, volume_star=v/lref**3, pressure_star=p*lref,
                                 scale=scale, guard_hits=int(guard), facets=int(faces))
        return result

    stages = samples(log)
    final = stages['reported']
    final['volume_error_star'] = final['volume_star'] - volume
    counts = re.search(r'Eigencounts:\s*(\d+)\s*<,\s*(\d+)\s*==,\s*(\d+)\s*>', log)
    ritz = re.findall(r'^fluid_ritz \d+ (\S+)', log, re.M)
    report = (folder/'report.txt').read_text(encoding='utf-8')
    angle = re.search(r'wall 1 body 1 mean (\S+) min (\S+) max (\S+) length (\S+)', report)
    folded = re.search(r'fold wall 1 body 1 length (\S+) facets (\d+)', report)
    if not (angle and folded and counts and len(ritz) == 6):
        raise ValueError('Incomplete contact or stability readout')
    return dict(source=source.name, source_volume_star=source_volume, v_star=volume, fine=fine, ramp=ramp,
                reporting_gap_constant=1, stages=stages,
                replay_relative_energy_error=abs(samples(replay)['reported']['energy_star']/final['energy_star']-1),
                hashes={name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in
                        [('model.fe', source), ('run.cmd', folder/'run.cmd'), ('cli', cli),
                         ('classifier', classifier), ('solution.dmp', folder/'solution.dmp')]},
                geometry=geometry(classifier, axes, folder/'interface.txt'),
                angle_deg=dict(zip(('mean', 'min', 'max'), map(float, angle.groups()[:3]))),
                fold_length_fraction=float(folded[1])/float(angle[4]), wall_facets=int(folded[2]),
                gap_off_inertia=list(map(int, counts.groups())), gap_off_ritz=list(map(float, ritz)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('classifier', type=Path)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--source', type=Path, help='Filament dump. Omit to inspect a retained plug.')
    parser.add_argument('--source-volume', type=float)
    parser.add_argument('--volume', type=float)
    parser.add_argument('--fine', action='store_true')
    parser.add_argument('--ramp', action='store_true')
    args = parser.parse_args()
    cli, classifier, folder = (p.resolve() for p in (args.cli, args.classifier, args.folder))
    if args.source is None:
        result = inspect_plug(cli, classifier, folder)
        output_path = folder/'geometry.json'
    else:
        if args.source_volume is None or args.volume is None:
            parser.error('--source requires --source-volume and --volume')
        result = filament(cli, classifier, folder, args.source.resolve(), args.source_volume, args.volume,
                          args.fine, args.ramp)
        output_path = folder/'result.json'
    output = json.dumps(result, indent=2) + '\n'
    output_path.write_text(output, encoding='utf-8')
    print(output)
