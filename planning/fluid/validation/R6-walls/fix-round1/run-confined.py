"""Separate, fixed confined-tank study. Probes precede every full solve."""
import concurrent.futures
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import re
import subprocess
import sys
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from observations import contract, parse, residual_gate
spec = importlib.util.spec_from_file_location("gates", HERE.parent / "run-gates.py")
gates = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gates)
NAMES = ["spline-tank-levelset", "spline-tank-boundary"]
STEPS = ["start", "solve", "settle", "final"]


def domains(name, step):
    meta = json.loads((HERE / (name + "-metadata.json")).read_text())
    height = format(meta["wall_height_engine"], ".17g")
    contact = "on_boundary 1 or on_boundary 2" if name.endswith("boundary") else "on_constraint 3"
    lines = [("floor", "max(vertex,maximum(0,-z))"),
             ("contact lower", f"max(vertex where {contact},maximum(0,-z))"),
             ("contact upper", f"max(vertex where {contact},maximum(0,z-{height}))")]
    if name.endswith("boundary"):
        lines += [("parameter lower", f"max(vertex where {contact},maximum(0,-p1))"),
                  ("parameter upper", f"max(vertex where {contact},maximum(0,p1-1))")]
    text = "".join(f'printf "R6 {step} {label} residual %.17g\\n", {expression};\n' for label, expression in lines)
    text += (f'printf "R6-domain {step} zmin %.17g zmax %.17g count %d\\n", '
             f'min(vertex where {contact},z),max(vertex where {contact},z),sum(vertex where {contact},1);\n')
    if name.endswith("boundary"):
        text += (f'printf "R6-domain {step} pmin %.17g pmax %.17g\\n", '
                 f'min(vertex where {contact},p1),max(vertex where {contact},p1);\n')
    return text, {step + " " + label for label, _ in lines}


def observation(name, text, steps):
    extras = set().union(*(domains(name, step)[1] for step in steps))
    labels, unused = contract(name, (HERE / (name + ".fe")).read_text(), extras)
    result = parse(text, labels, unused, set(steps))
    measurements = {}
    height = json.loads((HERE / (name + "-metadata.json")).read_text())["wall_height_engine"]
    for step in steps:
        patterns = {"z": rf"^R6-domain {step} zmin (\S+) zmax (\S+) count (\S+)\s*$"}
        if name.endswith("boundary"):
            patterns["p"] = rf"^R6-domain {step} pmin (\S+) pmax (\S+)\s*$"
        for kind, pattern in patterns.items():
            matches = re.findall(pattern, text, re.M)
            try:
                if len(matches) != 1:
                    raise ValueError("missing/duplicate domain observation")
                values = [float(x) for x in matches[0]]
                if not all(math.isfinite(x) for x in values):
                    raise ValueError("nonfinite domain observation")
                if kind == "z" and (values[2] <= 0 or values[0] < -1e-8 or values[1] > height + 1e-8):
                    raise ValueError("contact outside physical axial domain")
                if kind == "p" and (values[0] < -1e-8 or values[1] > 1 + 1e-8):
                    raise ValueError("contact outside cubic parameter domain")
                if step == "start" and (values[0] <= 0.1 * (height if kind == "z" else 1)
                                        or values[1] >= 0.9 * (height if kind == "z" else 1)):
                    raise ValueError("insufficient initial endpoint margin")
                measurements[step + " " + kind] = values
            except (ValueError, OverflowError) as error:
                result["observation_issues"].append(step + " " + kind + ": " + str(error))
    result["domains"] = measurements
    result["observations_valid"] = not result["observation_issues"]
    return result


def execute(name, suffix):
    argv = [str(gates.CLI), "-x", "-f", str(HERE / (name + suffix + ".cmd")), str(HERE / (name + ".fe"))]
    with (HERE / (name + suffix + ".txt")).open("wb") as output:
        run = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT, cwd=gates.ROOT)
    return dict(name=name, suffix=suffix, exit=run.returncode, argv=argv)


