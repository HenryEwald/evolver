"""Check that deleting edges leaves a consistent mesh.

py -3 scripts/edge-delete-check.py <evolver CLI>

Deletes the edges of samples and fluid templates at once, one by one and at random, then runs the
engine's own check C. No internal error may appear. Takes about 5 seconds.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
bad = re.compile(r'(?:ERROR|WARNING) (?:1311|1313|1344|1374|1375|1376|1919|2198|2480)\b.*|Internal error.*|Bad chain.*|'
                 r'.*bad facet list.*|.*has no edges.*|.*disagrees with.*|.*facetedges out of.*')

# Each prints "Edges deleted", so a run that never deletes cannot pass.
plans = {
    'at once': ['delete edges', 'recalc', 'C', 'delete edges', 'C'],
    'one by one': ['for ( nn := 1 ; nn <= 400 ; nn++ ) { delete edges where id == nn; }', 'C', 'delete edges', 'C'],
    'short first': ['delete edges where length < 0.3', 'C', 'delete edges', 'C'],
    'random': ['random_seed := 7', *['delete edges where random < 0.2', 'C']*4, 'delete edges', 'C'],
}
files = [root/'fe'/f for f in ('cube.fe', 'mound.fe', 'quad.fe')] + sorted((root/'gui/fluid/templates').glob('*.fe'))


def run(job):
    file, plan = job
    try:
        out = subprocess.run([exe, '-p1', str(file)], input='\n'.join([*plans[plan], 'q', 'q', '']), text=True, env=env,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30, errors='replace').stdout
    except subprocess.TimeoutExpired:
        return job, 'timeout'
    found = bad.search(out)
    if found:
        return job, found[0][:120]
    if 'Edges deleted: ' not in out or out.count('Checks completed.') != plans[plan].count('C'):
        return job, 'did not run to the end: ' + out[-200:]
    return job, ''


jobs = [(f, p) for f in files for p in plans]
with ThreadPoolExecutor(8) as pool:
    results = list(pool.map(run, jobs))
for (file, plan), why in results:
    if why:
        print('FAIL', file.name, plan + ':', why)
good = sum(not why for _, why in results)
print(f'{good} of {len(results)} checks pass')
sys.exit(good != len(results))
