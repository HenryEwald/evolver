"""Check that Hessians that reuse the pattern of the last one give the same bits as those that do not.

py -3 scripts/hess-reuse-check.py <evolver CLI> [--all] [--only name,...] [--base <other CLI>]

Each case runs with EVOLVER_HESS_REUSE=off, on and check. The output with 17 digits and the dump must be the same bytes,
check mode must raise no error (8782), and the counters of EVOLVER_PERF must show whether anything was reused. The cases are
solve on the benchmark models of scripts/perf/models.csv (12 steps; --all: to the end, and 3 steps of the large ones), drops
that reach and leave a one-sided wall, and commands that change the mesh, constraints, quantities or solver between two Hessians.
--base compares with another executable, too. Exit code 1 if anything differs.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
os.environ.setdefault('EVOLVER_THREAD_LIMIT', '0')  # threads on small meshes, too

ROOT = Path(__file__).resolve().parents[1]
SHOW = 'printf "energy %.17g\\n",total_energy; foreach body reuse_b do printf "%.17g %.17g\\n",reuse_b.volume,reuse_b.pressure'
COUNTERS = 'HESS_BLOCKS_KEPT', 'HESS_PLACES_KEPT', 'HESS_ORDER_KEPT'

DROP = '''string
space_dimension 2
%s
constraint 1 nonnegative
formula: y = 0
vertices
1 0 %g constraint 1
2 1 %g constraint 1
3 1 %g constraint 1
4 0 %g constraint 1
edges
1 1 2 constraint 1
2 2 3 constraint 1
3 3 4 constraint 1
4 4 1 constraint 1
faces
1 1 2 3 4
bodies
1 1 volume 1 density %g
'''
SITTING = DROP % ('gravity_constant 1', 0, 0, 1, 1, 3)
ON_WALL = DROP % ('', 0, 0, 1, 1, 0)
ABOVE = DROP % ('gravity_constant 1', .2, .2, 1.2, 1.2, 3)
TOUCH = 'print sum(vertex,hit_constraint 1)'

CUBE, MOUND, FILM = 'fe/cube.fe', 'fe/mound.fe', 'fe/cat.fe'
# name, datafile or text, options, commands, counters that must not be 0
CHANGES = [
    ('leaves', ON_WALL, '', f'hessian_normal off; r 2; {TOUCH}; solve; {TOUCH}', 3),
    ('stays', SITTING, '', f'hessian_normal off; r 2; {TOUCH}; solve; {TOUCH}', 3),
    ('falls', ABOVE, '', f'hessian_normal off; r 2; {TOUCH}; solve; {TOUCH}', 3),
    ('falls-normal', ABOVE, '', f'r 3; {TOUCH}; solve; {TOUCH}', 3),
    ('lets-go', SITTING, '', f'hessian_normal off; r 2; solve; {TOUCH}; gravity off; solve; {TOUCH}; gravity on; solve; {TOUCH}', 3),
    ('hessians', CUBE, '', 'r 3; g 5; hessian; hessian; hessian; hessian', 3),
    ('three-ways', CUBE, '', 'r 2; g 5; hessian_normal off; hessian; hessian; hessian', 0),
    ('switch-normal', MOUND, '', 'r 2; g 5; hessian; hessian; hessian_normal off; hessian; hessian; hessian_normal on; hessian; hessian', 0),
    ('fix-vertices', CUBE, '', 'r 3; g 5; hessian; hessian; fix vertex where id < 20; hessian; hessian; hessian; unfix vertex; '
     'hessian; hessian; hessian', 3),
    ('refine', MOUND, '', 'r 2; g 5; hessian; hessian; hessian; r; g 5; hessian; hessian; hessian; u; V; hessian; hessian; hessian', 3),
    ('edge-swap', CUBE, '', 'r 3; g 5; hessian; hessian; hessian; refine edge where id < 4; hessian; hessian; hessian', 3),
    ('volume-free', CUBE, '', 'r 3; g 5; hessian; hessian; hessian; unset body target; hessian; hessian; hessian', 3),
    ('conversion', CUBE, '', 'r 3; g 5; hessian; hessian; hessian; convert_to_quantities; hessian; hessian; hessian', 3),
    ('eigenvalues', CUBE, '', 'r 3; g 5; hessian; hessian; hessian; eigenprobe 1; eigenprobe 2.5; ritz(0,4); lanczos(0,4)', 3),
    ('linear-metric', CUBE, '', 'r 3; g 5; linear_metric; hessian; hessian; hessian; eigenprobe 1; ritz(0,4); eigenprobe 2', 0),
    ('star-metric', CUBE, '', 'r 3; g 5; metric_conversion; hessian; hessian; eigenprobe 1; eigenprobe 2', 0),
    ('seek', CUBE, '', 'r 3; g 2; hessian_seek; hessian_seek; hessian_seek', 3),
    ('saddle', CUBE, '', 'r 3; g 5; saddle; saddle; hessian; hessian', 0),
    ('bunch-kaufman', CUBE, '', 'r 3; g 5; bunch_kaufman on; hessian; hessian; hessian; bunch_kaufman off; hessian', 3),
    ('ysmp', CUBE, '', 'r 3; g 5; ysmp on; hessian; hessian; hessian; ysmp off; hessian; hessian', 0),
    ('mindeg-margin', CUBE, '', 'r 3; g 5; hessian; hessian; hessian; mindeg_margin := 5; hessian; hessian', 3),
    ('augmented', CUBE, '', 'r 3; g 5; hessian; hessian; augmented_hessian on; hessian; hessian; hessian; '
     'augmented_hessian off; hessian; hessian', 3),
    ('dense-constraints', CUBE, '', 'r 3; g 5; sparse_constraints off; hessian; hessian; hessian; sparse_constraints on; hessian', 3),
    ('messages', CUBE, '', 'r 2; g 5; hessian_quiet off; hessian; hessian; hessian', 3),
    ('threads-between', CUBE, '-p2', 'r 3; g 5; hessian; hessian; hessian', 0),
    ('numeric', FILM, '', 'r 1; g 5; hessian_diff on; hessian; hessian; hessian_diff off; hessian; hessian', 0),
    ('quadratic', CUBE, '', 'r 2; quadratic; g 5; hessian; hessian; hessian', 0),
    ('lagrange', CUBE, '', 'r; lagrange 3; g 3; hessian; hessian; hessian', 0),
    ('catenoid', FILM, '', 'r 3; g 10; hessian; hessian; hessian; solve', 0),
    ('knot', 'fe/knotty.fe', '', 'r 2; g 5; hessian; hessian; hessian', 0),
    ('reload', CUBE, '', 'r 3; g 5; hessian; hessian; hessian; replace_load datafilename; r 3; g 5; hessian; hessian; hessian', 3),
]


def models(everything, large):
    with open(ROOT/'scripts/perf/models.csv', encoding='utf-8') as file:
        rows = list(csv.DictReader(line for line in file if line.strip() and line[0] != '#'))
    for row in rows:
        quick = row['quick'] == 'yes'
        if quick or large:
            yield (f'solve-{row["name"]}', row['datafile'], row['options'],
                   f'{row["setup"] or "g 3"}; solve{" 3" if not quick else "" if everything else " 12"}', 0)


def run(job):
    exe, mode, case, folder = job
    name, model, options, commands, _ = case
    folder = folder/f'{name}-{mode}'
    folder.mkdir()
    if '\n' in model:
        (folder/'model.fe').write_text(model, encoding='ascii')
        model = 'model.fe'
    else:
        model = str(ROOT/model)
    env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(ROOT/'fe'), str(ROOT/'doc')]),
               EVOLVER_HESS_REUSE='on' if mode == 'base' else mode, EVOLVER_PERF='perf.txt')
    lines = commands.split('; ')
    text = '\n'.join([*lines, SHOW, 'dump "end.dmp"', 'q', 'q', ''])
    try:
        done = subprocess.run([exe, *(options.split() if '-p' in options else ['-p1', *options.split()]), model], input=text,
                              text=True, cwd=folder, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300,
                              errors='replace')
    except subprocess.TimeoutExpired:
        return 'took longer than 300 s', '', {}
    out = done.stdout
    dump = (folder/'end.dmp').read_text(errors='replace') if (folder/'end.dmp').exists() else ''
    perf = (folder/'perf.txt').read_text() if (folder/'perf.txt').exists() else ''
    counts = {c: int(m[1]) if (m := re.search(rf'counter {c} (\d+)', perf)) else 0 for c in COUNTERS}
    return out if done.returncode == 0 else f'{out}\nexit code {done.returncode}', dump, counts


def judge(case, results):
    """problems, note"""
    off = results['off']
    problems = []
    if '-p2' in case[2]:  # threads add in another order each time
        if '8782' in results['check'][0]:
            problems.append('check mode found a difference')
    else:
        for mode, result in results.items():
            clean = [re.sub(r'(?m)^(YSMP|New) allocation.*$|^.*Total data memory.*$', '', r[0]) for r in (off, result)]
            if clean[0] != clean[1]:
                a, b = (c.split('\n') for c in clean)
                k = next((k for k, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
                problems.append(f'{mode}: line {k + 1} is {b[k] if k < len(b) else "missing"!r}, '
                                f'without reuse {a[k] if k < len(a) else "missing"!r}')
            elif off[1] != result[1]:
                problems.append(f'{mode}: another dump')
    if any(off[2].values()):
        problems.append('reuse although it is off')
    used = [results['on'][2][c] for c in COUNTERS]
    if results['check'][2] != results['on'][2]:
        problems.append('check mode reused something else')
    if sum(u > 0 for u in used) < case[4]:
        problems.append(f'too little reuse: {used}')
    errors = re.findall(r'ERROR[^\n]*', off[0])
    note = 'blocks %d, places %d, orders %d' % tuple(used)
    if errors:
        note += f'; all modes: {errors[0][:70]}'
    return problems, note


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('exe')
    parser.add_argument('--base')
    parser.add_argument('--only', default='')
    parser.add_argument('--all', action='store_true')
    options = parser.parse_args()
    exe = str(Path(options.exe).resolve(strict=True))
    only = set(filter(None, options.only.split(',')))
    cases = [c for c in [*models(options.all, options.all or only), *CHANGES] if not only or c[0] in only]
    if only - {c[0] for c in cases}:
        raise SystemExit(f'No such case: {", ".join(sorted(only - {c[0] for c in cases}))}')
    modes = [('off', exe), ('on', exe), ('check', exe)]
    if options.base:
        modes.append(('base', str(Path(options.base).resolve(strict=True))))
    with tempfile.TemporaryDirectory(prefix='evreuse') as work:
        jobs = [(program, mode, case, Path(work)) for case in cases for mode, program in modes]
        # start the large models first, so that none runs alone at the end
        order = sorted(range(len(jobs)), key=lambda k: not re.search(r'solve-\w+$', jobs[k][2][0]) or 'solve 3' not in jobs[k][2][3])
        with ThreadPoolExecutor(8) as pool:
            done = dict(zip(order, pool.map(run, [jobs[k] for k in order])))
    bad = 0
    for i, case in enumerate(cases):
        results = {mode: done[i*len(modes) + k] for k, (mode, _) in enumerate(modes)}
        problems, note = judge(case, results)
        bad += bool(problems)
        print(f'{"X " if problems else "  "} {case[0]:18} {note}')
        for problem in problems:
            print(f'      {problem}')
    print(f'{len(cases) - bad} of {len(cases)} cases pass')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
