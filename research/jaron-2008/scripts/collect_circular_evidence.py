"""Collect replayed engine evidence for Task47 MATLAB comparisons.

No reference formulas or fitted results are evaluated here. Run after the
campaign's maxima, downward curves and family CLI replays have finished.
"""
import argparse
import csv
import json
from pathlib import Path
from urllib.parse import urlparse
from urllib.request import url2pathname


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--raw', type=Path, required=True)
    parser.add_argument('--overwrite', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    ledger = {r['run_id']: r for r in csv.DictReader(
        (project/'runs/ledger.csv').open(newline='', encoding='utf-8'))}

    def load_result(record):
        assert record['state'] == 'done', record
        data = record['result']
        if data.get('rows_in_file'):
            uri = next(a['uri'] for a in data['artifacts'] if a['uri'].endswith('existence.csv'))
            path = Path(url2pathname(urlparse(uri).path)).with_name('existence.json')
            assert path.resolve().is_relative_to(project.resolve()), path
            data = json.loads(path.read_text(encoding='utf-8'))
        return data

    def point(row):
        run = row['run_id']
        folder = project/'runs'/run
        status = json.loads((folder/'status.json').read_text(encoding='utf-8'))
        assert status['status'] == 'ok' and status['replay'] == 'pass', run
        assert ledger[run]['replay'] == 'pass', run
        result = json.loads((folder/'results.json').read_text(encoding='utf-8'))
        # Keep decimal strings from the authoritative engine files.
        return dict(run_id=run, replay='pass', theta=row['theta'], volume=row['v_star'],
                    model_volume=row['model_volume'], requested_volume=row['v'],
                    energy=result['engine_energy'], pressure=row['pressure'],
                    converged=row['converged'], negative=row.get('negative'),
                    events=row['events'], interface_class=row['class'],
                    source=f'runs/{run}/results.json',
                    search_source='runs/'+Path(row['dump']).parent.name+'/existence.json')

    maxima = json.loads((args.raw/'maxima-results.json').read_text(encoding='utf-8'))
    curves = json.loads((args.raw/'curve-results.json').read_text(encoding='utf-8'))
    expected = {f'{family}-theta{theta}' for family in ['drop', 'sleeve'] for theta in range(10, 81, 10)}
    assert set(maxima) == expected, 'Incomplete maximum-search batch'
    limits = {'drop': [], 'sleeve': []}
    samples = {'drop': [], 'sleeve': []}
    gaps = []
    for label, record in maxima.items():
        family = label.split('-theta')[0]
        data = load_result(record)
        boundaries = [b for branch in data.get('branches', []) for b in branch['boundaries']
                      if b.get('terminal') and float(b['v_fail']) >= float(b['v_ok'])]
        if len(boundaries) != 1:
            gaps.append(dict(case=label, reason='No unique upper boundary', state=data.get('state')))
            continue
        boundary = boundaries[0]
        row = next(r for r in data['rows'] if abs(float(r['v'])-float(boundary['v_ok'])) < 1e-10)
        value = point(row)
        assert row['converged'] and not row['events'], (label, row)
        failed = next(r for r in data['rows'] if abs(float(r['v'])-float(boundary['v_fail'])) < 1e-10)
        failure = dict(run_id=failed.get('run_id'), events=failed['events'],
                       converged=failed['converged'], negative=failed.get('negative'))
        limits[family].append(dict(case=label, boundary=boundary, accepted=value, failed=failure))
    for label, record in curves.items():
        family = label.split('-theta')[0]
        data = load_result(record)
        accepted = [r for r in data.get('rows', []) if r['converged'] and not r['events']]
        if not accepted:
            gaps.append(dict(case=label, reason='No accepted curve samples', state=data.get('state')))
        for row in accepted:
            samples[family].append(point(row))
    for family in samples:
        samples[family].sort(key=lambda p: (p['theta'], float(p['volume'])))
        limits[family].sort(key=lambda p: p['accepted']['theta'])
    # Existing plug points are already audited and replayed; do not solve again.
    plug_input = json.loads((project/'data/inputs/J-01.json').read_text(encoding='utf-8'))
    line_input = json.loads((project/'data/inputs/C-07.json').read_text(encoding='utf-8'))
    plug_samples = []
    for line in line_input['points']:
        for index, run in enumerate(line['run_ids']):
            assert line['replay'][index] == 'pass' and ledger[run]['replay'] == 'pass'
            plug_samples.append(dict(theta=line['theta'], run_id=run, replay='pass',
                                     volume=line['volumes'][index], energy=line['energies'][index]))
    family_gaps = {family: [gap for gap in gaps if gap['case'].startswith(family+'-')]
                   for family in limits}
    inputs = {
        'C-01': dict(family='drop', limits=limits['drop'], gaps=family_gaps['drop']),
        'C-02': dict(family='sleeve', limits=limits['sleeve'], drop_limits=limits['drop'], gaps=family_gaps['sleeve']),
        'C-03': dict(family='sleeve', points=samples['sleeve'], gaps=family_gaps['sleeve']),
        'C-04': dict(family='drop', points=samples['drop'], gaps=family_gaps['drop']),
        'C-05': dict(drop=samples['drop'], sleeve=samples['sleeve'], plug=plug_samples, gaps=gaps),
        'circular-family-evidence': dict(limits=limits, samples=samples, plug_limits=plug_input['points'],
                                         plug_samples=plug_samples, gaps=gaps),
    }
    for target, data in inputs.items():
        destination = project/'data/inputs'/(target+'.json')
        assert args.overwrite or not destination.exists(), destination
        data['collector'] = 'scripts/collect_circular_evidence.py'
        destination.write_text(json.dumps(data, indent=2)+'\n', encoding='utf-8')
    print('Collected replayed evidence:', {f: len(p) for f, p in samples.items()}, 'gaps', len(gaps))


if __name__ == '__main__':
    main()
