"""Assemble the raw folder collect_circular_evidence.py reads, for the session-2 re-baseline.

Drop maxima come from the campaign runner's results (research/tools/campaign.py):
the F-S2B batch (rebaseline-drop-jobs.json), with any refinement-2 rerun
(rebaseline-drop-r2-jobs.json, R-78) replacing its angle. Sleeve maxima and all
downward curves are copied unchanged from the Task 47 raw folder. No engine values
are computed or edited here; records are copied whole.
"""
import argparse
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--task47', type=Path, required=True, help='Task 47 raw folder (maxima-results.json, curve-results.json)')
    parser.add_argument('--states', type=Path, nargs='+', required=True, help='runner state files, later ones win')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    maxima = json.loads((args.task47/'maxima-results.json').read_text(encoding='utf-8'))
    curves = json.loads((args.task47/'curve-results.json').read_text(encoding='utf-8'))
    replaced = {}
    for path in args.states:
        state = json.loads(path.read_text(encoding='utf-8'))
        for key, entry in state['jobs'].items():
            if entry['spec']['tool'] != 'existence_find' or entry['status'] != 'done':
                continue
            label = key.split('-', 1)[1]          # rb-drop-theta10 -> drop-theta10
            assert label in maxima, label
            record = json.loads((path.parents[2]/entry['result']).read_text(encoding='utf-8'))
            assert record['state'] == 'done', key
            record['result']['rows_in_file'] = True   # rows are read from the run's existence.json
            maxima[label] = record
            replaced[label] = key
    args.out.mkdir(parents=True, exist_ok=True)
    for name, value in [('maxima-results.json', maxima), ('curve-results.json', curves)]:
        (args.out/name).write_text(json.dumps(value, indent=2)+'\n', encoding='utf-8')
    (args.out/'assembly.json').write_text(json.dumps(dict(task47=str(args.task47), states=[str(p) for p in args.states],
                                                          replaced=replaced), indent=2)+'\n', encoding='utf-8')
    print('replaced', replaced)


if __name__ == '__main__':
    main()
