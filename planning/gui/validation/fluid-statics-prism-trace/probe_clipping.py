"""Record the clipper's minimum facet angle for the circular drop fixture."""

import argparse
import os
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[4]
    out = args.out.resolve()
    out.mkdir(parents=True)
    source = repo / "gui" / "fluid" / "clipmesh.cpp"
    probe = out / "clipmesh.cpp"
    # Link an instrumented copy ahead of the frozen unit archive. Only add
    # readouts, leaving the clipper's comparisons and return values intact.
    code = source.read_text(encoding="utf-8")
    assignment = "result.minAngleDegrees=minAngle(result.mesh);"
    assert code.count(assignment) == 1
    logging = """
    std::fprintf(stderr, "CLIP h=%.17g faces=%lld loops=%lld min_angle=%.17g\\n",
        in.h, static_cast<long long>(result.mesh.triangles.size()),
        static_cast<long long>(result.loops.size()), result.minAngleDegrees);
    """
    probe.write_text("#include <cstdio>\n" + code.replace(assignment, assignment + logging),
                     encoding="utf-8")
    emitter = Path(__file__).resolve().parent.parent / "fluid-statics-side-drop-reference"
    build = repo / "build-gui-270" / "gui"
    unit = "CMakeFiles/evolver-gui-unit.dir"
    env = os.environ.copy()
    compiler = Path(r"C:\Qt\Tools\mingw1310_64\bin\g++.exe")
    env["PATH"] = f"{compiler.parent};" + r"C:\Qt\6.8.3\mingw_64\bin;" + env["PATH"]
    exe = out / "emit-circle-probe.exe"
    with (out / "compile.txt").open("wb") as log:
        subprocess.run([str(compiler), "-std=c++17", "-O2", f"-I{source.parent}",
                        f"@{unit}/includes_CXX.rsp", str(emitter / "emit_circle.cpp"),
                        str(probe), f"{unit}/objects.a", f"@{unit}/linkLibs.rsp", "-o", str(exe)],
                       cwd=build, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    results = {}
    for h in ("0.24", "0.20", "0.18", "0.16", "0.14", "0.12"):
        case = out / h
        case.mkdir()
        run = subprocess.run([str(exe), str(case), h], env=env, capture_output=True, text=True)
        (case / "transcript.txt").write_text(run.stdout + run.stderr, encoding="utf-8")
        samples = [line for line in run.stderr.splitlines() if line.startswith("CLIP ")]
        print(h, run.returncode, *samples, sep="\n")
        results[h] = (run.returncode, samples)
    if any(code != (0 if h == "0.12" else 1) or not samples
           for h, (code, samples) in results.items()):
        raise ValueError("Trace did not reproduce the baseline generator disposition")


if __name__ == "__main__":
    main()
