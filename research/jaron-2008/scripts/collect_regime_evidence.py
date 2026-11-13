"""Freeze a finished, replayed production regime map for MATLAB comparisons."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import shutil


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--overwrite', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    source = args.folder.resolve()
    assert source.is_relative_to(project.resolve()), source
    files = ['points.csv', 'boundaries.csv', 'winners.csv']
    design_hashes = set()
    for name in files:
        sidecar = json.loads((source/(name+'.json')).read_text(encoding='utf-8'))
        assert sidecar['complete'], name
        design_hashes.add(sidecar['design_sha256'])
    assert len(design_hashes) == 1 and '' not in design_hashes, 'Mixed map designs'
    with (source/'points.csv').open(newline='', encoding='utf-8-sig') as stream:
        rows = list(csv.DictReader(stream))
    run_ids = sorted({row['run_id [1]'] for row in rows})
    assert run_ids and '' not in run_ids
    ledger = {r['run_id']: r for r in csv.DictReader(
        (project/'runs/ledger.csv').open(newline='', encoding='utf-8'))}
    for run in run_ids:
        status = json.loads((project/'runs'/run/'status.json').read_text(encoding='utf-8'))
        assert status['status'] == 'ok' and status['replay'] == 'pass', run
        assert ledger[run]['replay'] == 'pass', run
    destination = project/'data/tables/circular-regime'
    destination.mkdir(parents=True, exist_ok=True)
    artifacts = []
    for name in files:
        for relative in [name, name+'.json']:
            path = destination/relative
            assert args.overwrite or not path.exists(), path
            shutil.copyfile(source/relative, path)
            artifacts.append(dict(path=path.relative_to(project).as_posix(),
                                  sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                                  source=(source/relative).relative_to(project).as_posix()))
    inputs = dict(map_folder='data/tables/circular-regime',
                  family_evidence='data/inputs/circular-family-evidence.json',
                  drop_id='25368f1a-38c6-4a93-a2ce-6b4bcb762ff5',
                  plug_id='8b590960-45e8-44d2-8b6f-048fe32753b0',
                  sleeve_id='1ac1c1ce-ae45-47ec-94f4-9c0cf003183d',
                  replay_pass_ids=run_ids, artifacts=artifacts,
                  collector='scripts/collect_regime_evidence.py')
    for target in ['J-03', 'C-06', 'J-14']:
        path = project/'data/inputs'/(target+'.json')
        assert args.overwrite or not path.exists(), path
        path.write_text(json.dumps(inputs, indent=2)+'\n', encoding='utf-8')
    print('Frozen production regime tables and replay evidence for', len(run_ids), 'runs')


if __name__ == '__main__':
    main()
