"""Check active wall, cap and seam constraints in the Surface Evolver 2.70a CLI."""

import argparse
from hashlib import sha256
from pathlib import Path
import re
import subprocess


WALLS = ("x+3", "3-x", "y+2", "2-y", "z+2", "2-z")
CASES = ("global", "explicit", "edge-local", "vertex-local", "four-active")
TOL = 1e-12
MESH_COUNTS = ((4, 5, 2), (9, 16, 8), (25, 56, 32))

ALL_WALLS = " and ".join(f"on_constraint {i}" for i in range(1, 7))
ANY_WALL = ALL_WALLS.replace(" and ", " or ")
VERTEX_WALLS = ALL_WALLS.replace("on_constraint", "vv.on_constraint")
COMMANDS = f"""wall_probe := {{
    printf "PROBE mesh %d %d %d %.17g\\n",vertex_count,edge_count,facet_count,total_area;
    foreach vertex vv do printf "PROBE vertex %d %.17g %.17g %.17g %d %d %d %d %d %d %d\\n",
        vv.id,vv.x,vv.y,vv.z,({VERTEX_WALLS}),
        vv.on_constraint seam,vv.on_constraint opening,
        vv.hit_constraint 2,vv.hit_constraint 6,vv.hit_constraint seam,vv.hit_constraint opening;
    printf "PROBE tags %d %d %d %d %d %d %d %d\\n",
        sum(edge,{ALL_WALLS}),sum(facet,{ALL_WALLS}),
        sum(edge,{ANY_WALL}),sum(facet,{ANY_WALL}),
        sum(edge,on_constraint seam),sum(facet,on_constraint seam),
        sum(edge,on_constraint opening),sum(facet,on_constraint opening);
}}
wall_probe
r
wall_probe
r
wall_probe
q
q
"""


def panel(case):
    wall_mode = "" if case == "explicit" else " global"
    lines = []
    for number, formula in enumerate(WALLS, 1):
        lines.extend((f"constraint {number}{wall_mode} nonnegative", f"formula: {formula} = 0"))
    if case == "four-active":
        # A redundant side plane makes the side/cap/seam intersection overconstrained.
        lines.extend(("constraint 9 global nonnegative", "formula: 3-x = 0"))
    lines.extend(("constraint seam", "formula: y = 0",
                  "constraint opening nonnegative", "formula: x-1 = 0"))
    tags = " constraints 1 2 3 4 5 6 seam opening" if case == "explicit" else " constraints seam opening"
    edge_tags = "" if case == "vertex-local" else tags
    facet_tags = "" if case in ("vertex-local", "edge-local") else tags
    # These input points deliberately penetrate the planes by 1/8.
    lines.extend(("", "vertices"))
    lines.extend(row + tags for row in (
        "1 0.875 0.125 1", "2 3.125 0.125 1", "3 3.125 0.125 2.125", "4 0.875 0.125 2.125"))
    lines.extend(("", "edges"))
    lines.extend(row + edge_tags for row in ("1 1 2", "2 2 3", "3 3 4", "4 4 1", "5 1 3"))
    lines.extend(("", "faces"))
    lines.extend(row + facet_tags for row in ("1 1 2 -5", "2 5 3 4"))
    return "\n".join(lines) + "\n"


def check(condition, case, detail):
    if not condition:
        raise SystemExit(f"{case}: {detail}")


