"""Compare the assembled Hessian of two engines, number by number.

py -3 scripts/hessian-check.py <old CLI> <new CLI> [--only name,... | --all] [--threads n]

Each quick model of scripts/perf/models.csv, plugr and a few more (--all: every model, 3 minutes) is set up and moved
by one g step. The step has the scale that the old engine finds, but at most 0.01: engines may choose another scale or
correct the volume of a long step once more, and then the matrices would belong to different surfaces.
The matrix, the constraint gradients and the right hand side are dumped from hessian_menu. This is
done with hessian_normal on and off (one and up to three free directions), before and after convert_to_quantities.
Models without a Hessian must give the same error message in both engines.

Numbers may differ by 1e-13 of the largest number in their row or column of the matrix. Rows in which everything
cancels, as for motion inside a flat film, hold only roundoff: a row counts as at least 1% of the largest number.
Constraint gradients are compared with the largest one of the constraint, the right hand side with its largest number.
A number that is left out counts as zero. With --threads the new engine runs with
-pN and the old one with -p1, since threads must give the digits of one thread.
Exit code 1 if anything differs.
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
LIMIT = 1e-13
MORE = [  # name, datafile, options, setup: elements and methods that the benchmark models lack
    ('cat', 'fe/cat.fe', '', 'r 3'),
    ('twointor0', 'fe/twointor.fe', '', ''),
    ('phelanc', 'fe/phelanc.fe', '', 'r'),
    ('tgrid', 'fe/flower.fe', '', ''),
    ('quadq', 'fe/quad.fe', '-q', 'r 3'),
    ('lagrange3', 'fe/cube.fe', '', 'r; lagrange 3'),
    ('sqcube', 'fe/sqcube.fe', '', 'r 2'),
    ('ringblob', 'fe/ringblob.fe', '', 'r'),
]


def run(exe, options, datafile, commands, folder):
    folder.mkdir()
    env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(ROOT/'fe'), str(ROOT/'doc')]))
    try:
        done = subprocess.run([exe, '-x', *options, str(ROOT/datafile)], input=commands, text=True, cwd=folder, env=env,
                              capture_output=True, timeout=100, errors='replace')
    except subprocess.TimeoutExpired:
        return 'took longer than 100 s'
    text = done.stdout + done.stderr
    error = re.search(r'^.*ERROR.*$', text, re.M)
    if error:
        return error[0].strip()
    return '' if done.returncode == 0 else f'exit code {done.returncode}'


def matrix(folder):
    """rows, constraints, {(row, column): number}, {(constraint, row): number}, right hand side"""
    with open(folder/'h.txt', encoding='ascii') as file:
        head = [int(next(file).split()[0]) for _ in range(6)]
        rows, metric, constraints = head[1], head[3], head[5]
        entries, gradients = {}, {}
        skip = rows  # one line per row: position and free direction
        lines = [line.split() for line in file]
    lines = lines[skip:]
    count = head[2]
    for i, j, x in lines[:count]:
        entries[int(i), int(j)] = float(x)
    for i, j, x in lines[count + (head[4] if metric else 0):]:
        gradients[int(i), int(j)] = float(x)
    with open(folder/'d_rhs.dat', encoding='ascii') as file:
        rhs = [float(x) for x in file]
    return rows, constraints, entries, gradients, rhs


def compare(old, new):
    """The largest difference as a part of its limit, or a text."""
    if old[:2] != new[:2] or len(old[4]) != len(new[4]):
        return f'sizes {old[:2]} and {new[:2]}'
    size = {}
    for (i, j), x in old[2].items():
        size[i] = max(size.get(i, 0), abs(x))
        size[j] = max(size.get(j, 0), abs(x))
    worst = 0.0
    least = 0.01*max(size.values(), default=0)
    for key in old[2].keys() | new[2].keys():
        a, b = old[2].get(key, 0.0), new[2].get(key, 0.0)
        scale = max(size.get(key[0], 0), size.get(key[1], 0), least)
        if a != b:
            worst = max(worst, abs(a - b)/(LIMIT*scale) if scale else float('inf'))
    size = {}
    for (i, j), x in old[3].items():
        size[i] = max(size.get(i, 0), abs(x))
    for key in old[3].keys() | new[3].keys():
        a, b = old[3].get(key, 0.0), new[3].get(key, 0.0)
        if a != b:
            worst = max(worst, abs(a - b)/(LIMIT*size[key[0]]) if size.get(key[0]) else float('inf'))
    scale = max(map(abs, old[4]), default=0)
    for a, b in zip(old[4], new[4]):
        worst = max(worst, abs(a - b)/(LIMIT*scale + 1.1e-15))
    return worst if worst == worst else 'not a number'


def check(args):
    name, datafile, options, setup, normal, convert, threads, old, new, work = args
    start = [setup or '//', 'convert_to_quantities' if convert else '//']
    title = f'{name:12} normal {normal:3} {"quantities" if convert else "":10}'
    folder = work/f'{name}-{normal}-{convert}'
    folder.mkdir()
    options = options.split()
    find = [*start, 'g 1', 'printf "%.17g\\n",scale >> "scale.txt"', 'q', 'q', '']
    run(old, [*options, '-p1'], datafile, '\n'.join(find), folder/'step')
    step = folder/'step'/'scale.txt'
    step = f'm {min(float(step.read_text()), 0.01)!r}' if step.exists() else '//'  # else the runs below show the error
    commands = '\n'.join([*start, step, 'g 1', 'sparse_constraints off', f'hessian_normal {normal}', 'hessian_menu',
                          '1', '8', 'h.txt', '2', 'D', 'd', 'q', 'q', 'q', ''])
    errors = [run(old, [*options, '-p1'], datafile, commands, folder/'old'),
              run(new, [*options, f'-p{threads}'], datafile, commands, folder/'new')]
    if errors[0] or errors[1]:
        same = errors[0] == errors[1] and errors[0].startswith('ERROR')
        return same, f'{title} {"both: " + errors[0] if same else " | ".join(errors)}', False
    a, b = matrix(folder/'old'), matrix(folder/'new')
    result = compare(a, b)
    for part in ('old', 'new'):
        for file in (folder/part).iterdir():
            file.unlink()
    good = isinstance(result, float) and result <= 1
    text = f'{LIMIT*result:.1e}' if isinstance(result, float) else result
    return good, f'{title} {a[0]:6} rows {len(a[2]):7} numbers {a[1]:3} constraints  difference {text}', True


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('old')
    parser.add_argument('new')
    parser.add_argument('--only', default='')
    parser.add_argument('--threads', type=int, default=1, help='of the new CLI; the old one has 1')
    parser.add_argument('--all', action='store_true')
    options = parser.parse_args()
    with open(ROOT/'scripts/perf/models.csv', encoding='utf-8') as file:
        rows = list(csv.DictReader(line for line in file if line.strip() and line[0] != '#'))
    models = [(r['name'], r['datafile'], r['options'], r['setup']) for r in rows]
    models += [m for m in MORE if (ROOT/m[1]).exists()]
    large = {r['name'] for r in rows if r['quick'] != 'yes'} - {'plugr'}
    only = set(filter(None, options.only.split(',')))
    if only - {m[0] for m in models}:
        raise SystemExit(f'No such model: {", ".join(sorted(only - {m[0] for m in models}))}')
    old, new = (str(Path(e).resolve(strict=True)) for e in (options.old, options.new))
    with tempfile.TemporaryDirectory(prefix='evhess') as work:
        jobs = [(*m, normal, convert, options.threads, old, new, Path(work)) for m in models
                if (m[0] in only if only else options.all or m[0] not in large) for normal in ('on', 'off') for convert in (0, 1)]
        with ThreadPoolExecutor(8) as pool:
            results = list(pool.map(check, jobs))
    for good, text, _ in results:
        print('  ' if good else 'X ', text)
    bad = sum(not r[0] for r in results)
    print(f'{len(results)} cases, {sum(r[2] for r in results)} with a matrix, {bad} differ')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
