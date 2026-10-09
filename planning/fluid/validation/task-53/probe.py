"""Task53 native generated-file load and refinement checks; standard library only.

Generate fixtures with EVOLVER_TASK53_SAMPLES pointing at this directory and run
evolver-gui-unit wallRepresentations, then python probe.py from this directory.
All tolerances below were fixed before the first probe run.
"""
from pathlib import Path
import math
import re
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
EXE = ROOT / "bin/evolver.exe"
LOAD_VOLUME_REL = 0.005
CYLINDER_AGREEMENT_REL = 1e-12
PROFILE_RESIDUAL_ABS = 1e-9
SEAM_ANGLE_LIMIT = math.pi + 1e-10
FAILURES = []


def check(condition, description):
    print(("PASS " if condition else "FAIL ") + description)
    if not condition:
        FAILURES.append(description)


def polynomial_volume():
    coefficients = [1, 0.3, -0.3, 0.2]
    integral = sum(a * b / (i + j + 1)
                   for i, a in enumerate(coefficients)
                   for j, b in enumerate(coefficients))
    return math.pi * integral


def residual_text(sample, scale):
    tilted = sample == "spline-tilted"
    origin = [0.25, 0.125, 0.4] if tilted else [0, 0, 0]
    axis = [0.5, 0, math.sqrt(3) / 2] if tilted else [0, 0, 1]
    coordinates = [f"({c}-({o / scale:.17g}))" for c, o in zip("xyz", origin)]
    axial = "(" + "+".join(f"{a:.17g}*{c}" for a, c in zip(axis, coordinates)) + ")"
    radial = "sqrt(" + "+".join(f"({c})^2" for c in coordinates) + f"-({axial})^2)"
    if sample.startswith("cylinder"):
        radius = f"{1 / scale:.17g}"
    else:
        t = f"({scale:.17g}*{axial})"
        radius = f"((1+{t}*(0.3+{t}*(-0.3+{t}*0.2)))/{scale:.17g})"
    return f"abs(({radial})-({radius}))"


