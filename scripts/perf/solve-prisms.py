"""Run the vane prism references of known-answers.py with g and with solve.

Every g 10 and g 100 of run_reference.py becomes solve. These references never reach
an equilibrium, and facets shrink to nothing in them, so the energies show only that
solve does not get stuck above g. Exit code 1 if it ends higher in any stage.

    py -3 scripts/perf/solve-prisms.py build-native/bin/evolver.exe --out build-native/t22/prisms
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import re
import runpy
import shutil
import sys
import time

VALIDATION = Path(__file__).resolve().parents[2] / "planning/gui/validation"
CASES = ("w2-0.05", "w2-0.025", "capped-0.05", "capped-0.025")
STAGES = ("zero", "loaded", "fill")


def run(job):
    exe, out, case, way = job
    module = runpy.run_path(str(VALIDATION / "fluid-statics-prism-reference/run_reference.py"))
    source = runpy.run_path(str(VALIDATION / "fluid-statics-fs1/prism-reference.py"))
    names = module["run_case"].__globals__
    stream = names["command_stream"]
    if way == "solve":
        names["command_stream"] = lambda *a: re.sub(r"(?m)^g 10+$", "solve", stream(*a))
    folder, sealed = out / f"{case}-{way}", case.startswith("capped")
    shutil.rmtree(folder, ignore_errors=True)
    begin = time.time()
    result = module["run_case"](folder, exe, source, sealed, float(case.split("-")[1]), "fixed", False)
    result = result or module["qualify"](folder, sealed, False)
    return result, time.time() - begin


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    exe, out = args.exe.resolve(strict=True), args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    jobs = [(exe, out, case, way) for case in CASES for way in ("g", "solve")]
    with ProcessPoolExecutor(len(jobs)) as pool:
        results = dict(zip([job[2:] for job in jobs], pool.map(run, jobs)))
    failed = False
    for case in CASES:
        energies = {}
        for way in ("g", "solve"):
            result, seconds = results[case, way]
            if "error" in result:
                print(f"{case:13} {way:6} {result['error']}")
                failed = True
                continue
            energies[way] = [result[stage]["engine"]["energy"] for stage in STAGES]
            wall = any("Wall violation" in issue for stage in STAGES for issue in result[stage]["issues"])
            print(f"{case:13} {way:6}", *(f"{energy:.6f}" for energy in energies[way]), f"{seconds:.1f}s",
                  "smallest facet %.0e" % min(result[stage]["mesh"]["min_facet_area"] for stage in STAGES),
                  "film in a vane" if wall else "")
        if len(energies) == 2 and any(b > a + 1e-9*abs(a) for a, b in zip(energies["g"], energies["solve"])):
            print(f"{case:13} FAIL solve ends above g")
            failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
