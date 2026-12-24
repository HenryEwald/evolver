"""SE-FIT D3: steady spin datafiles against independent physics in the CLI.

usage: check-spin.py evolver.exe CASE_DIR
CASE_DIR: EVOLVER_SPIN_EVIDENCE_DIR of `evolver-gui-unit steadySpinStudy`.
All expected values come from the SI inputs below, not from the datafile.
  work     a bubble moved sideways at constant height: work / volume is the
           pressure difference (1/2) rho omega^2 (r2^2 - r1^2)
  walls    a half-full tank, tilted and translated axis: the energy with wall
           terms equals the energy of the closed mesh
  bubble   a weightless bubble moves to the translated axis; its shape and
           pressure follow the axisymmetric Young-Laplace equation
  liquid   liquid under gravity, axis off centre: surface curvature against
           r^2 and height gives (1/2) rho omega^2 and rho g
Forward and reverse spin are both solved.
"""
import math, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np

exe, folder = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
RHO, SIGMA, G = 1000.0, 0.0728, 9.80665
MESH = ['foreach vertex vv do printf "V %d %.15g %.15g %.15g\\n", vv.id, vv.x, vv.y, vv.z',
        'foreach facet ff do printf "F %d %d %d\\n", ff.vertex[1].id, ff.vertex[2].id, ff.vertex[3].id']
STATE = ['printf "STATE %.15g %.15g %.15g\\n", total_energy, body[1].volume, body[1].pressure']
failed = 0


def text(name):
    return (folder / (name + '.fe')).read_text(encoding='utf8')


def scales(name):
    return [float(x) for x in re.search(r'CHECK L0 (\S+) SIGMA0 (\S+) CONSTANT (\S+)', text(name)).groups()]


def bond(name):
    m = re.search(r'^parameter (spinbond_\S+) = (\S+)', text(name), re.M)
    return m[1], float(m[2])


def run(name, commands):
    done = subprocess.run([str(exe), '-x', name + '.fe'], input='\n'.join(commands + ['q', 'q', '']),
                          capture_output=True, text=True, cwd=folder, timeout=280)
    lines = [re.sub(r'^(Enter command: *)+', '', l) for l in done.stdout.splitlines()]
    bad = [l for l in lines + done.stderr.splitlines() if re.search(r'\bERROR|rror:', l)]
    if done.returncode or bad or 'syntax error' in done.stdout:
        raise SystemExit('FAIL %s: exit %d %s' % (name, done.returncode, bad[:3] or lines[-2:]))
    out = {'STATE': [], 'SUM': [], 'V': {}, 'F': []}
    for l in lines:
        w = l.split()
        if not w:
            continue
        if w[0] in ('STATE', 'SUM'):
            out[w[0]].append([float(x) for x in w[1:]])
        elif w[0] == 'V' and len(w) == 5:
            out['V'][int(w[1])] = np.array([float(x) for x in w[2:]])
        elif w[0] == 'F' and len(w) == 4:
            out['F'].append([int(x) for x in w[1:]])
    return out


def check(what, value, expected, tolerance, unit=''):
    global failed
    error = abs(value - expected) / (abs(expected) or 1)
    ok = error <= tolerance
    failed += not ok
    print('%s %s: %.8g against %.8g %s, relative error %.2g (limit %.2g)' % ('PASS' if ok else 'FAIL', what, value, expected, unit, error, tolerance))


def centroid(out):
    """of the enclosed volume, from the triangles"""
    p = np.array([[out['V'][i] for i in t] for t in out['F']])
    v = np.einsum('ij,ij->i', p[:, 0], np.cross(p[:, 1], p[:, 2]))
    return (p.sum(1) * v[:, None]).sum(0) / 4 / v.sum()


