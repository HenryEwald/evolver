"""Freeze a finished elliptic regime map (Tasks 49-50) for the MATLAB comparisons.

Option B (U-13): only the runs at each boundary's v_ok and v_fail are
replayed, so replay_pass_ids lists those runs and the comparisons cite only
boundary values for claims. The energy column of points.csv is engine energy;
estar_per_energy gives the E* factor (L0/Lref)^2 for each aspect ratio, read
from the existence rows that carry both values.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import shutil
import sys


def side_searches(project, family='side'):
    """Latest search of one family per (AR, theta), done or not: side-seeded
    drops for P5-5, connected sleeves for J-05 and J-06. For families other
    than 'side', earlier searches of the same case are kept in
    earlier_searches (the RV-05 sleeves extend the s2b7 ones to higher V*)."""
    root = project.parents[1]
    sys.path.insert(0, str(root/'research/tools'))
    import t49_regime_folder as folder
    found = {}
    for name in folder.STATES:
        path = root/'build-mcp-gui'/name
        if not path.exists():
            continue
        for job, entry in json.loads(path.read_text())['jobs'].items():
            key = folder.case(job)
            if not key or key[1] != family or not entry.get('result'):
                continue
            data = json.loads((root/entry['result']).read_text(encoding='utf-8'))
            found.setdefault(key[:3], []).append((job, data.get('result', data)))

    def points(result):
        uri = [a['uri'] for a in result.get('artifacts', []) if a.get('uri', '').endswith('existence.csv')]
        rows = []
        if uri:
            folder_path = Path(uri[0].replace('file:///', '')).parent
            for r in json.loads((folder_path/'existence.json').read_text(encoding='utf-8'))['rows']:
                dump = Path(r['dump']).relative_to(project).as_posix() if r.get('dump') else ''
                row = dict(v=float(r['v']), cls=r.get('class', ''), events=r.get('events') or [],
                           negative=int(r.get('negative') or 0), dump=dump)
                if family != 'side':   # P5-5's frozen inputs keep their original fields
                    row.update(e_star=float(r['e_star']) if r.get('e_star') not in (None, '') else None,
                               direction=int(r.get('direction') or 0))
                rows.append(row)
        return rows

    out = []
    for (ar, _, theta), searches in sorted(found.items()):
        job, result = searches[-1]
        entry = dict(aspect_ratio=ar, theta=theta, job=job, state=result.get('state'), points=points(result))
        if family != 'side':
            entry['boundaries'] = [dict(direction=b.get('direction'), **{k: c.get(k) for k in ('cause', 'v_ok', 'v_fail', 'terminal')})
                                   for b in result.get('branches', []) for c in b.get('boundaries', [])]
            entry['earlier_searches'] = [dict(job=j, state=r.get('state'), points=points(r)) for j, r in searches[:-1]]
        out.append(entry)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--overwrite', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    source = args.folder.resolve()
    assert source.is_relative_to(project.resolve()), source
    files = ['points.csv', 'boundaries.csv', 'winners.csv', 'derived-points.csv', 'derived-boundaries.csv']
    hashes = {json.loads((source/(n+'.json')).read_text(encoding='utf-8'))['design_sha256'] for n in files}
    assert len(hashes) == 1 and '' not in hashes, 'Mixed map designs'
    with (source/'points.csv').open(newline='', encoding='utf-8-sig') as stream:
        rows = list(csv.DictReader(stream))
    ledger = {r['run_id']: r for r in csv.DictReader((project/'runs/ledger.csv').open(newline='', encoding='utf-8'))}
    runs = sorted({r['run_id [1]'] for r in rows})
    replayed = [run for run in runs if ledger.get(run, {}).get('replay') == 'pass']
    failed = [run for run in runs if ledger.get(run, {}).get('replay') == 'fail']
    assert not failed, ('Failed replays in the map', failed)
    factors = {}
    for row in rows:
        ar = row['geometry [1]']
        if ar in factors:
            continue
        dump = Path(row['dump [1]'])
        existence = json.loads((dump.parent/'existence.json').read_text(encoding='utf-8'))
        for point in existence['rows']:
            if point.get('energy') and point.get('e_star') and abs(float(point['energy'])) > 1e-6:
                factors[ar] = float(point['e_star'])/float(point['energy'])
                break
    destination = project/'data/tables/ellipse-regime'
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
    common = dict(map_folder='data/tables/ellipse-regime',
                  end_id='25368f1a-38c6-4a93-a2ce-6b4bcb762ff5', side_id='2d6260a0-91d8-4942-aa96-36e3407ad418',
                  plug_id='8b590960-45e8-44d2-8b6f-048fe32753b0', sleeve_id='1ac1c1ce-ae45-47ec-94f4-9c0cf003183d',
                  estar_per_energy=factors, replay_pass_ids=replayed, artifacts=artifacts,
                  review=f'data/results/{source.name.removeprefix("t49-")}/task49-review.md',
                  collector='scripts/collect_ellipse_evidence.py')
    targets = {'J-09': dict(ar='1.1', figure='paper-fig15', def_traces=[]),
               'J-10': dict(ar='1.5', figure='paper-fig16', def_traces=['paper-fig16-DE-dotted', 'paper-fig16-EF-dotted']),
               'J-11': dict(ar='3.0', figure='paper-fig17', def_traces=['paper-fig17-FE-lower', 'paper-fig17-E-upper']), 'T-3': dict(ars=['1.1', '1.5', '3.0']),
               'T-4': dict(ars=['1.1', '1.5', '3.0']),
               'T-5': dict(ars=['1.1', '1.5', '3.0']),
               'J-08': dict(ars=['1.1', '1.5', '3.0']), 'J-12': dict(ar='1.1'),
               'P5-4': dict(ars=['1.1', '1.5', '3.0']), 'P5-2': dict(ars=['1.1', '1.5', '3.0']),
               'P5-5': dict(ars=['1.1', '1.5', '3.0'], side_searches=side_searches(project)),
               'J-05': dict(ars=['1.1', '1.5'], sleeve_searches=side_searches(project, 'sleeve')),
               'J-06': dict(ars=['1.1', '1.5', '2.0', '3.0'], sleeve_searches=side_searches(project, 'sleeve')),
               'P5-1': dict(ars=['1.01', '1.1', '1.5', '2.0', '3.0', '5.0']), 'P5-6': dict(ars=['1.1', '1.5', '3.0']), 'P5-3': dict(ars=['1.1', '1.5', '3.0'])}
    for target, extra in targets.items():
        path = project/'data/inputs'/(target+'.json')
        assert args.overwrite or not path.exists(), path
        path.write_text(json.dumps(dict(common, **extra), indent=2)+'\n', encoding='utf-8')
    print('Frozen elliptic map:', len(rows), 'points,', len(replayed), 'replayed runs, factors', factors)


if __name__ == '__main__':
    main()
