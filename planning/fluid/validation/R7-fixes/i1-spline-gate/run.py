"""Task 62a I1 gate: runs the four fixtures in the pinned CLI and compares."""
import concurrent.futures
import re
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[4]
CLI = ROOT / "build-native/bin/evolver.exe"
NAMES = ["line-exact-zero-g", "spline-levelset-zero-g", "line-exact-gravity", "spline-levelset-gravity"]
TOLERANCE = 1e-6


def run(name):
    out = HERE / (name + "-transcript.txt")
    with open(out, "wb") as stream:
        code = subprocess.run([str(CLI), "-x", "-f", str(HERE / "schedule.cmd"), str(HERE / (name + ".fe"))],
                              stdout=stream, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                              cwd=str(ROOT)).returncode
    return name, code


def parse(name):
    text = (HERE / (name + "-transcript.txt")).read_text(errors="replace")
    steps = {}
    for m in re.finditer(r"^GATE (\w+) energy (\S+) volume (\S+) target (\S+) vertices (\d+) facets (\d+)", text, re.M):
        steps[m.group(1)] = [float(m.group(2)), float(m.group(3)), float(m.group(4)), int(m.group(5)), int(m.group(6))]
    errors = [line for line in text.splitlines() if line.startswith("ERROR")]
    return steps, errors


def relative(a, b):
    return abs(a - b) / max(abs(a), abs(b), 1e-300)


def main():
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        codes = dict(pool.map(run, NAMES))
    lines = []
    ok = True
    data = {}
    for name in NAMES:
        steps, errors = parse(name)
        data[name] = (steps, errors)
        lines.append(f"{name}: exit {codes[name]}, errors {len(errors)}")
        for step in ["start", "solve", "settle", "final"]:
            if step in steps:
                e, v, t, nv, nf = steps[step]
                lines.append(f"  {step:6s} energy {e:.17g} volume {v:.17g} target {t:.17g} vertices {nv} facets {nf}")
        for error in errors:
            lines.append("  " + error)
    for case in ["zero-g", "gravity"]:
        exact = data["line-exact-" + case]
        spline = data["spline-levelset-" + case]
        if "final" not in exact[0] or "final" not in spline[0] or exact[1] or spline[1]:
            lines.append(f"GATE {case}: FAIL (a run did not finish cleanly)")
            ok = False
            continue
        start = relative(exact[0]["start"][0], spline[0]["start"][0])
        final = relative(exact[0]["final"][0], spline[0]["final"][0])
        verdict = "PASS" if final <= TOLERANCE else "FAIL"
        ok &= verdict == "PASS"
        lines.append(f"GATE {case}: start relative {start:.6g} (diagnostic); final relative {final:.17g}; tolerance {TOLERANCE:g}: {verdict}")
        for name, run_data in (("line-exact", exact), ("spline-levelset", spline)):
            steps = run_data[0]
            drift = relative(steps["settle"][0], steps["final"][0])
            volume = relative(steps["final"][1], steps["final"][2])
            lines.append(f"  {name}-{case}: settle-to-final drift {drift:.6g}, final volume vs target {volume:.6g} (diagnostics)")
    lines.append("OVERALL " + ("PASS" if ok else "FAIL"))
    (HERE / "results.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
