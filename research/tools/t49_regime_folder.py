"""Assemble Task 49 existence_find results into a regime-map existence folder.

The energy stage of regime_map_run (CC-12) reads points.csv and boundaries.csv
with their sidecars; Task 49 ran its searches one by one through campaign.py,
so this writes the same tables from each case's latest valid search.

Usage: python research/tools/t49_regime_folder.py OUT_FOLDER DESIGN_SHA256

The case list and its exclusions are .sdd/capillary-channels/task49-review.md:
unresolved AR 3.0 cases are left out, and the AR 3.0 plug at 40 deg keeps only
the points above its loop-ratio limit (1.574). Only accepted branch points
(those whose dump a branch lists) become rows.

End-drop cases rerun at refinement 2 (job ids with '-r2ref', R-78) replace
every refinement-1 search of that case, including the Task 50 coverage
searches, so each end-drop branch comes from one mesh level. The downward
coverage searches below V* 1 that already ran at refinement 2 (R2_DOWN) count
as refinement-2 searches.

A branch that jumps to another state (a signature change with an energy
residual above JUMP_E) ends at the last point before the jump (review RV-06).
"""
import csv, io, json, math, os, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
STATES = ['cc-task49/state.json', 'cc-task49/restart-state.json', 'cc-task49b/state.json',
          'cc-seedv/state.json', 'cc-s2b8/state.json', 'cc-s2b9/state.json', 'cc-r2/state.json', 'cc-r2d/state.json',
          'cc-rv05/state.json']
FAMILIES = {'end': '25368f1a-38c6-4a93-a2ce-6b4bcb762ff5', 'side': '2d6260a0-91d8-4942-aa96-36e3407ad418',
            'plug': '8b590960-45e8-44d2-8b6f-048fe32753b0', 'sleeve': '1ac1c1ce-ae45-47ec-94f4-9c0cf003183d'}
EXCLUDE = {('3.0', 'plug', 10), ('3.0', 'plug', 20), ('3.0', 'plug', 60), ('3.0', 'plug', 80),
           ('3.0', 'end', 10), ('3.0', 'end', 20)}
R2_DOWN = {'t50-ar1.1-end-down-th60', 't50-ar1.1-end-down-th80', 't50-ar1.5-end-down-th60', 't50-ar1.5-end-down-th80-r2'}
FLOOR = {('3.0', 'plug', 40): 1.574}   # loop-ratio rule, task49-review.md
JUMP_E = 0.01   # E*; continuity gate for a jump to another state (review RV-06)
POINT_COLS = ["geometry [1]", "family [1]", "class [1]", "signature [1]", "theta [deg]", "v [volume]", "energy [energy]",
              "free_area [m^2]", "wetted_area [m^2]", "pressure [Pa]", "lambda_min [1]", "negative [1]", "neutral [1]",
              "events [1]", "run_id [1]", "dump [1]"]
BOUND_COLS = ["geometry [1]", "family [1]", "theta [deg]", "v_ok [volume]", "v_fail [volume]", "cause [1]", "terminal [1]",
              "from [1]", "to [1]"]


def case(job):
    parts = job.split('-')
    if job.startswith('t50-'):   # Task 50 coverage searches extend a Task 49 case
        return parts[1][2:], parts[2], int(parts[4][2:]), parts[3]
    if job.startswith('sleeve-'):
        return parts[1][2:], 'sleeve', int(parts[2][2:])
    if job.startswith('rv05-sleeve-'):   # review RV-05: AR 1.5 sleeves seeded at V* 4-5
        return parts[2][2:], 'sleeve', int(parts[3][2:])
    if job.startswith(('p5-', 'spot-')) and parts[1].startswith('ar'):
        return parts[1][2:], parts[2], int(parts[3][2:])
    return None


def latest():
    best = {}
    for name in STATES:
        path = os.path.join(ROOT, 'build-mcp-gui', name)
        if not os.path.exists(path):
            continue
        for job, entry in json.load(open(path))['jobs'].items():
            key = case(job)
            if not key or entry['status'] != 'done' or not entry.get('result'):
                continue
            data = json.load(open(os.path.join(ROOT, entry['result'])))
            if len(key) == 3:
                key = key + ('',)
            best[key] = (job, data.get('result', data))
    r2 = lambda job: '-r2ref' in job or job in R2_DOWN
    refined = {k[:3] for k, (job, _) in best.items() if r2(job)}
    return {k: v for k, v in best.items() if k[:3] not in refined or r2(v[0])}


def l_ref(ar):
    """L_ref = sqrt(ab) of the ellipse with perimeter 2 pi (P5-1)."""
    from scipy.special import ellipe
    b = 2 * math.pi / (4 * ar * ellipe(1 - 1 / ar**2))
    return math.sqrt(ar * b * b)


