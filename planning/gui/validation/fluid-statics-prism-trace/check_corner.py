"""Exercise a real pair of prism sides meeting a seam at an end cap."""

import argparse
from hashlib import sha256
from math import hypot
from pathlib import Path
import re
import runpy
import subprocess


COMMANDS = r"""probe := {
    printf "PANEL %d %d %d %.17g\n",vertex_count,edge_count,facet_count,total_area;
    foreach vertex vv do printf "CORNER %d %.17g %.17g %.17g %d %d %d %d\n",
        vv.id,vv.x,vv.y,vv.z,vv.hit_constraint 2,vv.hit_constraint 4,
        vv.hit_constraint 6,vv.hit_constraint seam;
}
probe
r
probe
r
probe
q
q
"""


def make_panel(source, slope, right, reduce_side):
    formula = "2*x-3*y = 0" if slope == 2 / 3 else "3*x-4*y = 0"
    source = source.replace("formula: y = 0", f"formula: {formula}")
    for number, old_x, new_x, z in ((1, .875, .875, 1), (2, 3.125, right, 1),
                                     (3, 3.125, right, 2.125), (4, .875, .875, 2.125)):
        previous = f"{number} {old_x} 0.125 {z} constraints"
        assert source.count(previous) == 1
        source = source.replace(previous, f"{number} {new_x} {slope*new_x:.17g} {z} constraints")
    if reduce_side:
        # On this isolated tied seam, 3-x >= 0 implies 2-y >= 0.
        source = source.replace("constraint 4 global nonnegative", "constraint 4 nonnegative")
    return source.encode("ascii")


def run(cli, out, source, name, slope, right, reduced, rejects):
    panel = make_panel(source, slope, right, reduced)
    model = out / f"{name}.fe"
    model.write_bytes(panel)
    proc = subprocess.run([str(cli), "-p1", "-x", model.name], cwd=out, input=COMMANDS.encode("ascii"),
                          capture_output=True, timeout=15)
    transcript = (proc.stdout + proc.stderr).decode(errors="replace")
    (out / f"{name}.txt").write_text(transcript, encoding="utf-8")
    diagnostics = [line.strip() for line in re.findall(r"(?:ERROR|WARNING) \d+:[^\r\n]+",
                                                        transcript)]
    mesh_rows = re.findall(r"PANEL (\d+) (\d+) (\d+) (\S+)", transcript)
    top = re.findall(r"CORNER 3 ([^\r\n]+)", transcript)
    if rejects:
        assert proc.returncode != 0 and not mesh_rows
        assert diagnostics[-1] == "ERROR 5883: Vertex 3 hits more constraints than dimension of space."
        expected = (["WARNING 1792: Vertex 2 doesn't converge to constraint seam after 10 iterations."]
                    if slope == 0.75 else [])
        assert diagnostics[:-1] == expected
    else:
        assert proc.returncode == 0 and not diagnostics
        assert len(mesh_rows) == len(top) == 3
        for sizes, row, vertex in zip(((4, 5, 2), (9, 16, 8), (25, 56, 32)),
                                      mesh_rows, top, strict=True):
            x_right = min(3, 2 / slope)
            assert tuple(map(int, row[:3])) == sizes
            assert abs(float(row[3]) - (x_right - 1) * hypot(1, slope)) < 1e-12
            coordinates = tuple(map(float, vertex.split()[:3]))
            assert max(abs(a - b) for a, b in zip(coordinates, (x_right, slope*x_right, 2))) < 1e-12
            assert tuple(map(int, vertex.split()[3:])) == (int(reduced), int(not reduced), 1, 1)
    print(name, sha256(panel).hexdigest(), diagnostics or [mesh_rows[-1], top[-1]])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    args.out.mkdir(parents=True)
    cli = args.cli.resolve(strict=True)
    baseline = Path(__file__).resolve().parent.parent / "fluid-statics-prism-wall-probe"
    source = runpy.run_path(str(baseline / "check_prism_wall.py"))["panel"]("global")
    (args.out / "run.cmd").write_bytes(COMMANDS.encode("ascii"))
    print("Commands SHA-256", sha256(COMMANDS.encode("ascii")).hexdigest())
    run(cli, args.out, source, "tied-corner", 2 / 3, 3.125, False, True)
    run(cli, args.out, source, "near-corner-overstep", 0.75, 3.125, False, True)
    run(cli, args.out, source, "near-corner-single-side", 0.75, 2.8, False, False)
    run(cli, args.out, source, "tied-seam-reduced", 2 / 3, 3.125, True, False)


if __name__ == "__main__":
    main()
