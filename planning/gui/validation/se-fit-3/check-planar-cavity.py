"""SE-FIT D2: an imported planar cavity against native geometry in the CLI.

usage: check-planar-cavity.py evolver.exe CASE_DIR
CASE_DIR: EVOLVER_PLANAR_CAVITY_EVIDENCE_DIR of `evolver-gui-unit planarCavityStudy`.
The same bubble rises to the lid of a 40 x 30 x 20 mm box read from 12
triangles and of a native flat tank with that floor and lid. Energy, pressure
and volume must agree. Raising the lid 1 mm gives the force on it by virtual
work, which must be the buoyancy, upward, in both. A larger weightless bubble
then presses on the floor, the lid and two sides, against six planes written by hand.
"""
import re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

exe, folder = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
STATE = ('printf "STATE %.15g %.15g %.15g %.15g %.15g\\n", total_energy, body[1].pressure, body[1].volume, '
         'body[1].target, max(vertex, z)')
RISE = ['g 60', 'V 5', 'g 60', 'V 5', 'g 60', 'U', 'g 100', STATE]
still = (folder / 'imported-still.fe').read_text()      # no gravity, a 5 mm start
text = (folder / 'imported.fe').read_text()
LID = r'^constraint 2 nonnegative formula: \(\(0\)\*x\+\(0\)\*y\+\(-1\)\*z-\(-(\S+)\)\) = 0'
SIZE = float(re.search(LID, still, re.M)[1])            # the 20 mm height in model units
LIFT = float(re.search(LID, text, re.M)[1])
HALF = (SIZE, 0.75 * SIZE, SIZE)                        # half width, half depth, height
HAND = {'x+%r' % HALF[0], '%r-x' % HALF[0], 'y+%r' % HALF[1], '%r-y' % HALF[1], 'z', '%r-z' % HALF[2]}
WALLS = ('printf "WALLS %.12g %.12g %.12g %.12g %.12g %.12g\\n", min(vertex, x), max(vertex, x), '
         'min(vertex, y), max(vertex, y), min(vertex, z), max(vertex, z)')


def run(name, commands):
    done = subprocess.run([str(exe), '-x', name + '.fe'], input='\n'.join(commands + ['q', 'q', '']),
                          capture_output=True, text=True, cwd=folder, timeout=100)
    lines = [re.sub(r'^(Enter command: *)+', '', l) for l in done.stdout.splitlines()]
    bad = [l for l in lines + done.stderr.splitlines() if re.search(r'\bERROR|rror:', l)]
    out = {}
    for l in lines:
        for key in ('STATE', 'WALLS'):
            if l.startswith(key + ' '):
                out[key] = [float(x) for x in l.split()[1:]]
    if done.returncode or bad or 'STATE' not in out:
        raise SystemExit('FAIL %s: exit %d %s' % (name, done.returncode, bad[:3]))
    return out


found = re.findall(r'^constraint (\d) nonnegative formula: .*$', text, re.M)
hand = iter(sorted(HAND))
by_hand = re.sub(r'^(constraint \d nonnegative formula: ).*$', lambda m: m[1] + next(hand) + ' = 0', still, flags=re.M)
(folder / 'hand.fe').write_text(by_hand)
GROW = ['g 10']
for v in (0.1, 0.2, 0.3, 0.4, 0.5):
    GROW += ['body[1].target := %r' % (v * 8 * HALF[0] * HALF[1] * HALF[2] / 2), 'g 40', 'V 5', 'u', 'g 40']
GROW += ['V 5', 'u', 'g 150', STATE, WALLS]
jobs = {n: (n, RISE) for n in ('imported', 'native', 'imported-raised', 'native-raised')}
jobs.update({'imported pressed': ('imported-still', GROW), 'hand pressed': ('hand', GROW)})
with ThreadPoolExecutor(6) as pool:
    r = dict(zip(jobs, pool.map(lambda j: run(*j), jobs.values())))
bond = float(re.search(r'^parameter bond_Air = (\S+)', text, re.M)[1])
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('PASS' if ok else 'FAIL', what)


def same(a, b, tolerance, what):
    check(abs(a - b) <= tolerance * max(abs(a), abs(b)), '%s %.12g and %.12g, relative difference %.1e'
          % (what, a, b, abs(a - b) / max(abs(a), abs(b))))


check(len(found) == 6 and bond < 0, 'six inward constraints, the gas is lighter (bond_Air %.6g)' % bond)
i, n = r['imported']['STATE'], r['native']['STATE']
check(abs(i[4] - LIFT) < 1e-7 and abs(n[4] - LIFT) < 1e-7, 'the bubble rests on the lid in both: %.10g, %.10g' % (i[4], n[4]))
for k, what in enumerate(('energy', 'pressure', 'volume')):
    same(i[k], n[k], 1e-6, 'imported and native ' + what)
same(i[2], i[3], 1e-8, 'volume and target')
buoyancy = -bond * i[2]
for name in ('imported', 'native'):
    force = -(r[name + '-raised']['STATE'][0] - r[name]['STATE'][0]) / (0.05 * LIFT)
    same(force, buoyancy, 1e-3, name + ' force on the lid, upward, and buoyancy')
p, h = r['imported pressed'], r['hand pressed']
for k, what in enumerate(('energy', 'pressure', 'volume')):
    same(p['STATE'][k], h['STATE'][k], 1e-6, 'pressed: imported and hand-written ' + what)
w = p['WALLS']
excess = max(-HALF[0] - w[0], w[1] - HALF[0], -HALF[1] - w[2], w[3] - HALF[1], -w[4], w[5] - HALF[2])
on = [abs(a - b) < 1e-7 for a, b in zip(w, (-HALF[0], HALF[0], -HALF[1], HALF[1], 0, HALF[2]))]
check(excess < 1e-7 and sum(on) >= 4, 'pressed: %d walls touched, largest excursion %.1e' % (sum(on), max(excess, 0)))
sys.exit(1 if failed else 0)
