"""SE-FIT D1: runs the tank family cases that the unit suite exports in the CLI.

usage: check-tank-family.py evolver.exe CASE_DIR
CASE_DIR: EVOLVER_TANK_FAMILY_EVIDENCE_DIR of `evolver-gui-unit tankFamilyModel`.
Every case keeps a positive body volume at its target. Three starts then grow
until they press on the ring or an end; no vertex may be inside the baffle or
outside the wall and no edge may cross the ring.
"""
import re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

exe, folder = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
R, HALF, APEX, OPENING, RING_Z, HALF_T = 1, 0.6, 1.2, 0.6, -0.25, 0.025   # dimensionless defaults
VOLUME = 'printf "VOL %.15g %.15g\\n", body[1].volume, body[1].target'
GROW = {"bubble-in-the-opening": (0.4, 0.6, 0.8, 1.0), "interior-bubble": (0.6, 1.2, 1.7, 2.1), "lower-bubble": (0.6, 1.0)}
MEASURE = [
    'ring := 1e9', 'wall := 1e9',
    'foreach vertex vv do { local rr; local hh; rr := sqrt(vv.x^2+vv.y^2); hh := abs(vv.z-(%g)); '
    'ring := minimum(ring, maximum(hh, sqrt(hh^2+minimum(0,minimum(rr-%g,%g-rr))^2))); }' % (RING_Z, OPENING, R),
    'foreach vertex vv do { local ss; ss := maximum(0, abs(vv.z)-%g)/%g; '
    'wall := minimum(wall, 1-vv.x^2-vv.y^2-ss^2); }' % (HALF, APEX - HALF),
    'printf "RING %.12g WALL %.12g ONRING %d ONWALL %d\\n", ring, wall, sum(vertex, hit_constraint 2), sum(vertex, hit_constraint 1)',
    'fluid_obstacle_check()']


def run(name, commands):
    done = subprocess.run([str(exe), '-x', name + '.fe'], input='\n'.join(commands + ['q', 'q', '']),
                          capture_output=True, text=True, cwd=folder, timeout=110)
    lines = [re.sub(r'^(Enter command: *)+', '', l) for l in done.stdout.splitlines() if not l.startswith('more>')]
    bad = [l for l in lines + done.stderr.splitlines() if re.search(r'\bERROR|rror:', l)]
    return done.returncode, lines, bad


def volumes(name):
    code, lines, bad = run(name, [VOLUME, 'g 20', 'r', 'g 20', VOLUME])
    v = [tuple(map(float, l.split()[1:])) for l in lines if l.startswith('VOL')]
    ok = code == 0 and not bad and len(v) == 2 and v[0][0] > 0 and abs(v[1][0] - v[1][1]) <= 1e-9 * v[1][1]
    return ok, '%s: start volume %.6g, solved %.12g, target %.12g %s' % ((name, v[0][0]) + v[1] + (bad[:1] or "",)) if len(v) == 2 else name + ' ' + str(bad[:2])


def press(name):
    commands = ['g 10', 'fluid_obstacle_refine()', 'fluid_relax(100)']
    for v in GROW[name]:
        commands += ['body[1].target := %g' % v, 'g 20', 'fluid_obstacle_refine()', 'V 3', 'g 30', 'fluid_obstacle_refine()', 'g 20']
    code, lines, bad = run(name, commands + ['fluid_obstacle_refine()', 'fluid_relax(200)', 'g 5'] + MEASURE)
    m = next((l.split() for l in lines if l.startswith('RING')), None)
    crossings = [l for l in lines if l.startswith('fluid_report obstacle_crossings')]
    if not m or not crossings:
        return False, name + ' pressed: no result ' + str(bad[:2])
    ring, wall, on_ring, on_wall = float(m[1]), float(m[3]), int(m[5]), int(m[7])
    ok = code == 0 and not bad and ring >= HALF_T - 1e-7 and wall >= -1e-7 and on_ring + on_wall > 0 and ' 0 deepest' in crossings[-1]
    return ok, '%s pressed: ring residual %.2g, wall residual %.2g, vertices on ring %d, on wall %d, %s' % (
        name, ring - HALF_T, wall, on_ring, on_wall, crossings[-1][13:])


jobs = [(volumes, p.stem) for p in sorted(folder.glob('*.fe'))] + [(press, n) for n in GROW]
with ThreadPoolExecutor(6) as pool:
    results = list(pool.map(lambda job: job[0](job[1]), jobs))
for ok, text in results:
    print('PASS' if ok else 'FAIL', text)
sys.exit(0 if len(results) == 14 and all(ok for ok, _ in results) else 1)