def curvature(out):
    """k1 + k2 at the interior vertices, positive for a sphere seen from outside; mixed Voronoi areas."""
    gradient, area, uses = {}, {}, {}
    for t in out['F']:
        p = [out['V'][i] for i in t]
        cot = []
        for k in range(3):
            a, b = p[(k + 1) % 3] - p[k], p[(k + 2) % 3] - p[k]
            cot.append(a.dot(b) / np.linalg.norm(np.cross(a, b)))
        normal = np.cross(p[1] - p[0], p[2] - p[0])
        full = np.linalg.norm(normal) / 2
        for k in range(3):
            i, j, l = t[k], (k + 1) % 3, (k + 2) % 3
            part = full / (2 if cot[k] < 0 else 4) if min(cot) < 0 else \
                (cot[l] * (p[k] - p[j]).dot(p[k] - p[j]) + cot[j] * (p[k] - p[l]).dot(p[k] - p[l])) / 8
            g, n = gradient.setdefault(i, [np.zeros(3), np.zeros(3)])
            g += (cot[l] * (p[k] - p[j]) + cot[j] * (p[k] - p[l])) / 2
            n += normal
            area[i] = area.get(i, 0) + part
            edge = tuple(sorted((t[k], t[j])))
            uses[edge] = uses.get(edge, 0) + 1
    rim = {i for e, n in uses.items() if n == 1 for i in e}
    return {i: math.copysign(np.linalg.norm(g) / area[i], g.dot(n)) for i, (g, n) in gradient.items() if i not in rim}


def spinning_bubble(volume, omega):
    """r_max, half length and pressure on the axis from Young-Laplace, by RK4 and bisection on the pole curvature."""
    def profile(b, p0):
        # psi: slope angle from the pole; sigma (dpsi/ds + sin(psi)/r) = p0 - (1/2) rho omega^2 r^2
        h = 2e-3 / b
        def f(y):
            r, z, psi, v = y
            k = b if r < 1e-12 else math.sin(psi) / r
            return np.array([math.cos(psi), math.sin(psi), (p0 - RHO * omega ** 2 * r * r / 2) / SIGMA - k, math.pi * r * r * math.sin(psi)])
        y = np.zeros(4)
        while y[2] < math.pi / 2:
            a = f(y); c = f(y + h / 2 * a); d = f(y + h / 2 * c); e = f(y + h * d)
            last, y = y, y + h / 6 * (a + 2 * c + 2 * d + e)
            if y[2] < last[2]:
                return None               # the profile opens: the pole is too flat
        t = (math.pi / 2 - last[2]) / (y[2] - last[2])
        return last + t * (y - last)
    low = (4 * math.pi / 3 / volume) ** (1 / 3) / 2
    high = 8 * low
    for _ in range(45):
        b = (low + high) / 2
        y = profile(b, 2 * b * SIGMA)
        if y is None or 2 * y[3] > volume:
            low = b
        else:
            high = b
    y = profile(high, 2 * high * SIGMA)
    return y[0], y[1], 2 * high * SIGMA


jobs = {}
# work: 2 mm along +x, in model units
L0, S0, _ = scales('bubble-forward')
STEP = 0.002 / L0
jobs['work'] = ('bubble-forward', STATE + ['set vertex x x+(%r)' % STEP, 'recalc'] + STATE)
for kind in ('box', 'cylinder', 'sphere'):
    for mesh in ('open', 'closed'):
        name = kind + '-' + mesh
        terms = re.findall(r'^quantity (centrifugal_\S+) ', text(name), re.M)
        # one term per command: a long sum of quantity values is a syntax error at this prompt
        jobs[name] = (name, ['spin_sum := 0'] + ['spin_sum += %s.value' % t for t in terms] + ['printf "SUM %.15g\\n", spin_sum'])
SOLVE = ['g 40', 'V 5', 'r', 'g 40', 'V 5', 'u', 'g 200', 'V 5', 'u', 'U', 'g 300', 'U', 'V 3', 'u', 'U', 'g 400', 'U', 'r', 'g 20', 'V 3', 'u', 'U', 'g 150']
for name in ('bubble-forward', 'bubble-reverse', 'bubble-still'):
    jobs[name] = (name, SOLVE + STATE + MESH)
jobs['bubble-zeroed'] = ('bubble-forward', [bond('bubble-forward')[0] + ' := 0'] + SOLVE + STATE + MESH)
FILL = ['r', 'g 40', 'V 3', 'u', 'g 60', 'V 3', 'hessian_seek', 'hessian_seek', 'hessian_seek', 'hessian', 'hessian']
for name in ('liquid-forward', 'liquid-reverse'):
    jobs[name] = (name, FILL + STATE + MESH)
