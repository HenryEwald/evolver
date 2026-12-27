"""Seconds spent in iterations by thread count, for the models in models.csv and for small meshes.

usage: py -3 scripts/perf/threads.py <evolver.exe> [--only a,b | --small | --models] [--threads 1,2,4,8,16] [--runs 5]
                                     [--base <evolver.exe>] [--phases]

Times come from the phase timer (EVOLVER_PERF, phase ITERATE), so startup, reading and refining do not count.
Each number is the least of the runs, which go through all thread counts in turn. Run it alone.
The small meshes with 3 runs, and the models with 1, take about a minute.
EVOLVER_THREAD_LIMIT=0 shows what threads would cost below the limits of threads_choose() (runs.c).
--base also runs another executable, and gives its times in a second line.
--phases prints the phases of the fastest run by their own seconds, for the first and last thread count.
Exit code 1 if a run fails, or if any thread count is more than 10% and 1 ms slower than one thread.
"""
import argparse, csv, os, re, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# name, datafile, options, setup, work
SMALL = [
    ('cube-r0', 'fe/cube.fe', '', '', 'g 3000'), ('cube-r1', 'fe/cube.fe', '', 'r', 'g 2000'),
    ('cube-r2', 'fe/cube.fe', '', 'r 2', 'g 1000'), ('cube-r3', 'fe/cube.fe', '', 'r 3', 'g 400'),
    ('cube-r4', 'fe/cube.fe', '', 'r 4', 'g 100'), ('cubeq-r2', 'fe/cube.fe', '-q', 'r 2', 'g 1000'),
    ('cubeq-r3', 'fe/cube.fe', '-q', 'r 3', 'g 300'), ('mound-r1', 'fe/mound.fe', '', 'r', 'g 2000'),
    ('mound-r2', 'fe/mound.fe', '', 'r 2', 'g 1000'), ('mound-r3', 'fe/mound.fe', '', 'r 3', 'g 400'),
    ('column-r2', 'fe/column.fe', '-q', 'r 2', 'g 500'), ('column-r3', 'fe/column.fe', '-q', 'r 3', 'g 200'),
    ('twointor-r1', 'fe/twointor.fe', '', 'r', 'g 1000'), ('twointor-r2', 'fe/twointor.fe', '', 'r 2', 'g 500'),
    ('knotty-r3', 'fe/knotty.fe', '', 'r 3', 'g 40'),
    ('quad-r2', 'fe/quad.fe', '', 'r 2', 'g 1000'), ('knotty-r0', 'fe/knotty.fe', '', '', 'g 500'),
    ('knotty-r2', 'fe/knotty.fe', '', 'r 2', 'g 100'), ('simplex3-r1', 'fe/simplex3.fe', '', 'r', 'g 300'),
]


def models():
    lines = [l for l in open(ROOT/'scripts/perf/models.csv', newline='') if l.strip() and l[0] != '#']
    return [(r['name'], r['datafile'], r['options'], r['setup'], r['work']) for r in csv.DictReader(lines)]


def run(exe, case, p, out):
    name, file, options, setup, work = case
    if out.exists(): out.unlink()
    text = '\n'.join(c for c in [setup, 'printf "mesh %d %d %d\\n",vertex_count,edge_count,facet_count', work, 'q', 'q', ''] if c)+'\n'
    r = subprocess.run([exe, '-x', *options.split(), f'-p{p}', file], input=text, text=True, capture_output=True, cwd=ROOT,
                       env=dict(os.environ, EVOLVERPATH='fe;doc' if os.name == 'nt' else 'fe:doc', EVOLVER_PERF=str(out)))
    if r.returncode or not out.exists():
        sys.exit(f'{name} -p{p} failed with exit code {r.returncode}: {(r.stdout+r.stderr)[-400:]}')
    phases = {m[1]: (float(m[2]), int(m[3]), float(m[4]))
              for m in re.finditer(r'phase (\S+) seconds (\S+) calls (\d+) self (\S+)', out.read_text())}
    mesh = re.search(r'mesh (\d+) (\d+) (\d+)', r.stdout)
    return phases, tuple(map(int, mesh.groups())) if mesh else (0, 0, 0)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('exe'); a.add_argument('--base'); a.add_argument('--only'); a.add_argument('--small', action='store_true')
    a.add_argument('--models', action='store_true'); a.add_argument('--threads', default='1,2,4,8,16')
    a.add_argument('--runs', type=int, default=5); a.add_argument('--phases', action='store_true')
    a = a.parse_args()
    threads = [int(p) for p in a.threads.split(',')]
    if threads[0] != 1: sys.exit('--threads must start with 1')
    cases = (models() if not a.small else [])+(SMALL if not a.models else [])
    if a.only: cases = [c for c in models()+SMALL if c[0] in a.only.split(',')]
    exes = [os.path.abspath(e) for e in (a.exe, a.base) if e]
    out = Path(tempfile.mkdtemp())/'perf.txt'
    slower = []
    print(f'{"model":<12}{"vertices":>9}{"facets":>8}'+f'{"p1 s":>9}'+''.join(f'{"p%d" % p:>7}' for p in threads[1:])+
          '   (times as fast as p1)')
    for case in cases:
        best = {}
        for _ in range(a.runs):
            for p in threads:
                for e in exes:
                    phases, mesh = run(e, case, p, out)
                    if (e, p) not in best or phases['ITERATE'][0] < best[e, p]['ITERATE'][0]: best[e, p] = phases
        for e in exes:
            one = best[e, 1]['ITERATE'][0]
            t = {p: best[e, p]['ITERATE'][0] for p in threads}
            print(f'{case[0] if e == exes[0] else "  base":<12}{mesh[0]:>9}{mesh[2]:>8}{one:9.4f}'+
                  ''.join(f'{one/t[p]:7.2f}' for p in threads[1:]), flush=True)
            if e == exes[0]:
                slower += [f'{case[0]} p{p} {t[p]/one:.2f}' for p in threads if t[p] > 1.10*one and t[p] > one+0.001]
        if a.phases:
            for p in (threads[0], threads[-1]):
                own = sorted(((v[2], k) for k, v in best[exes[0], p].items() if v[2] > 0), reverse=True)[:8]
                print(f'    p{p}: '+', '.join(f'{k} {s:.4f}' for s, k in own))
    print('slower than one thread: '+('; '.join(slower) or 'none'))
    return 1 if slower else 0


if __name__ == '__main__':
    sys.exit(main())