def prepare_and_probe():
    settings = dict(schedule="original generated fluid_solve (1 refinement,100 iterations,1e-12), g 200, g 200",
                    mesh_target_mm=0.25, study=dict(refinements=1, iterations=100, tolerance=1e-12),
                    tolerances=gates.TOLERANCES, concurrency=4,
                    restriction="Boundary contact vertices cannot carry constraints. Plate floor guards nonboundary vertices; contact physical/parameter domain and all-vertex floor residuals required at each checkpoint. No general endpoint confinement claim.",
                    initial_margin_fraction=0.1)
    (HERE / "settings.json").write_text(json.dumps(settings, indent=2) + "\n")
    for name in NAMES:
        data = (HERE / (name + ".fe")).read_text()
        command = gates.report("start") + domains(name, "start")[0]
        command += "fluid_solve;\n" + gates.report("solve") + domains(name, "solve")[0]
        command += "g 200;\n" + gates.report("settle") + domains(name, "settle")[0]
        command += "g 200;\n" + gates.report("final") + domains(name, "final")[0]
        command += "fluid_report();\n" + gates.residuals(data) + "q\nq\n"
        for suffix in ["-first", "-replay"]:
            (HERE / (name + suffix + ".cmd")).write_text(command)
        # Validate every actual observational tail, without running the solve.
        probe = "".join(gates.report(step) + domains(name, step)[0] for step in STEPS)
        probe += "fluid_report();\n" + gates.residuals(data) + "q\nq\n"
        (HERE / (name + "-probe.cmd")).write_text(probe)
    files = list(HERE.glob("*.fe")) + list(HERE.glob("*.evfd")) + list(HERE.glob("*.cmd"))
    provenance = {file.name: hashlib.sha256(file.read_bytes()).hexdigest() for file in files}
    provenance["CLI"] = hashlib.sha256(gates.CLI.read_bytes()).hexdigest()
    (HERE / "provenance.json").write_text(json.dumps(provenance, indent=2) + "\n")
    for name in NAMES:
        run = execute(name, "-probe")
        text = (HERE / (name + "-probe.txt")).read_text()
        result = observation(name, text, STEPS)
        initial_residuals = all(value is None or value <= 1e-8 for value in result["residuals"].values())
        if run["exit"] or not result["observations_valid"] or not initial_residuals or "fluid_report body 1 height" not in text:
            (HERE / (name + "-probe-assessment.json")).write_text(json.dumps(result, indent=2) + "\n")
            raise RuntimeError(name + ": load-only diagnostic/confinement failure; no solves started")
        print(name, "all checkpoint tails and initial confinement PASS", flush=True)


def assess(runs):
    values = {}
    checks = []
    for run in runs:
        name, suffix = run["name"], run["suffix"]
        value = observation(name, (HERE / (name + suffix + ".txt")).read_text(), STEPS)
        value["exit"] = run["exit"]
        values[name + suffix] = value
        checks.append(dict(check=name + suffix + " observations", passed=run["exit"] == 0 and value["observations_valid"]))
        checks.append(dict(check=name + suffix + " residuals", passed=residual_gate(value, 1e-8)))
        if value["observations_valid"]:
            drift = gates.relative(value["checkpoints"]["settle"]["energy"], value["checkpoints"]["final"]["energy"])
            checks.append(dict(check=name + suffix + " convergence", passed=drift <= 1e-8, relative=drift))
    for name in NAMES:
        first, replay = values[name + "-first"], values[name + "-replay"]
        valid = first["observations_valid"] and replay["observations_valid"] and first["exit"] == replay["exit"] == 0
        difference = gates.relative(first["checkpoints"]["final"]["energy"], replay["checkpoints"]["final"]["energy"]) if valid else None
        checks.append(dict(check=name + " replay", passed=valid and difference <= 1e-12, relative=difference))
    valid = all(v["observations_valid"] and v["exit"] == 0 for v in values.values())
    difference = gates.relative(*(values[n + "-first"]["checkpoints"]["final"]["energy"] for n in NAMES)) if valid else None
    checks.append(dict(check="spline confined comparison", passed=valid and difference <= 0.005, relative=difference, tolerance=0.005))
    checks.append(dict(check="spline confined physics gate", passed=all(c["passed"] for c in checks)))
    (HERE / "results.json").write_text(json.dumps(dict(runs=runs, values=values, checks=checks), indent=2) + "\n")
    for check in checks:
        print("PASS" if check["passed"] else "FAIL", check, flush=True)


if __name__ == "__main__":
    if sys.argv[1:] == ["--probe"]:
        prepare_and_probe()
    elif sys.argv[1:] == ["--run"]:
        # Never reprepare an already fixed schedule.
        provenance = json.loads((HERE / "provenance.json").read_text())
        for name, expected in provenance.items():
            file = gates.CLI if name == "CLI" else HERE / name
            if hashlib.sha256(file.read_bytes()).hexdigest() != expected:
                raise RuntimeError("fixed input changed: " + name)
        for name in NAMES:
            probe = observation(name, (HERE / (name + "-probe.txt")).read_text(), STEPS)
            if not probe["observations_valid"] or any(v is not None and v > 1e-8 for v in probe["residuals"].values()):
                raise RuntimeError(name + ": passing load-only preflight is required before solving")
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            runs = list(pool.map(lambda job: execute(*job), [(n, s) for n in NAMES for s in ["-first", "-replay"]]))
        assess(runs)
    else:
        raise SystemExit("Use --probe before --run")
