"""Check an engine against cases with an independent answer.

Each case is solved on two meshes, the second refined once from the first. The
error against the answer must fall with the refinement, and on the second mesh
it must stay inside TOLERANCES. The full run adds the prism and side-drop
reference scripts of planning/gui/validation. Exit code 1 on any failure.

    py -3 scripts/perf/known-answers.py build-native/bin/evolver.exe [--quick]
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from math import cos, cosh, pi, radians, sin, sinh, sqrt
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
VALIDATION = ROOT / "planning/gui/validation"

# Absolute errors on the second mesh: the worst of four runs of the frozen baseline engine
# (as is, and with the free vertices moved by 1e-15, -1e-15 and 1e-10), rounded up to one
# digit. Volumes get 1e-12. Fixed on 2026-12-26: never loosen one to make a change pass.
TOLERANCES = {
    "cube-sphere": dict(energy=2e-3, pressure=7e-4, volume=1e-12),
    "catenoid": dict(energy=4e-3, pressure=2e-3, volume=1e-12),
    "cap-60": dict(energy=3e-4, pressure=2e-4, volume=1e-12),
    "cap-120": dict(energy=9e-4, pressure=6e-4, volume=1e-12),
    "plug": dict(energy=7e-3, pressure=1e-6, volume=1e-12),
    "tube-meniscus": dict(energy=6e-3, pressure=1e-6, volume=1e-12, rim=4e-3),
    "slot-meniscus": dict(energy=1e-5, pressure=2e-5, volume=1e-12, rise=2e-5),
    "sessile-60": dict(energy=4e-4, pressure=4e-4, volume=1e-12, height=5e-5),
    "sessile-90": dict(energy=5e-4, pressure=4e-4, volume=1e-12, height=2e-5),
    "sessile-90q": dict(energy=5e-4, pressure=4e-4, volume=1e-12, height=2e-5),
}
# A volume is a constraint, so its error is roundoff on both meshes and need not fall.
ROUNDOFF = 1e-12
# Moving a rim along the tube changes energy and volume in a fixed ratio on every mesh.
# These pressures are therefore exact, and what is left is how far the solver
# converged. That varied from 2e-8 to 2e-7 in the four runs, so their limit is 1e-6.
EXACT = {("plug", "pressure"), ("tube-meniscus", "pressure")}

# Relative errors of the side drops against a spherical cap, by contact angle.
SIDE_DROP = {
    60: dict(energy=2e-4, pressure=2e-4, contact_radius=2e-4),
    90: dict(energy=2e-4, pressure=2e-4, contact_radius=2e-4),
    120: dict(energy=2e-4, pressure=2e-4, contact_radius=5e-4),
}
# The prism reference never reached an equilibrium (see its checks.txt), so these findings
# are expected after relaxing. Its volume, moment, energy and wall checks must all pass.
PRISM_EXPECTED = {"Final energy window", "Mesh quality", "Evolver reported zero-area facets during stage"}


def cap(volume, theta):
    """Drop on a plane without gravity: Fluid::sphericalCap."""
    c, s = cos(radians(theta)), sin(radians(theta))
    r = (3 * volume / (pi * (2 - 3 * c + c**3))) ** (1 / 3)
    return dict(energy=2 * pi * r * r * (1 - c) - c * pi * r * r * s * s,
                pressure=2 / r, volume=volume)


def catenoid(height):
    """Film between unit rings at z = +-height, and the volume inside it."""
    low, high = 0.6, 1.0  # the stable root of c cosh(height/c) = 1
    for _ in range(100):
        c = (low + high) / 2
        low, high = (low, c) if c * cosh(height / c) > 1 else (c, high)
    if abs(c * cosh(height / c) - 1) > 1e-12:
        raise ValueError("no stable catenoid")
    area = 2 * pi * c * (height + c / 2 * sinh(2 * height / c))
    return dict(energy=area, pressure=0, volume=c * area / 2)


def plug(volume, theta, r):
    """Plug in a circular tube: Fluid::plugMinimum and Fluid::plugEnergy."""
    c, s = cos(radians(theta)), sin(radians(theta))
    v_min = 2 * pi / 3 * r**3 * c * (1 + 2 * s) / (1 + s) ** 2
    e_min = 4 * pi * r * r / (1 + s) * (1 - c * c)
    assert volume > v_min and theta < 90
    return dict(energy=e_min - 2 * c * (volume - v_min) / r, pressure=-2 * c / r, volume=volume)


def tube_meniscus(volume, theta, a):
    """Liquid on the floor of a circular tube: Fluid::tubeMeniscus."""
    c, s = cos(radians(theta)), sin(radians(theta))
    h = a / c * (1 - s)
    rim = (volume + pi * h * (3 * a * a + h * h) / 6) / (pi * a * a)
    return dict(energy=pi * (a * a + h * h) - c * 2 * pi * a * rim, pressure=-2 * c / a,
                volume=volume, rim=rim)


def slot(b, area):
    """Meniscus between plates at x = 0 and 1 in a field b(1-3x^2)/2: Fluid::slotMeniscusRise."""
    n = 2000
    slope = []
    for i in range(n + 1):
        x = i / n
        s = b * x * (1 - x * x) / 2
        slope.append((s, sqrt(1 - s * s)))
    weights = [(1 if i in (0, n) else 4 if i % 2 else 2) / (3 * n) for i in range(n + 1)]
    rise = sum(w * s / q for w, (s, q) in zip(weights, slope))
    # By parts, the field energy is minus the integral of sin(psi) dy.
    energy = sum(w * (1 / q - s * s / q) for w, (s, q) in zip(weights, slope))
    return dict(energy=energy, pressure=0, volume=area, rise=rise)


def sessile(volume, theta, g):
    """Axisymmetric drop on a plane with gravity, unit tension and density."""
    from scipy.integrate import solve_ivp
    from scipy.optimize import brentq

    angle = radians(theta)

    def profile(top):  # top is the curvature sum at the apex; psi is the variable
        def rate(psi, y):
            r, z = y[0], y[1]  # z is measured down from the apex
            curve = top + g * z - (sin(psi) / r if r > 1e-9 else top / 2)
            dr, dz = cos(psi) / curve, sin(psi) / curve
            return [dr, dz, 2 * pi * r / curve, pi * r * r * dz, pi * r * r * z * dz]
        y = solve_ivp(rate, (0, angle), [0] * 5, method="RK45", rtol=1e-11, atol=1e-13).y[:, -1]
        return y

    top = brentq(lambda k: profile(k)[3] - volume, 0.3, 8, xtol=1e-13)
    r, height, area, v, moment = profile(top)
    return dict(energy=area - cos(angle) * pi * r * r + g * (height * v - moment),
                pressure=top + g * height, volume=volume, height=height)


def tube_model(theta, faces):
    """Hexagonal menisci in a unit tube on the z axis; faces are (height, direction)."""
    c = f"cos({theta}*pi/180)"
    text = ["gravity_constant 0", "gap_constant 1"]
    for i, (_, up) in enumerate(faces, 1):
        # Wetted wall: height times the exact angle of each rim chord. The content
        # adds the strip between the chord and the wall.
        sign = "-" if up > 0 else ""
        text += [f"constraint {i} convex", "formula: x^2+y^2 = 1", "energy:",
                 f"e1: -({sign}{c})*z*y/(x^2+y^2)", f"e2: ({sign}{c})*z*x/(x^2+y^2)", "e3: 0",
                 "content:", "c1: -0.5*z*y*(1/(x^2+y^2)-1)", "c2: 0.5*z*x*(1/(x^2+y^2)-1)", "c3: 0"]
    vertices, edges, facets = [], [], []
    for i, (z, up) in enumerate(faces):
        v, e = 7 * i, 12 * i
        vertices.append(f"{v + 7} 0 0 {z}")
        for k in range(6):
            nxt = (k + 1) % 6
            vertices.append(f"{v + k + 1} cos({k}*pi/3) sin({k}*pi/3) {z} constraint {i + 1}")
            edges.append(f"{e + k + 1} {v + k + 1} {v + nxt + 1} constraint {i + 1}")
            edges.append(f"{e + k + 7} {v + 7} {v + k + 1}")
            loop = [e + k + 7, e + k + 1, -(e + nxt + 7)]
            if up < 0:
                loop = [-n for n in reversed(loop)]
            facets.append(f"{6 * i + k + 1} {loop[0]} {loop[1]} {loop[2]}")
    body = " ".join(str(i + 1) for i in range(len(facets)))
    return "\n".join(text + ["vertices"] + vertices + ["edges"] + edges + ["faces"] + facets
                     + ["bodies", f"1 {body}", "read", ""])


SLOT = """STRING
space_dimension 2
parameter field = 2
constraint 1
formula: x = 0
constraint 2
formula: x = 1
quantity load energy method edge_vector_integral
vector_integrand:
q1: field*(1-3*x^2)/2*y
q2: 0
vertices
1 0 0 fixed
2 1 0 fixed
3 1 1 constraint 2
4 0 1 constraint 1
5 0.5 1
edges
1 1 2 fixed tension 0
2 2 3 constraint 2 tension 0
3 5 3 load
4 4 5 load
5 1 4 constraint 1 tension 0
faces
1 1 2 -3 -4 -5
bodies
1 1 volume 1
read
"""

VALUES = dict(energy="total_energy", pressure="body[1].pressure", volume="body[1].volume")
FILM = "g 20; V; u; g 20; V; u; hessian_normal; hessian; hessian; hessian;"
FILM_CG = "g 20; V; u; g 20; V; u; conj_grad on; g 1000; conj_grad off;"


def cases():
    """Name: datafile, options, commands, refines to the first mesh, relaxation, answer, values."""
    ring = catenoid(0.55)
    drop = {"height": "max(vertex where not fixed,z)"}
    result = {
        "cube-sphere": ((ROOT / "fe/cube.fe").read_text(), "", "", 3, FILM,
                        dict(energy=(36 * pi) ** (1 / 3), pressure=2 * (4 * pi / 3) ** (1 / 3),
                             volume=1), {}),
        "catenoid": ((ROOT / "fe/catbody.fe").read_text(), "",
                     f"set body target {ring['volume']!r};", 2, FILM, ring, {}),
        "cap-60": ((ROOT / "fe/mound.fe").read_text(), "", "angle := 60; G 0;", 3, FILM, cap(1, 60), {}),
        "cap-120": ((ROOT / "fe/mound.fe").read_text(), "", "angle := 120; G 0;", 3, FILM, cap(1, 120), {}),
        # Rims on a curved wall need the gap energy of a convex constraint, which has no
        # Hessian here, so these two use gradients.
        "plug": (tube_model(50, [(0, -1), (2, 1)]), "", "set body target 5;", 2, FILM_CG, plug(5, 50, 1), {}),
        "tube-meniscus": (tube_model(40, [(1, 1)]), "", "set body target 3;", 2, FILM_CG,
                          tube_meniscus(3, 40, 1), {"rim": "avg(vertex where on_constraint 1,z)"}),
        "slot-meniscus": (SLOT, "", "", 4, "g 20; hessian; hessian; hessian;", slot(2, 1),
                          {"rise": "vertex[3].y-vertex[4].y"}),
    }
    # hessian converts every energy to named quantities, so only a case without it tests
    # the gravity force of the film code itself.
    for name, options, theta, relax in (("sessile-60", "", 60, FILM), ("sessile-90", "", 90, FILM_CG),
                                        ("sessile-90q", "-q", 90, FILM_CG)):
        result[name] = ((ROOT / "fe/mound.fe").read_text(), options, f"angle := {theta}; G 2;", 3,
                        relax, sessile(1, theta, 2), drop)
    return result


def run(exe, name, case, out):
    text, options, start, refines, relax, answer, extra = case
    model, commands = out / f"{name}.fe", out / f"{name}.cmd"
    model.write_text(text, encoding="ascii", newline="\n")
    values = {**VALUES, **extra}
    report = "".join(f'printf "KNOWN {key} %.17g\\n", {value}\n' for key, value in values.items())
    lines = [start] if start else []
    lines += [f"{{ {relax} r; }}"] * refines + [f"{{ {relax} }}", report, "r", f"{{ {relax} }}", report]
    commands.write_text("\n".join(lines) + "q\nq\n", encoding="ascii", newline="\n")
    env = {**os.environ, "EVOLVERPATH": f"{ROOT / 'fe'}{os.pathsep}{ROOT / 'doc'}"}
    proc = subprocess.run([str(exe), "-x", "-p1", *options.split(), "-f", str(commands), str(model)],
                          cwd=out, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors="replace", timeout=300)
    (out / f"{name}.txt").write_text(proc.stdout, encoding="utf-8")
    if proc.returncode:
        return False, [f"exit code {proc.returncode}: " + " | ".join(proc.stdout.split("\n")[-6:])]
    found = re.findall(r"KNOWN (\w+) (\S+)$", proc.stdout, re.M)
    if len(found) != 2 * len(values):
        return False, [f"{len(found)} of {2 * len(values)} values reported"]
    good, notes = True, []
    for (key, coarse), (_, fine) in zip(found, found[len(values):]):
        before, after = (abs(float(v) - answer[key]) for v in (coarse, fine))
        limit = TOLERANCES.get(name, {}).get(key)
        problem = ("no tolerance" if limit is None else
                   "above tolerance" if not after <= limit else
                   "did not fall" if not (after < before or after <= ROUNDOFF or (name, key) in EXACT) else "")
        good = good and not problem
        notes.append(f"{key} {answer[key]:.9g} error {before:.2g} -> {after:.2g}"
                     + (f" (limit {limit:g})" if limit else "") + (f" {problem.upper()}" if problem else ""))
    return good, notes


def side_drop(exe, wall, theta, out):
    """Two seeds of one drop on the inner wall of a slab or cylinder, with the existing script."""
    script = runpy.run_path(str(VALIDATION / "fluid-statics-side-drop-reference/run_reference.py"))
    with ThreadPoolExecutor(2) as pool:
        poses = list(pool.map(lambda pose: script["run"](exe, out, wall, pose, theta)["stages"], (0, 90)))
    problems = [f"{stage}: {failure}" for stages in poses for stage, row in stages.items()
                for failure in row["failures"]]
    a, b = (stages["finest"] for stages in poses)
    notes = []
    for key, limit in (("energy", script["PAIR_ENERGY_LIMIT"]), ("pressure", script["PAIR_PRESSURE_LIMIT"])):
        apart = abs(b[key] / a[key] - 1)
        notes.append(f"{key} of both seeds {apart:.2g} apart")
        if not apart <= limit:
            problems.append(f"{key} depends on the seed")
    for key, limit in SIDE_DROP[theta].items() if wall == "flat" else ():
        before, after = (max(abs(stages[stage][f"relative_{key}_error"]) for stages in poses)
                         for stage in ("fine", "finest"))
        notes.append(f"{key} error {before:.2g} -> {after:.2g} (limit {limit:g})")
        if not after <= limit or not after < before:
            problems.append(f"{key} error")
    return not problems, notes + [problem.upper() for problem in problems]


def prism(exe, case, out):
    """Zero, loaded and filled vane prism, audited from its dumps by the existing script."""
    script = VALIDATION / "fluid-statics-prism-reference/run_reference.py"
    folder = out / f"prism-{case}"
    shutil.rmtree(folder, ignore_errors=True)  # the script wants to create it
    proc = subprocess.run([sys.executable, "-B", str(script), str(exe), str(folder), "--case", case],
                          stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True, errors="replace", timeout=600)
    results = folder / f"results-{case}.json"
    if not results.exists():
        return False, [f"no results: {proc.stdout[-300:]}"]
    stages = json.loads(results.read_text(encoding="utf-8"))["cases"][case]
    if "error" in stages:
        return False, [stages["error"]]
    problems = [f"{stage}: {issue}" for n, (stage, row) in enumerate(stages.items()) for issue in row["issues"]
                if n < 3 or issue not in PRISM_EXPECTED]
    worst = {key: max(abs(row["errors"][key]) for row in stages.values())
             for key in ("signed_volume", "moments", "energy", "target_residual")}
    return not problems, [f"{key} {value:.2g}" for key, value in worst.items()] + problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--quick", action="store_true", help="leave out the prism and side-drop scripts")
    parser.add_argument("--out", type=Path, help="keep the inputs and transcripts in this folder")
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    out = args.out.resolve() if args.out else Path(tempfile.mkdtemp(prefix="known-answers-"))
    sys.dont_write_bytecode = True
    out.mkdir(parents=True, exist_ok=True)
    failed = False
    try:
        with ThreadPoolExecutor(8) as pool:
            jobs = {}
            if not args.quick:  # first, because they take longest
                jobs.update((f"prism-{case}", pool.submit(prism, exe, case, out))
                            for case in ("w2-0.05", "w2-0.025", "capped-0.05", "capped-0.025"))
                jobs.update((f"side-drop-{wall}-{theta}", pool.submit(side_drop, exe, wall, theta, out))
                            for wall, theta in (("circle", 60), ("flat", 60), ("flat", 90), ("flat", 120)))
            jobs.update((name, pool.submit(run, exe, name, case, out)) for name, case in cases().items())
            for name, job in jobs.items():
                try:
                    good, notes = job.result()
                except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
                    good, notes = False, [str(error)]
                failed = failed or not good
                print("PASS" if good else "FAIL", name + ":", "; ".join(notes), flush=True)
    finally:
        if not args.out:
            shutil.rmtree(out, ignore_errors=True)
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
