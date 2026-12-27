"""Compare two engines model by model: did a change keep the physics?

Both engines run the setup and work of every row in models.csv on one thread. The
roundoff class runs the row's shorter roundoff commands where there are any.
Compared are the total energy, every quantity, each body's volume and pressure,
the largest constraint residual, the scale and step count of every iteration
and all vertex coordinates of a dump, which stores numbers exactly.

  identical  every printed line and the whole dump are the same
  roundoff   energy, quantities, volumes and pressures agree to 1e-12 relative,
             coordinates to 1e-10 of the model size, step scales to 6 digits,
             and the constraint residual is no worse

A number that cancels to zero has no relative accuracy: one that is below 1e-12
of the model's largest result in both runs counts as zero. Exit code 1 if any
model fails.

    py -3 scripts/perf/parity.py --base build-baseline/evolver.exe
        --new build-native/bin/evolver.exe --class roundoff --quick

--perturb 1e-15 moves the free vertices of the new run by that fraction first.
With --base and --new the same engine it shows how far roundoff alone grows.

--ignore-memory leaves the "Total data memory" lines out of the identical comparison,
for a change that uses more or less memory on purpose.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
from math import dist, floor, isfinite, log10
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from threading import BoundedSemaphore

ROOT = Path(__file__).resolve().parents[2]
VALUE_LIMIT = 1e-12
POINT_LIMIT = 1e-10
SLOTS = BoundedSemaphore(8)  # engines running at once
MEMORY = re.compile(r"Total data memory: .*")
ITERATION = re.compile(r"^\s*(\d+)\. .*?energy:\s*(\S+)\s+scale:\s*(\S+)", re.M)


def models(names, quick):
    with open(ROOT / "scripts/perf/models.csv", encoding="utf-8") as file:
        rows = list(csv.DictReader(line for line in file if line.strip() and line[0] != "#"))
    unknown = set(names) - {row["name"] for row in rows}
    if unknown:
        raise SystemExit(f"No such model in models.csv: {', '.join(sorted(unknown))}")
    return [row for row in rows if (not names or row["name"] in names)
            and (not quick or row["quick"] == "yes")]


def engine(exe, row, commands, folder):
    """Run the commands in folder and return the transcript."""
    folder.mkdir(parents=True, exist_ok=True)
    script = folder / "run.cmd"
    script.write_text("\n".join([*commands, "q", "q", ""]), encoding="ascii", newline="\n")
    env = {**os.environ, "EVOLVERPATH": f"{ROOT / 'fe'}{os.pathsep}{ROOT / 'doc'}"}
    env.pop("EVOLVER_PERF", None)
    # The same relative command file for both engines keeps the transcripts alike.
    with SLOTS:
        proc = subprocess.run([str(exe), "-x", "-p1", *(row["options"] or "").split(), "-f", "run.cmd",
                               str(ROOT / row["datafile"])], cwd=folder, env=env, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                              errors="replace", timeout=900)
    (folder / "out.txt").write_text(proc.stdout, encoding="utf-8")
    if proc.returncode:
        raise ValueError(f"exit code {proc.returncode}: " + " | ".join(proc.stdout.split("\n")[-6:]))
    return proc.stdout


def report(dump):
    """Commands that print the results, from the names in a dump of the loaded model."""
    text = re.sub(r"\\\r?\n\s*", "", dump)
    lines = ['printf "PARITY energy %.17g\\n", total_energy', 'printf "PARITY scale %.17g\\n", scale',
             'foreach body parity_b do printf "PARITY body%d.volume %.17g\\nPARITY body%d.pressure %.17g\\n", '
             "parity_b.id, parity_b.volume, parity_b.id, parity_b.pressure"]
    for name in dict.fromkeys(re.findall(r"^QUANTITY\s+(\w+)\s+\w", text, re.M)):
        lines.append(f'printf "PARITY {name} %.17g\\n", {name}.value')
    found = re.findall(r"^CONSTRAINT\s+(\w+)([^\n]*)\n(?:FUNCTION|FORMULA):([^\n]*)", text, re.M)
    if len(found) != len(set(re.findall(r"^CONSTRAINT\s+(\w+)(?!\w*;)", text, re.M))):
        raise ValueError("a constraint in the dump was not understood")
    for name, flags, formula in found:
        # Conditions use == or >=; a lone = separates the two sides.
        left, *right = re.split(r"(?<![<>=!:])=(?!=)", formula)
        value = f"({left})" + "".join(f"-({side})" for side in right)
        size = (f"maximum(0,-({value}))" if "NONNEGATIVE" in flags else
                f"maximum(0,{value})" if "NONPOSITIVE" in flags else f"abs({value})")
        where = "" if "GLOBAL" in flags else f" where on_constraint {name}"
        lines.append(f'printf "PARITY residual.{name} %.17g\\n", maximum(0,max(vertex{where},{size}))')
    return lines


def points(dump):
    section = re.search(r"^vertices\s*(?:/\*.*?\*/)?\s*$(.*?)^edges", dump, re.M | re.S)
    result = {}
    for line in section[1].splitlines():
        words = line.split()
        if words and words[0].isdigit():
            place = []
            for word in words[1:]:
                try:
                    place.append(float(word))
                except ValueError:
                    break
            result[int(words[0])] = place
    if not result:
        raise ValueError("no vertices in the dump")
    return result


def collect(exe, row, commands, folder):
    text = engine(exe, row, commands, folder)
    values = {name: float(value) for name, value in re.findall(r"^PARITY (\S+) (\S+)\s*$", text, re.M)}
    dump = (folder / "end.dmp").read_text(encoding="utf-8", errors="replace")
    return text, values, dump


def printed_alike(a, b):
    """Whether two %g numbers differ by at most one unit in their sixth digit."""
    x, y = float(a), float(b)
    size = max(abs(x), abs(y))
    return x == y or abs(x - y) <= 1.001 * 10 ** (floor(log10(size)) - 5)


def compare(kind, base, new):
    """Return the failures and a short summary."""
    (text_a, a, dump_a), (text_b, b, dump_b) = base, new
    failures = []
    if a.keys() != b.keys():
        return ["different set of results: " + ", ".join(sorted(a.keys() ^ b.keys()))], ""
    broken = [name for name in a if not (isfinite(a[name]) and isfinite(b[name]))]
    if broken:
        return ["not finite: " + ", ".join(broken)], ""
    here, there = points(dump_a), points(dump_b)
    if here.keys() != there.keys() or any(len(here[i]) != len(there[i]) for i in here):
        return [f"different vertices: {len(here)} and {len(there)}"], ""
    corners = [[f(p) for f, p in zip([pick] * 9, zip(*here.values()))] for pick in (min, max)]
    size = dist(*corners)
    moved = max(dist(here[i], there[i]) for i in here) / size
    steps_a, steps_b = ITERATION.findall(text_a), ITERATION.findall(text_b)
    worst = ("", 0.0)
    largest = max(abs(x) for name, x in a.items() if name != "scale" and "residual." not in name)
    residual = 0.0
    for name, x in a.items():
        y = b[name]
        if name.startswith("residual."):
            residual = max(residual, y)
            if kind == "identical" and x != y:
                failures.append(f"{name} {x:.17g} / {y:.17g}")
            elif not y <= 1.000001 * x + VALUE_LIMIT * max(1, size):
                failures.append(f"{name} rose from {x:.3g} to {y:.3g}")
        elif name == "scale":
            if x != y if kind == "identical" else not printed_alike(f"{x:.6g}", f"{y:.6g}"):
                failures.append(f"scale {x:.17g} / {y:.17g}")
        else:
            top = max(abs(x), abs(y))
            off = abs(x - y) / top if top > VALUE_LIMIT * largest else 0
            worst = max(worst, (name, off), key=lambda item: item[1])
            if x != y if kind == "identical" else off > VALUE_LIMIT:
                failures.append(f"{name} {x:.17g} / {y:.17g} ({off:.2g})")
    if moved > (0 if kind == "identical" else POINT_LIMIT):
        failures.append(f"coordinates {moved:.2g} of the model size")
    if len(steps_a) != len(steps_b):
        failures.append(f"{len(steps_a)} / {len(steps_b)} steps")
    elif kind == "roundoff":
        for n, (one, two) in enumerate(zip(steps_a, steps_b), 1):
            if not printed_alike(one[2], two[2]):
                failures.append(f"step {n} scale {one[2]} / {two[2]}")
                break
    if kind == "identical":
        for what, one, two in (("output", text_a, text_b), ("dump", dump_a, dump_b)):
            if one != two:
                pairs = enumerate(zip(one.splitlines(), two.splitlines()), 1)
                n, lines = next(((n, pair) for n, pair in pairs if pair[0] != pair[1]), (0, ("length",) * 2))
                failures.append(f"{what} line {n}: {lines[0].strip()[:90]} / {lines[1].strip()[:90]}")
    summary = (f"{len(a)} values, worst {worst[1]:.2g} {worst[0]}; {len(here)} vertices, moved {moved:.2g}; "
               f"{len(steps_a)} steps; residual {residual:.2g}")
    return failures, summary


def check(row, args, out):
    folder = out / row["name"]
    engine(args.base, row, ['dump "start.dmp"'], folder / "names")
    start = (folder / "names/start.dmp").read_text(encoding="utf-8", errors="replace")
    work = f"{row['setup'] or ''};{row['work']}"
    if args.kind == "roundoff" and row["roundoff"]:
        work = row["roundoff"]
    work = [part.strip() for part in work.split(";") if part.strip()]
    commands = [*work, *report(start), 'dump "end.dmp"']
    shift = [f"set vertex x[1] x[1]*(1+{args.perturb!r}) where not fixed"] if args.perturb else []
    with ThreadPoolExecutor(2) as pool:
        base = pool.submit(collect, args.base, row, commands, folder / "base")
        new = pool.submit(collect, args.new, row, shift + commands, folder / "new")
        results = [base.result(), new.result()]
        if args.ignore_memory:
            results = [(MEMORY.sub("Total data memory", text), *rest) for text, *rest in results]
        return compare(args.kind, *results)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--new", type=Path, required=True)
    parser.add_argument("--class", dest="kind", choices=("identical", "roundoff"), required=True)
    parser.add_argument("--quick", action="store_true", help="only the rows marked quick")
    parser.add_argument("--models", default="", help="comma-separated row names")
    parser.add_argument("--perturb", type=float, default=0)
    parser.add_argument("--ignore-memory", action="store_true", help="do not compare the reported memory use")
    parser.add_argument("--out", type=Path, help="keep transcripts and dumps in this folder")
    args = parser.parse_args()
    args.base, args.new = args.base.resolve(strict=True), args.new.resolve(strict=True)
    rows = models([name for name in args.models.split(",") if name], args.quick)
    out = args.out.resolve() if args.out else Path(tempfile.mkdtemp(prefix="parity-"))
    failed = 0
    try:
        with ThreadPoolExecutor(8) as pool:
            # Rows that are not quick take longest, so they start first.
            jobs = {row["name"]: pool.submit(check, row, args, out)
                    for row in sorted(rows, key=lambda row: row["quick"] == "yes")}
            for name in [row["name"] for row in rows]:
                job = jobs[name]
                try:
                    failures, summary = job.result()
                except (OSError, ValueError, subprocess.SubprocessError) as error:
                    failures, summary = [str(error)], ""
                failed += bool(failures)
                more = f"; and {len(failures) - 4} more" if len(failures) > 4 else ""
                print(f"{'FAIL' if failures else 'PASS'} {name}: " +
                      ("; ".join(failures[:4]) + more if failures else summary), flush=True)
    finally:
        if not args.out:
            shutil.rmtree(out, ignore_errors=True)
    print(f"{len(rows) - failed} of {len(rows)} models pass ({args.kind})")
    return int(failed > 0)


if __name__ == "__main__":
    sys.exit(main())
