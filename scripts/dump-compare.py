"""Check that two CLI builds, and any number of threads, write the same dumps.

py -3 scripts/dump-compare.py <old CLI> <new CLI> [--numbers 300000]

Every sample in fe/ is refined, evolved and dumped by the old build and by the
new one with -p1 and -p8 (EVOLVER_THREAD_LIMIT=0, so small surfaces use the
threads too), and its elements are listed. A last model holds random numbers of
all sizes in its coordinates. Only the first line of a dump may differ.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import math
import os
from pathlib import Path
import random
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
arg = argparse.ArgumentParser()
arg.add_argument('old')
arg.add_argument('new')
arg.add_argument('--numbers', type=int, default=300000)
arg = arg.parse_args()
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]), EVOLVER_THREAD_LIMIT='0')
work = Path(tempfile.mkdtemp(prefix='evsame'))
WAYS = {'old': (arg.old, '-p1'), 'new': (arg.new, '-p1'), 'threads': (arg.new, '-p8')}
# attributes of each kind, arrays, colors, originals and a wrap that is not allowed
EXTRA = '''define vertex attribute zv real[2][3]
define vertex attribute zi integer
define edge attribute ze real[2]
define edge attribute zt integer[2][2]
define facet attribute zf real
define facet attribute zw vertex_type[3]
define body attribute zb real[2]
set vertex zv[1][2] x/3
set vertex zi id
set edge ze[2] length
set edge zt[2][1] (-id)
set edge color id imod 15
set edge fixed where id imod 7 == 0
set facet zf area
set facet zw[2] 1
set facet color id imod 15
set facet density 1.5 where id imod 5 == 0
set edge[3] wrap 2
dump "a.dmp"
'''
LISTS = '\nlist vertices >> "l.txt"\nlist edges >> "l.txt"\nlist facets >> "l.txt"\nlist bodies >> "l.txt"\n'


def once(model, way, commands):
    d = work/(Path(model).name + '.' + way)
    d.mkdir()
    exe, threads = WAYS[way]
    try:
        p = subprocess.run([str(Path(exe).resolve()), threads, str(model)], input=commands + 'q\nq\n', text=True, cwd=d,
                           env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=100, errors='replace')
        text = p.stdout
    except subprocess.TimeoutExpired:
        text = 'TIMEOUT'
    files = {}
    for name in ('a.dmp', 'l.txt'):
        f = d/name
        files[name] = f.read_bytes().split(b'\n', 1)[-1] if f.exists() else None
    shutil.rmtree(d, ignore_errors=True)
    return files, text


def compare(model, commands):
    seen = {w: once(model, w, commands) for w in WAYS}
    old = seen['old'][0]
    bad = [f'{w} {n}' for w in WAYS for n in old if seen[w][0][n] != old[n]]
    return Path(model).name, len(old['a.dmp'] or b''), bad, seen['old'][1]


def numbers():
    rng = random.Random(643)
    values = [0.0, -0.0, 5e-324, 1e22, 1e16, 1e17, 123456789012345678.0, 0.1, 1/3, 1e-4, 1e-5, 99999.95, 999999.5, 0.5]
    values += [s*math.nextafter(2.0**e, d) for e in range(-140, 70) for d in (0, 2.0**e, math.inf) for s in (1, -1)]
    values += [10.0**e for e in range(-40, 25)]
    while len(values) < arg.numbers:
        x = struct.unpack('d', rng.randbytes(8))[0]
        if math.isfinite(x) and 1e-250 < abs(x) < 1e250 and rng.random() < 0.1:
            values.append(x)
        values.append(rng.uniform(-1, 1)*10.0**rng.randrange(-34, 18))
        values.append(round(rng.uniform(-10, 10), rng.randrange(1, 17)))
    path = work/'numbers.fe'
    with open(path, 'w') as f:
        f.write('string\nspace_dimension 3\nvertices\n')
        for i in range(len(values)//3):
            f.write('%d %r %r %r fixed\n' % (i + 1, *values[3*i:3*i + 3]))
        f.write('edges\n1 1 2\n')
    return path


try:
    models = sorted((root/'fe').glob('*.fe'))
    with ThreadPoolExecutor(6) as pool:
        jobs = [pool.submit(compare, m, 'r\ng 2\n' + EXTRA + 'r\nr\ndump "a.dmp"\n' + LISTS) for m in models]
        jobs.append(pool.submit(compare, numbers(), 'dump "a.dmp"\n'))
        originals = work/'originals.fe'
        originals.write_text('keep_originals\n' + (root/'fe'/'mound.fe').read_text())
        jobs.insert(0, pool.submit(compare, originals, 'r\nr\n' + EXTRA + LISTS))
        rows = [j.result() for j in jobs]
finally:
    shutil.rmtree(work, ignore_errors=True)
failed = [r for r in rows if r[2]]
none = [r[0] for r in rows if not r[1]]
for name, size, bad, text in failed:
    print('FAIL', name, bad)
print('%d models, %d differ, %d wrote no dump: %s; numbers.fe %d bytes, largest sample %d bytes' %
      (len(rows), len(failed), len(none), ' '.join(none), rows[-1][1], max(r[1] for r in rows[:-1])))
sys.exit(bool(failed) or not rows[-1][1])