def run(sample):
    file = HERE / (sample + ".fe")
    text = file.read_text(encoding="utf-8")
    target = float(re.search(r"\bvolume ([0-9.e+-]+)", text).group(1))
    physical_volume = math.pi if sample.startswith("cylinder") else polynomial_volume()
    scale = (physical_volume / target) ** (1 / 3)
    fields = re.findall(r"^\s*[ecq][123]: (.*)$", text, re.MULTILINE)
    print(f"INFO {sample}: file_bytes={file.stat().st_size} field_chars="
          + ",".join(str(len(f)) for f in fields) + f" max={max(map(len, fields))}")
    boundary = "boundary" in sample or sample == "spline-tilted"
    selector = "on_boundary 1 or on_boundary 2" if boundary else (
        "on_constraint 3" if sample.startswith("cylinder") else "on_constraint 1")
    residual = residual_text(sample, scale)
    commands = [
        'printf "T53_INITIAL %.17g %.17g\\n",total_energy,body[1].volume',
        f'printf "T53_RESIDUAL0 %.17g\\n",max(vertex where {selector},{residual})',
    ]
    if boundary:
        commands += [
            'foreach edge ee where on_boundary 1 or on_boundary 2 do printf "T53_EDGE0 %d %d %.17g %.17g\\n",(ee.vertex[1].on_boundary 1),(ee.vertex[2].on_boundary 1),ee.vertex[1].p2,ee.vertex[2].p2',
            f"refine edge where {selector}",
            'printf "T53_REFINED %.17g %.17g\\n",total_energy,body[1].volume',
            f'printf "T53_RESIDUAL1 %.17g\\n",max(vertex where {selector},{residual})',
            f"refine edge where {selector}",
            f'printf "T53_RESIDUAL2 %.17g\\n",max(vertex where {selector},{residual})',
            'foreach edge ee where on_boundary 1 or on_boundary 2 do printf "T53_EDGE2 %d %d %.17g %.17g\\n",(ee.vertex[1].on_boundary 1),(ee.vertex[2].on_boundary 1),ee.vertex[1].p2,ee.vertex[2].p2',
        ]
    commands += ["fluid_report()"]
    command_file = HERE / (sample + "-probe.cmd")
    command_file.write_text("\n".join(commands) + "\n", encoding="ascii")
    # Reading a file avoids the interactive command-line length limit when a
    # translated/tilted independent residual expands into a long expression.
    replay = f'read "{command_file.as_posix()}"\nq\nq\n'
    result = subprocess.run([str(EXE), "-x", str(file)], input=replay,
                            capture_output=True, text=True, timeout=60, cwd=ROOT)
    output = result.stdout + result.stderr
    (HERE / (sample + "-cli.txt")).write_text(output, encoding="utf-8")
    check(result.returncode == 0 and not re.search(r"ERROR|WARNING|syntax error", output, re.I),
          sample + " loads, executes and reports without engine diagnostics")
    initial = re.search(r"T53_INITIAL ([0-9.e+-]+) ([0-9.e+-]+)", output)
    check(initial is not None, sample + " initial values are present")
    if initial is None:
        return None
    energy, volume = map(float, initial.groups())
    check(abs(volume - target) / target <= LOAD_VOLUME_REL,
          f"{sample} initial volume={volume:.17g} target={target:.17g} relative_error={abs(volume-target)/target:.17g}")
    residuals = re.findall(r"T53_RESIDUAL\d ([0-9.e+-]+)", output)
    check(len(residuals) == (3 if boundary else 1) and all(float(x) <= PROFILE_RESIDUAL_ABS for x in residuals),
          sample + " contact profile residuals before/after two refinements=" + ",".join(residuals))
    if boundary:
        refined = re.search(r"T53_REFINED ([0-9.e+-]+) ([0-9.e+-]+)", output)
        if refined:
            refined_volume = float(refined.group(2))
            check(abs(refined_volume - target) < abs(volume - target),
                  f"{sample} refinement improves volume error: {abs(volume-target)/target:.17g} -> {abs(refined_volume-target)/target:.17g}")
        else:
            check(False, sample + " refined values are present")
        edges = re.findall(r"T53_EDGE2 (\d+) (\d+) ([0-9.e+-]+) ([0-9.e+-]+)", output)
        local = [abs(float(a) - float(b)) for ta, tb, a, b in edges if ta == tb]
        check(bool(local) and max(local) <= SEAM_ANGLE_LIMIT,
              sample + " same-chart child edges interpolate without angular wrap")
        edges0 = re.findall(r"T53_EDGE0 (\d+) (\d+) ([0-9.e+-]+) ([0-9.e+-]+)", output)
        check(sum(ta != tb for ta, tb, a, b in edges0) >= 2,
              sample + " actually exercises both chart transitions")
    print(f"INFO {sample}: initial_energy={energy:.17g}")
    return energy, volume


samples = ["cylinder-exact", "cylinder-levelset", "cylinder-boundary", "spline-auto",
           "spline-levelset", "spline-boundary", "spline-tilted"]
samples += [f"spline-{representation}-{frame}"
            for representation in ["levelset", "boundary"]
            for frame in ["shifted", "reversed", "shifted-reversed"]]
results = {name: run(name) for name in samples}
reference = results["cylinder-exact"]
for name in ["cylinder-levelset", "cylinder-boundary"]:
    candidate = results[name]
    check(reference is not None and candidate is not None and
          all(abs(a - b) <= CYLINDER_AGREEMENT_REL * max(1, abs(a), abs(b))
              for a, b in zip(reference, candidate)),
          name + " initial energy and volume agree with Exact at 1e-12 relative")
for name in samples[7:]:
    reference = results["spline-levelset"]
    candidate = results[name]
    check(reference is not None and candidate is not None and
          abs(reference[0] - candidate[0]) <= CYLINDER_AGREEMENT_REL * max(1, abs(reference[0]), abs(candidate[0])),
          name + " initial energy agrees with the coincident reference at 1e-12 relative")
print(f"RESULT {len(FAILURES)} failures")
raise SystemExit(bool(FAILURES))
