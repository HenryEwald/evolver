"""Task 54: pinned Windows CLI evidence; no numerical calculations in the GUI."""
import concurrent.futures
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
CLI = ROOT / "build-native/bin/evolver.exe"
FAMILIES = ["cylinder-exact", "cylinder-levelset", "cylinder-boundary",
            "spline-levelset", "spline-boundary"]
TOLERANCES = {"cylinder": 1e-6, "spline": 0.005, "spike": 1e-6,
              "replay": 1e-12, "convergence": 1e-8, "residual": 1e-8}


def report(step):
    return ('printf "R6 ' + step + ' energy %.17g volume %.17g target %.17g '
            'vertices %d facets %d\\n", total_energy, body[1].volume, '
            'body[1].target, vertex_count, facet_count;\n')


def residuals(text):
    lines = []
    for match in re.finditer(r"^constraint (\d+) (.*?)formula: (.*?)\s*//", text, re.M):
        number, kind, formula = match.groups()
        left, right = formula.rsplit("=", 1)
        delta = f"(({left})-({right}))"
        error = f"abs({delta})"
        if "nonnegative" in kind:
            error = f"maximum(0,-{delta})"
        elif "nonpositive" in kind:
            error = f"maximum(0,{delta})"
        lines.append(f'printf "R6 constraint {number} residual %.17g\\n", '
                     f'max(vertex where on_constraint {number},{error});\n')
        # The same implicit guard describes the parametric wall in the fixtures.
        if "nonpositive" in kind and "boundary 1 parameters" in text:
            lines.append('printf "R6 boundary wall residual %.17g\\n", '
                         f'max(vertex where on_boundary 1 or on_boundary 2,abs({delta}));\n')
    return "".join(lines)


def prepare():
    settings = {
        "platform": "Windows TDM-GCC 10.3; build-native/bin/evolver.exe",
        "generated_schedule": "fluid_solve: refinements=3 iterations=100 tolerance=1e-12; then g 500; report settle; g 500; report final",
        "spike_schedule": "Task50 original schedule.cmd unchanged; report final",
        "tolerances": TOLERANCES,
        "relative_definition": "abs(a-b)/max(abs(a),abs(b),1e-300)",
        "acceptance": "Representation agreement requires successful CLI, residuals, replay and convergence; FAIL is retained. No schedule or tolerance changes after first run.",
    }
    (HERE / "settings.json").write_text(json.dumps(settings, indent=2) + "\n")
    for name in FAMILIES:
        text = (HERE / (name + ".fe")).read_text()
        commands = report("start") + "fluid_solve;\n" + report("solve")
        commands += "g 500;\n" + report("settle") + "g 500;\n" + report("final")
        commands += "fluid_report();\n" + residuals(text) + "q\nq\n"
        (HERE / (name + ".cmd")).write_text(commands)
    spike = ROOT / "planning/fluid/validation/R6-spike"
    for form in ["constraint", "boundary"]:
        (HERE / f"spike-{form}.fe").write_bytes((spike / f"tankex-{form}.fe").read_bytes())
        commands = (spike / "schedule.cmd").read_text() + report("final")
        commands += 'printf "R6 volume residual %.17g\\n", abs(body[1].volume-body[1].target);\n'
        commands += 'printf "R6 wall residual %.17g\\n", max(vertex where z != 0 or x != 0, abs(x^2+z^2-1));\n'
        # Only contact vertices belong to the cylinder; interior vertices do not.
        commands = commands.replace('where z != 0 or x != 0',
                                    'where on_constraint 2' if form == "constraint" else 'where on_boundary 1')
        (HERE / f"spike-{form}.cmd").write_text(commands + "q\nq\n")
    provenance = {}
    for file in sorted(HERE.glob("*.fe")):
        provenance[file.name] = hashlib.sha256(file.read_bytes()).hexdigest()
    for file in sorted(HERE.glob("*.evfd")):
        provenance[file.name] = hashlib.sha256(file.read_bytes()).hexdigest()
    provenance["CLI"] = hashlib.sha256(CLI.read_bytes()).hexdigest()
    (HERE / "provenance.json").write_text(json.dumps(provenance, indent=2) + "\n")