jobs['liquid-zeroed'] = ('liquid-forward', [bond('liquid-forward')[0] + ' := 0'] + FILL + STATE + MESH)
with ThreadPoolExecutor(8) as pool:
    r = dict(zip(jobs, pool.map(lambda j: run(*j), jobs.values())))

# work and units
w = 30.0
(e1, volume, _), (e2, _, _) = r['work']['STATE']
r1, r2 = math.hypot(3e-3, 2e-3), math.hypot(3e-3 - 2e-3, 2e-3)
check('work: pressure difference at equal height', (e2 - e1) * S0 / L0 / volume, RHO * w * w * (r2 * r2 - r1 * r1) / 2, 1e-9, 'Pa')
check('units: spin Bond parameter', bond('bubble-forward')[1] * S0 / L0 ** 3, -RHO * w * w, 1e-12, 'kg/(m^3 s^2)')
# walls
for kind in ('box', 'cylinder', 'sphere'):
    load = bond(kind + '-open')[1]
    check('walls: %s with a tilted, translated axis' % kind,
          r[kind + '-open']['SUM'][0][0] + load * scales(kind + '-open')[2], r[kind + '-closed']['SUM'][0][0], 1e-10)
# bubble
size = lambda o: np.array(list(o['V'].values()))
rmax, half, p0 = spinning_bubble(r['bubble-forward']['STATE'][0][1] * L0 ** 3, w)
for name in ('bubble-forward', 'bubble-reverse'):
    v = size(r[name]) * L0
    mid = centroid(r[name]) * L0
    check(name + ': centre x', mid[0], 3e-3, 2e-3, 'm')
    check(name + ': centre y', mid[1], -2e-3, 2e-3, 'm')
    radius = np.hypot(v[:, 0] - 3e-3, v[:, 1] + 2e-3).max()
    check(name + ': largest radius', radius, rmax, 5e-3, 'm')
    check(name + ': half length', (v[:, 2].max() - v[:, 2].min()) / 2, half, 5e-3, 'm')
    check(name + ': pressure on the axis', r[name]['STATE'][0][2] * S0 / L0, p0, 5e-3, 'Pa')
    print('     elongation %.4f, a still bubble gives 1' % ((v[:, 2].max() - v[:, 2].min()) / 2 / radius))
check('bubble: reversed spin, energy', r['bubble-reverse']['STATE'][0][0], r['bubble-forward']['STATE'][0][0], 1e-12)
check('bubble: zero spin against the baseline file, energy', r['bubble-zeroed']['STATE'][0][0], r['bubble-still']['STATE'][0][0], 1e-12)
check('bubble: zero spin against the baseline file, vertices', 1 + np.abs(size(r['bubble-zeroed']) - size(r['bubble-still'])).max(), 1, 1e-9)
# liquid
w = 20.0
for name in ('liquid-forward', 'liquid-reverse', 'liquid-zeroed'):
    k, L1 = curvature(r[name]), scales('liquid-forward')[0]
    x = np.array([r[name]['V'][i] for i in k]) * L1
    p = SIGMA * np.array(list(k.values())) / L1          # liquid minus gas pressure, Pa
    r2 = (x[:, 0] - 4e-3) ** 2 + x[:, 1] ** 2
    a = np.column_stack([np.ones(len(p)), r2, x[:, 2]])
    if name == 'liquid-zeroed':
        check('liquid-zeroed: height range of the surface without spin', 1 + np.ptp(x[:, 2]), 1, 1e-6, 'm')
        continue
    fit, *_ = np.linalg.lstsq(a, p, rcond=None)
    print('     %s: %d surface points, height range %.3g m, largest misfit %.2g of %.3g Pa' % (name, len(p), np.ptp(x[:, 2]), np.abs(a @ fit - p).max(), np.ptp(p)))
    check(name + ': pressure per r^2 at equal height', fit[1], RHO * w * w / 2, 0.02, 'Pa/m^2')
    check(name + ': pressure per height', fit[2], -RHO * G, 0.02, 'Pa/m')
check('liquid: reversed spin, energy', r['liquid-reverse']['STATE'][0][0], r['liquid-forward']['STATE'][0][0], 1e-12)
print('RESULT', 'FAIL' if failed else 'PASS')
sys.exit(1 if failed else 0)
