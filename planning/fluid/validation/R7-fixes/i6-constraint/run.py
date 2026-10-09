"""Task 62a I6: the Task 56 Constraint gate rerun on the pinned TDM CLI.
Datafiles, schedule and tolerances are the committed R6-constraint ones,
unchanged; only the CLI differs (build-native/bin/evolver.exe)."""
import concurrent.futures
import hashlib
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[4]
SOURCE = ROOT / "planning/fluid/validation/R6-constraint"
CLI = ROOT / "build-native/bin/evolver.exe"
RUNS = [("wall-drop", ""), ("constraint-drop", ""), ("wall-drop", ".replay"), ("constraint-drop", ".replay")]


def run(item):
    name, suffix = item
    with open(HERE / f"{name}{suffix}.transcript.txt", "wb") as out, open(HERE / f"{name}{suffix}.stderr.txt", "wb") as err:
        code = subprocess.run([str(CLI), "-x", "-f", str(SOURCE / "gate.cmd"), str(SOURCE / f"{name}.fe")],
                              stdout=out, stderr=err, stdin=subprocess.DEVNULL, cwd=str(ROOT)).returncode
    (HERE / f"{name}{suffix}.exit.txt").write_text(f"{code}\n")
    return code


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    codes = list(pool.map(run, RUNS))
lines = [f"CLI {CLI} sha256 {hashlib.sha256(CLI.read_bytes()).hexdigest()}"]
for name in ("wall-drop.fe", "constraint-drop.fe", "gate.cmd"):
    lines.append(f"{name} sha256 {hashlib.sha256((SOURCE / name).read_bytes()).hexdigest()}")
lines.append(f"exit codes {codes}")
(HERE / "provenance.txt").write_text("\n".join(lines) + "\n")
