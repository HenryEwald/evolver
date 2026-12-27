"""Solve generated fluid designs with their gradient and their newton schedule.

Reads <dir>/<design>/{gradient,newton}.fe, which the unit suite newtonDesignEmission
writes. All runs go in parallel. A design fails if newton does not certify or if
its energy is above that of gradient by more than --tolerance (relative).

    NEWTON_DESIGN_DIR=<dir> evolver-gui-unit newtonDesignEmission
    py -3 scripts/perf/newton-designs.py bin/evolver.exe <dir> [--only 01,05] [--limit 50]
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import subprocess
import sys
import time

COMMANDS = ('fluid_solve;\nprintf "RESULT %.15g %.3g\\n", total_energy, '
            'max(body where target > 0, abs(volume - target)/target);\n')
FLAG = 'printf "FLAG %d %d\\n", fluid_relax_converged, solve_status;\n'


def run(job):
    exe, folder, schedule, limit = job
    text = COMMANDS + (FLAG if schedule == "newton" else "") + "q\nq\n"
    (folder / f"{schedule}.cmd").write_text(text, encoding="ascii")
    begin = time.time()
    with open(folder / f"{schedule}.txt", "w+", encoding="utf-8", errors="replace") as out:
        try:
            subprocess.run([exe, "-x", "-p1", "-f", f"{schedule}.cmd", f"{schedule}.fe"], cwd=folder, stdout=out,
                           stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=limit)
        except subprocess.TimeoutExpired:
            return None
        out.seek(0)
        text = out.read()
    result = re.search(r"^RESULT (\S+) (\S+)", text, re.M)
    flag = re.search(r"^FLAG (\d+) (\d+)", text, re.M)
    if not result or (schedule == "newton" and not flag):
        return None
    return float(result[1]), float(result[2]), flag and (int(flag[1]), int(flag[2])), time.time() - begin


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("exe")
    parser.add_argument("dir", type=Path)
    parser.add_argument("--only", default="", help="prefixes of design names")
    parser.add_argument("--limit", type=float, default=50, help="seconds for one run")
    parser.add_argument("--tolerance", type=float, default=1e-9)
    args = parser.parse_args()
    exe = str(Path(args.exe).resolve())
    chosen = tuple(args.only.split(",")) if args.only else ("",)
    folders = [f for f in sorted(args.dir.resolve().iterdir()) if (f / "newton.fe").exists() and f.name.startswith(chosen)]
    if not folders:
        sys.exit("no designs found")
    jobs = [(exe, f, s, args.limit) for f in folders for s in ("gradient", "newton")]
    with ThreadPoolExecutor(16) as pool:
        results = list(pool.map(run, jobs))
    failed = 0
    print(f"{'design':20}{'gradient':>18}{'newton':>18}{'relative':>10} flag status  volume    seconds")
    for folder, gradient, newton in zip(folders, results[::2], results[1::2]):
        if not gradient or not newton:
            print(f"{folder.name:20} FAIL: no result from {'newton' if gradient else 'gradient'}")
            failed += 1
            continue
        change = (newton[0] - gradient[0]) / max(abs(gradient[0]), 1e-300)
        good = newton[2][0] == 1 and change <= args.tolerance
        failed += not good
        print(f"{folder.name:20}{gradient[0]:18.12g}{newton[0]:18.12g}{change:+10.1e} {newton[2][0]:4} {newton[2][1]:6}  {newton[1]:.1e}"
              f"  {gradient[3]:.1f} -> {newton[3]:.1f}{'' if good else '  FAIL'}")
    print(f"{len(folders) - failed} of {len(folders)} pass")
    return failed > 0


if __name__ == "__main__":
    sys.exit(main())