def truncate_jumps(points, bounds):
    """End each branch below a jump to another state (review RV-06).

    Going up in V, a step that breaks energy continuity,
    |dE - (P1 + P2)/2 dV| > JUMP_E in E*, onto a point whose contact signature
    differs from the branch's first point leaves the family (the signature may
    change one step before the jump, AR 1.1 at 60 deg): the
    points from there up are dropped and the branch ends with a 'state_jump'
    boundary between the two points. Boundaries above the jump are dropped.
    """
    groups = {}
    for p in points:
        groups.setdefault((p[0], p[1], p[4]), []).append(p)
    cut = {}
    for key, rows in groups.items():
        rows.sort(key=lambda p: float(p[5]))
        L = l_ref(float(key[0]))
        for a, b in zip(rows, rows[1:]):
            dv = (float(b[5]) - float(a[5])) * L**3
            if dv <= 0 or b[3] == rows[0][3] or not a[9] or not b[9]:
                continue
            residual = float(b[6]) - float(a[6]) - 0.5 * (float(a[9]) + float(b[9])) * dv
            if abs(residual) / L**2 > JUMP_E:
                cut[key] = (a[5], b[5], residual / L**2)
                break
    kept = [p for p in points if (p[0], p[1], p[4]) not in cut or float(p[5]) < float(cut[(p[0], p[1], p[4])][1])]
    out = [b for b in bounds if (b[0], b[1], b[2]) not in cut or float(b[3]) < float(cut[(b[0], b[1], b[2])][0])]
    for (ar, family, theta), (ok, fail, _) in cut.items():
        out.append([ar, family, theta, ok, fail, 'state_jump', '1', 'Side drop', ''])
    return kept, out, cut


def table(cols, rows):
    out = io.StringIO()
    w = csv.writer(out, quoting=csv.QUOTE_ALL, lineterminator='\n')
    w.writerow(cols)
    w.writerows(rows)
    return out.getvalue()


def main(folder, sha):
    points, bounds, used = [], [], []
    for part, (job, result) in sorted(latest().items()):
        key = part[:3]
        if key in EXCLUDE or result.get('state') != 'done':
            continue
        csv_uri = [a['uri'] for a in result.get('artifacts', []) if a.get('uri', '').endswith('existence.csv')]
        if not csv_uri:
            continue
        rows = json.load(open(csv_uri[0].replace('file:///', '').replace('existence.csv', 'existence.json')))['rows']
        family = FAMILIES[key[1]]
        dumps = {p['dump'] for br in result.get('branches', []) for p in br.get('points', [])}
        floor = FLOOR.get(key, -1)
        n = 0
        for r in rows:
            if r.get('dump') not in dumps or not r.get('energy') or float(r['v']) < floor:
                continue
            ev = r.get('events') or []
            ev = ';'.join(ev) if isinstance(ev, list) else str(ev)
            points.append([key[0], family, r.get('class', ''), r.get('signature', ''), str(key[2]), r['v'], r['energy'],
                           r.get('free_area', ''), r.get('wetted_area', ''), r.get('pressure', ''), r.get('lambda_min', ''),
                           str(r.get('negative', 0)), str(r.get('neutral', 0)), ev, r.get('run_id', ''), r.get('dump', '')])
            n += 1
        for br in result.get('branches', []):
            for b in br.get('boundaries', []):
                if float(b['v_ok']) < floor:
                    continue
                bounds.append([key[0], family, str(key[2]), b['v_ok'], b['v_fail'], b['cause'], '1' if b.get('terminal') else '0',
                               b.get('from', ''), b.get('to', '')])
        if floor > 0:
            bounds.append([key[0], family, str(key[2]), '1.574', '1.374', 'loop_proximity', '1', 'Plug', ''])
        used.append((part, job, n))
    points, bounds, cut = truncate_jumps(points, bounds)
    for key, (ok, fail, residual) in sorted(cut.items()):
        print('state_jump', key, ok, fail, 'residual E* %.3f' % residual)
    os.makedirs(folder, exist_ok=False)
    side = lambda name: dict(complete=True, design_sha256=sha, table=name,
                             note='Assembled from Task 49 existence_find searches by research/tools/t49_regime_folder.py',
                             sources=[dict(case=list(k), job=j, points=n) for k, j, n in used])
    for name, cols, rows in (('points', POINT_COLS, points), ('boundaries', BOUND_COLS, bounds)):
        open(os.path.join(folder, name + '.csv'), 'w', encoding='utf-8', newline='').write(table(cols, rows))
        json.dump(side(name), open(os.path.join(folder, name + '.csv.json'), 'w'), indent=4)
    for k, j, n in used:
        print(k, j, n)
    print(len(points), 'points', len(bounds), 'boundaries')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
