"""Run the known answers and the research models with g and with solve.

Every case runs twice, once with its own gradient commands and once with solve
in their place. Reported are the final energy, the volume and constraint errors, the
pressure, how each solve ended, the eigenvalue counts and the CPU time. A solve run
fails if its energy is more than 1e-9 (relative) above that of g or its volumes or
constraints are looser (errors below 1e-12 count as none). Models are read from
research/ and changed only in memory; inputs and transcripts go to --out.

    py -3 scripts/perf/solve-cases.py build-native/bin/evolver.exe --out build-native/t22/run
        [--only known,aae,jaron,veal or case names] [--jobs 6]
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
KNOWN = runpy.run_path(str(ROOT / "scripts/perf/known-answers.py"))
PARITY = runpy.run_path(str(ROOT / "scripts/perf/parity.py"))
AAE = ROOT / "research/aae518-project5/submission"
ENERGY_LIMIT = 1e-9
ROUNDOFF = 1e-12
REACH_SECONDS = 45

STATUS = 'printf "SOLVE %d %d\\n", solve_status, solve_steps;'
SOLVE = "{ solve; " + STATUS + " }"
SOLVE_FILM = f"{SOLVE}; V; u; {SOLVE}; V; u; hessian_normal; {SOLVE};"
# What the ways "slide" and "polish" add at the end, beyond the slide that solve does itself (D-293).
AFTER = dict(slide=[f"hessian_normal off; {SOLVE}; hessian_normal on"],
             polish=["conj_grad on; g 100; conj_grad off"],
             finer=["r", SOLVE])  # shows how large the error of the mesh is


def swap(text, pairs):
    for old, new, count in pairs:
        text, found = re.subn(old, lambda match: new, text)
        if found != count:
            raise ValueError(f"{found} instead of {count} matches of {old}")
    return text


def cpu_seconds(proc):
    times = [wintypes.FILETIME() for _ in range(4)]
    ctypes.windll.kernel32.GetProcessTimes(wintypes.HANDLE(int(proc._handle)), *map(ctypes.byref, times))
    return sum(t.dwHighDateTime * 2**32 + t.dwLowDateTime for t in times[2:]) * 1e-7


def engine(exe, folder, options, commands, limit):
    (folder / "run.cmd").write_text("\n".join([*commands, "q", "q", ""]), encoding="ascii", newline="\n")
    env = {**os.environ, "EVOLVERPATH": f"{ROOT / 'fe'}{os.pathsep}{ROOT / 'doc'}"}
    with open(folder / "out.txt", "w", encoding="utf-8") as out:
        proc = subprocess.Popen([str(exe), "-x", "-p1", *options, "-f", "run.cmd", "model.fe"], cwd=folder,
                                env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
        try:
            code = proc.wait(limit)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            code = "time limit"
        seconds = cpu_seconds(proc)
    return code, seconds, (folder / "out.txt").read_text(encoding="utf-8", errors="replace")


def known_cases():
    """The cases of known-answers.py: (model, options, commands with g, with solve, answer, values)."""
    result = {}
    for name, (text, options, start, refines, relax, answer, extra) in KNOWN["cases"]().items():
        values = {**KNOWN["VALUES"], **extra}
        report = [f'printf "KNOWN {key} %.17g\\n", {value}' for key, value in values.items()]
        with_solve = SOLVE_FILM if "V" in relax else SOLVE + ";"

        def commands(work):
            return [*([start] if start else []), *[f"{{ {work} r; }}"] * refines, f"{{ {work} }}", *report,
                    "r", f"{{ {work} }}", *report]
        text = re.sub(r"\bload\b", "field_load", text)  # a command word, so load.value is no expression
        result[name] = (text, options.split(), commands(relax), commands(with_solve), answer, {})
    script = runpy.run_path(str(KNOWN["VALIDATION"] / "fluid-statics-side-drop-reference/run_reference.py"))
    for wall, theta in (("circle", 60), ("flat", 60), ("flat", 90), ("flat", 120)):
        for pose in (0, 90):
            def commands(work):
                lines = ["integral_order_1d := 16", "recalc", "set body target 1", "r", work or "g 20"]
                for steps in (100, 150, 200, 300):
                    lines += ["r", work or "g 20", "V", "u", work or f"g {steps}"]
                return lines
            result[f"side-drop-{wall}-{theta}-{pose}"] = (
                script["seed"](wall, pose, theta), [], commands(""), commands(SOLVE), {}, {})
    return result


def aae_cases():
    result = {}
    for path in sorted(AAE.glob("*.fe")):
        text = path.read_text(encoding="utf-8")
        levels = text.count("  go 300;\n")
        solved = swap(text, [
            (r"  go 300;\n", f"  {SOLVE};\n", levels),
            (r"  conj_grad off;\n  go 40;\n  \{ conv_prev[^\n]*\n", f"  conj_grad off;\n  {SOLVE};\n", 1),
            (r"  gap_constant := 1;\n  go 5;\n\}", "}", 1)])
        result[path.stem[3:].replace("_th40", "")] = (text, [], ["fluid_solve", "report"],
                                                    ["fluid_solve", "report"], {}, {"solve_text": solved})
    return result


def jaron_cases():
    """Plugs in a circular tube, V = 3 (J-02 and the circular map), against the closed form."""
    text = (ROOT / "research/jaron-2008/designs/circle-plug.fe").read_text(encoding="utf-8")
    note = r"[^\n]*\n"
    solved = swap(text, [
        (r"  go 20;" + note, f"  {SOLVE};\n", 2),
        (r"  go 40;" + note + r"  \{ gui_converge_previous" + note, f"  {SOLVE};\n", 1),
        (r"  gap_constant := 1;" + note + r"  go 5;" + note + r"\}", "}", 1)])
    return {f"circle-plug-{theta}": (text, [], [f"th := {theta}; recalc", "fluid_solve"],
                                     [f"th := {theta}; recalc", "fluid_solve"],
                                     KNOWN["plug"](3, theta, 1), {"solve_text": solved})
            for theta in (30, 40, 60, 80)}


def veal_cases():
    result = {}
    folder = ROOT / "research/veal-2026/designs"
    note = r"[^\n]*\n"
    for name in ("sphere-R0.1", "sphere-R4.5", "sphere-R9", "capsule-R4.5"):
        text = (folder / f"{name}.fe").read_text(encoding="utf-8")
        solved = swap(text, [
            (r"  go 2000;" + note, f"  {SOLVE};\n", 2),
            (r"  go 40;" + note + r"  \{ gui_converge_previous" + note, f"  {SOLVE};\n", 1)])
        result[name] = (text, [], ["fluid_solve"], ["fluid_solve"], {}, {"solve_text": solved})
    text = (folder / "capsule-R4.5-simple-vanes.fe").read_text(encoding="utf-8")
    result["simple-vanes"] = (text, [], ["fluid_solve"], ["fluid_solve"], {},
                              {"solve_text": swap(text, [(r"    g 10;" + note + r"(?=    it \+= 10;)", f"    {SOLVE};\n", 1)])})
    return result


GROUPS = dict(known=known_cases, aae=aae_cases, jaron=jaron_cases, veal=veal_cases)


def run(exe, out, group, name, case, way, limit):
    text, options, with_g, with_solve, answer, extra = case
    work = with_g if way == "g" else with_solve
    if way != "g":
        text = extra.get("solve_text", text)
    work = [*work, *AFTER.get(way, [])]
    folder = out / name / way
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "end.dmp").unlink(missing_ok=True)
    (folder / "model.fe").write_text(text, encoding="utf-8", newline="\n")
    # The dump of the loaded model names the quantities and constraints to report.
    code, _, said = engine(exe, folder, options, ['dump "start.dmp"'], 60)
    if code:
        return dict(error=f"load: {code}: {said[-300:]}")
    report = PARITY["report"]((folder / "start.dmp").read_text(encoding="utf-8", errors="replace"))
    report += ['foreach body miss_b do printf "PARITY body%d.miss %.17g\\n", miss_b.id, miss_b.volume-miss_b.target',
               'printf "PARITY area %.17g\\nPARITY facets %g\\n", total_area, facet_count',
               'printf "PARITY min_area %.17g\\n", min(facet,area)',
               'printf "PARITY min_edge %.17g\\n", min(edge,length)']
    code, seconds, said = engine(exe, folder, options, [*work, 'printf "PARITY clock %.17g\\n", clock', *report,
                                                        'dump "end.dmp"', "eigenprobe 0"], limit)
    values = {key: float(value) for key, value in re.findall(r"^PARITY (\S+) (\S+)\s*$", said, re.M)}
    found = re.findall(r"Eigencounts:\s*(\d+) <,\s*(\d+) ==,\s*(\d+) >", said)
    finished = (folder / "end.dmp").exists() and "min_edge" in values
    row = dict(group=group, seconds=values.get("clock", seconds), values=values,
               error=None if finished else f"{code}: {said[-300:]}",
               eigenvalues=list(map(int, found[-1])) if found else said.strip()[-150:],
               solves=[list(map(int, pair)) for pair in re.findall(r"^SOLVE (\d+) (\d+)", said, re.M)],
               warnings=sorted(set(re.findall(r"(?:WARNING|ERROR) \d+", said))))
    known = [float(value) for value in re.findall(r"^KNOWN \w+ (\S+)$", said, re.M)]
    if known:
        half = len(known) // 2
        keys = re.findall(r"^KNOWN (\w+) ", said, re.M)[:half]
        row["errors"] = {key: [abs(known[i + k] - answer[key]) for k in (0, half)] for i, key in enumerate(keys)}
    elif answer and values:
        row["errors"] = dict(energy=[abs(values["energy"] - answer["energy"])],
                             pressure=[abs(values["body1.pressure"] - answer["pressure"])])
    return row


def reach(exe, out, name, g, solve):
    """Go on with g from its end until the energy is that of solve: seconds in all, or None."""
    energy, folder = solve["values"]["energy"], out / name / "reach"
    if g["values"]["energy"] <= energy:
        return g["seconds"]
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "model.fe").write_bytes((out / name / "g/end.dmp").read_bytes())
    _, _, said = engine(exe, folder, [], [
        "quiet on", f"conj_grad on; do {{ g 20 }} while (total_energy > {energy!r} and clock < {REACH_SECONDS})",
        'printf "REACH %.17g %.17g\\n", clock, total_energy'], 2 * REACH_SECONDS)
    found = re.search(r"^REACH (\S+) (\S+)$", said, re.M)
    row = dict(seconds=float(found[1]), energy=float(found[2])) if found else dict(energy=None)
    return g["seconds"] + row["seconds"] if found and row["energy"] <= energy else None


def verdict(g, solve):
    """Compare the two ends; returns the relative energy difference and the failures."""
    a, b = g["values"], solve["values"]
    if g["error"] or solve["error"]:
        return None, [f"{way} {row['error']}" for way, row in (("g", g), ("solve", solve)) if row["error"]]
    apart = (b["energy"] - a["energy"]) / max(abs(a["energy"]), 1e-3)
    failures = [f"energy {apart:+.1e}"] if apart > ENERGY_LIMIT else []
    for label, mark in (("volume", ".miss"), ("constraint", "residual.")):
        here, there = (max([abs(v) for k, v in values.items() if mark in k], default=0) for values in (a, b))
        if there > max(here, ROUNDOFF):
            failures.append(f"{label} {here:.1e} -> {there:.1e}")
    return apart, failures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--only", default="known,aae,jaron,veal")
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--after", action="store_true", help="also run slide, polish and finer, which add steps at the end")
    parser.add_argument("--reach", action="store_true", help="also time how long g takes to the energy of solve")
    parser.add_argument("--limit", type=int, default=1800, help="seconds for one run")
    args = parser.parse_args()
    exe, out = args.exe.resolve(strict=True), args.out.resolve()
    only = args.only.split(",")
    failed = False
    ways = ["g", "solve", *(AFTER if args.after else [])]
    with ThreadPoolExecutor(args.jobs) as pool:
        jobs = {}
        for group, build in GROUPS.items():
            for name, case in build().items():
                if group in only or name in only:
                    jobs[name] = {way: pool.submit(run, exe, out, group, name, case, way, args.limit) for way in ways}
        for name, row in jobs.items():
            rows = {way: job.result() for way, job in row.items()}
            for way in ways:
                here, end = rows[way], rows[way].get("values", {})
                apart, failures = verdict(rows["g"], here) if way != "g" else (None, [])
                here.update(apart=apart, failures=failures)
                failed = failed or way == "solve" and bool(failures)
                print(f"{name if way == 'g' else '':22} {way:6} E {end.get('energy', 0):.11g}",
                      f"{apart:+.1e}" if apart is not None else "", f"P {end.get('body1.pressure', 0):.8g}",
                      f"{here.get('seconds', 0):.1f}s area {end.get('min_area', 0):.0e} edge {end.get('min_edge', 0):.0e}",
                      "eig", here.get("eigenvalues"), *("%d/%d" % tuple(pair) for pair in here.get("solves", [])),
                      "err", *(f"{key} {errors[-1]:.4g}" for key, errors in here.get("errors", {}).items()),
                      "FAIL " + "; ".join(failures) if failures else "", flush=True)
            if args.reach and not rows["g"].get("error") and not rows["solve"].get("error"):
                rows["reach"] = reach(exe, out, name, rows["g"], rows["solve"])
                print(f"{'':22} g reaches the energy of solve after", rows["reach"] or f"more than {REACH_SECONDS} s more", flush=True)
            (out / f"{name}.json").write_text(json.dumps(rows, indent=1), encoding="utf-8")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