def validate_diagnostics():
    """Load only: reject observational syntax errors before expensive solves."""
    for name in FAMILIES + ["spike-constraint", "spike-boundary"]:
        if name in FAMILIES:
            text = (HERE / (name + ".fe")).read_text()
            commands = report("start") + "fluid_report();\n" + residuals(text)
        else:
            commands = (HERE / (name + ".cmd")).read_text()
            commands = commands[commands.index('printf "R6 final'):]
        path = HERE / (name + "-diagnostics-probe.cmd")
        path.write_text(commands + "q\nq\n")
        argv = [str(CLI), "-x", "-f", str(path), str(HERE / (name + ".fe"))]
        with (HERE / (name + "-diagnostics-probe.txt")).open("wb") as out:
            result = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT, cwd=ROOT)
        if result.returncode:
            raise RuntimeError(f"{name}: diagnostic probe failed, exit {result.returncode}; no full reruns started")
        output = (HERE / (name + "-diagnostics-probe.txt")).read_text()
        if not re.search(r"^R6 (start|final) energy", output, re.M):
            raise RuntimeError(f"{name}: missing diagnostic checkpoint")
        if name in FAMILIES and "fluid_report body 1 height" not in output:
            raise RuntimeError(f"{name}: missing procedure report output")
        for value in re.findall(r"^R6 [^\r\n]*residual ([+\-\d.eE]+)", output, re.M):
            number = float(value)
            if not math.isfinite(number) or (-1e37 < number < 0):
                raise RuntimeError(f"{name}: invalid diagnostic residual {value}")
        print(name, "load-only diagnostics PASS", flush=True)


def run(name, replay, corrected=False):
    cmd_suffix = "-corrected.cmd" if corrected else ".cmd"
    output_suffix = "-corrected.txt" if corrected else ".txt"
    argv = [str(CLI), "-x", "-f", str(HERE / (name + cmd_suffix)), str(HERE / (name + ".fe"))]
    env = dict(os.environ, EVOLVERPATH=str(ROOT / "fe") + ";" + str(ROOT / "doc"))
    with (HERE / (name + ("-replay" if replay else "-first") + output_suffix)).open("wb") as out:
        result = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT,
                                cwd=ROOT, env=env)
    print(name, "replay" if replay else "first", "exit", result.returncode, flush=True)
    return {"name": name, "replay": replay, "exit": result.returncode, "argv": argv}


def relative(a, b):
    return abs(a - b) / max(abs(a), abs(b), 1e-300)