def verify_meshes(case, output):
    counts = re.findall(r"PROBE mesh (\d+) (\d+) (\d+) (\S+)", output)
    check(len(counts) == len(MESH_COUNTS), case, f"missing mesh stages: {counts}")
    tag_rows = re.findall(r"PROBE tags ([\d ]+)", output)
    check(len(tag_rows) == len(counts), case, f"missing tag rows: {tag_rows}")
    stages = output.split("PROBE mesh ")[1:]
    for level, (counts_row, tags_row, stage) in enumerate(zip(counts, tag_rows, stages)):
        nv, ne, nf = MESH_COUNTS[level]
        name = f"{case}, refinement {level}"
        check(tuple(map(int, counts_row[:3])) == (nv, ne, nf), name, f"mesh counts {counts_row}")
        check(abs(float(counts_row[3]) - 2) <= TOL, name, f"panel area {counts_row[3]}")
        wall_counts = (ne, nf) if case == "explicit" else (0, 0)
        local_counts = (ne, nf)
        if case == "edge-local":
            local_counts = (5 * 2**level, 0)
        if case == "vertex-local":
            local_counts = (0, 0)
        check(tuple(map(int, tags_row.split())) == wall_counts * 2 + local_counts * 2,
              name, f"edge/facet tag counts {tags_row}")

        expected_grid = {(1 + 2 * i / 2**level, 0, 1 + j / 2**level)
                         for i in range(2**level + 1) for j in range(2**level + 1)}
        measured_grid = set()
        hit_counts = [0] * 4
        local_vertices = 0
        rows = re.findall(r"PROBE vertex ([^\r\n]+)", stage)
        check(len(rows) == nv, name, f"read {len(rows)} vertex rows")
        for row in rows:
            ident, sx, sy, sz, *flags = row.split()
            position = tuple(map(float, (sx, sy, sz)))
            grid_point = min(expected_grid, key=lambda point: sum(
                (actual - expected)**2 for actual, expected in zip(position, point)))
            check(all(abs(a - b) <= TOL for a, b in zip(position, grid_point)),
                  name, f"vertex {ident} is off the projected grid: {position}")
            measured_grid.add(grid_point)
            x, _, z = grid_point
            corner = x in (1, 3) and z in (1, 2)
            original_edge = x in (1, 3) or z in (1, 2) or z == 1 + (x - 1) / 2
            local = (case in ("global", "explicit") or
                     (case == "edge-local" and original_edge) or corner)
            hits = (int(x == 3), int(z == 2), int(local), int(local and x == 1))
            check(tuple(map(int, flags)) == (1, int(local), int(local), *hits),
                  name, f"vertex {ident} at {position} has unexpected flags {flags}")
            hit_counts = [total + hit for total, hit in zip(hit_counts, hits)]
            local_vertices += local
        check(measured_grid == expected_grid, name, "missing or duplicate grid positions")
        print(f"PASS {name}: V/E/F {nv}/{ne}/{nf}; seam and opening on {local_vertices}/{nv} vertices;"
              f" active side/cap/seam/opening {hit_counts}; area {counts_row[3]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    args.out.mkdir(parents=True, exist_ok=True)
    print(f"CLI {cli} sha256={sha256(cli.read_bytes()).hexdigest()}")
    (args.out / "wall-probe.cmd").write_bytes(COMMANDS.encode("ascii"))
    for case in CASES:
        source = args.out.resolve() / f"{case}.fe"
        source.write_bytes(panel(case).encode("ascii"))
        argv = [str(cli), "-p1", "-x", str(source)]
        print(f"{case}: sha256={sha256(source.read_bytes()).hexdigest()}")
        print(subprocess.list2cmdline(argv))
        run = subprocess.run(argv, input=COMMANDS, text=True, encoding="ascii", errors="replace",
                             cwd=args.out, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)
        (args.out / f"{case}.log").write_text(run.stdout, encoding="utf-8")
        check("Surface Evolver Version 2.70a" in run.stdout, case, "expected the 2.70a CLI")
        errors = re.findall(r"(?:ERROR|WARNING) \d+:[^\r\n]*", run.stdout)
        if case == "four-active":
            check(errors == ["ERROR 5883: Vertex 3 hits more constraints than dimension of space."],
                  case, f"expected the four-active projection diagnostic, got {errors}")
            check("PROBE mesh" not in run.stdout, case, "unexpected mesh after load failure")
            print(f"PASS {case}: {errors[0]}")
        else:
            check(run.returncode == 0 and not errors, case, f"exit {run.returncode}, diagnostics {errors}")
            verify_meshes(case, run.stdout)


if __name__ == "__main__":
    main()