def assess(runs):
    values = {}
    for run in runs:
        name = run["name"]
        text = (HERE / (name + ("-replay" if run["replay"] else "-first") + ".txt")).read_text(errors="replace")
        checkpoints = {}
        for match in re.finditer(r"R6 (start|solve|settle|final) energy (\S+) volume (\S+) target (\S+) vertices (\d+) facets (\d+)", text):
            step, energy, volume, target, vertices, facets = match.groups()
            checkpoints[step] = dict(energy=float(energy), volume=float(volume), target=float(target),
                                     vertices=int(vertices), facets=int(facets))
        raw_residuals = [float(x) for x in re.findall(r"R6 [^\r\n]*residual ([+\-\d.eE]+)", text)]
        # Evolver's max(empty set) is -1e38. An unused constraint has no
        # applicable residual; never treat the sentinel as a measured value.
        empty = [x for x in raw_residuals if x <= -1e37]
        residual = [x for x in raw_residuals if x > -1e37]
        errors = re.findall(r"ERROR \d+: [^\r\n]+", text)
        values[name + ("-replay" if run["replay"] else "")] = dict(exit=run["exit"], checkpoints=checkpoints, residuals=residual, empty_constraint_aggregates=empty, errors=errors,
                                                                      warnings=len(re.findall(r"WARNING \d+:", text)))
    checks = []
    for name in FAMILIES + ["spike-constraint", "spike-boundary"]:
        first = values[name]
        repeat = values[name + "-replay"]
        valid = first["exit"] == repeat["exit"] == 0 and "final" in first["checkpoints"] and "final" in repeat["checkpoints"]
        checks.append(dict(check=name + " CLI", passed=valid))
        if not valid:
            continue
        final = first["checkpoints"]["final"]
        difference = relative(final["energy"], repeat["checkpoints"]["final"]["energy"])
        checks.append(dict(check=name + " replay", passed=difference <= TOLERANCES["replay"], relative=difference))
        volume_error = abs(final["volume"] - final["target"])
        checks.append(dict(check=name + " residuals", passed=volume_error <= TOLERANCES["residual"] and all(math.isfinite(x) and 0 <= x <= TOLERANCES["residual"] for x in first["residuals"]), volume_absolute=volume_error, constraints=first["residuals"], empty_constraints="N/A" if first["empty_constraint_aggregates"] else "none"))
        if name in FAMILIES:
            drift = relative(first["checkpoints"]["settle"]["energy"], final["energy"])
            checks.append(dict(check=name + " convergence", passed=drift <= TOLERANCES["convergence"], relative=drift))
    for a, b, family in [("cylinder-exact", "cylinder-levelset", "cylinder"),
                          ("cylinder-exact", "cylinder-boundary", "cylinder"),
                          ("cylinder-levelset", "cylinder-boundary", "cylinder"),
                          ("spline-levelset", "spline-boundary", "spline"),
                          ("spike-constraint", "spike-boundary", "spike")]:
        valid = all(values[n]["exit"] == 0 and "final" in values[n]["checkpoints"] for n in [a, b])
        difference = relative(values[a]["checkpoints"]["final"]["energy"], values[b]["checkpoints"]["final"]["energy"]) if valid else None
        checks.append(dict(check=a + " vs " + b, passed=valid and difference <= TOLERANCES[family], relative=difference, tolerance=TOLERANCES[family]))
    for family in ["cylinder", "spline", "spike"]:
        family_checks = [check for check in checks if check["check"].startswith(family)]
        checks.append(dict(check=family + " physics gate", passed=all(check["passed"] for check in family_checks)))
    result = dict(runs=runs, values=values, checks=checks)
    (HERE / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    for check in checks:
        print("PASS" if check["passed"] else "FAIL", check, flush=True)
    return all(check["passed"] for check in checks)


if __name__ == "__main__":
    jobs = [(name, replay) for name in FAMILIES + ["spike-constraint", "spike-boundary"] for replay in [False, True]]
    existing = []
    corrected = sys.argv[1:] == ["--corrected-cylinders"]
    if corrected:
        validate_diagnostics()
        jobs = [(name, replay) for name in FAMILIES if name.startswith("cylinder") for replay in [False, True]]
        for name, _ in jobs:
            original = (HERE / (name + ".cmd")).read_text()
            fixed = original.replace("fluid_report;", "fluid_report();")
            assert "fluid_report();" in fixed
            assert original.split("\nfluid_report", 1)[0] == fixed.split("\nfluid_report", 1)[0]
            (HERE / (name + "-corrected.cmd")).write_text(fixed)
    elif len(sys.argv) == 4 and sys.argv[1] == "--resume-exact":
        # Preserve an already-running first/replay pair when increasing only
        # harness parallelism. Win32 process handles retain their exit status.
        import ctypes
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.OpenProcess.restype = ctypes.c_void_p
        kernel.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        kernel.GetExitCodeProcess.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong)]
        kernel.CloseHandle.argtypes = [ctypes.c_void_p]
        for pid in sys.argv[2:]:
            handle = kernel.OpenProcess(0x100000 | 0x1000, False, int(pid))
            if not handle:
                raise ctypes.WinError(ctypes.get_last_error())
            existing.append(handle)
        jobs = jobs[2:]
    else:
        prepare()  # All schedules and tolerances are written before the first CLI.
        validate_diagnostics()
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        runs = list(pool.map(lambda job: run(*job, corrected=corrected), jobs))
    if corrected:
        (HERE / "corrected-cylinder-runs.json").write_text(json.dumps(runs, indent=2) + "\n")
        sys.exit(0 if all(run["exit"] == 0 for run in runs) else 1)
    for replay, handle in enumerate(existing):
        kernel.WaitForSingleObject(handle, 0xFFFFFFFF)
        code = ctypes.c_ulong()
        if not kernel.GetExitCodeProcess(handle, ctypes.byref(code)):
            raise ctypes.WinError(ctypes.get_last_error())
        kernel.CloseHandle(handle)
        name = "cylinder-exact"
        argv = [str(CLI), "-x", "-f", str(HERE / (name + ".cmd")), str(HERE / (name + ".fe"))]
        runs.append(dict(name=name, replay=bool(replay), exit=code.value, argv=argv))
    sys.exit(0 if assess(runs) else 1)
