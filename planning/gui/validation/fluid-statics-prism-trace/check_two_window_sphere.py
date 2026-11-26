"""Solve a two-window spherical gas control with shorter full-height vane tips."""

import argparse
from hashlib import sha256
from itertools import pairwise, product
import json
from math import hypot, pi, sqrt
from pathlib import Path
import re
import runpy
import subprocess


TIP = 0.6
VOLUME = 4.21395095554837
RADIUS = (3 * VOLUME / (4 * pi)) ** (1 / 3)
CENTER = (0.96, 0.96, 0)
EXACT_ENERGY = 4 * pi * RADIUS**2
EXACT_PRESSURE = 2 / RADIUS
COMMANDS = """conj_grad on
g {steps}
conj_grad off
{finish}printf "SPHERE %.17g %.17g %.17g\\n", total_energy, body[1].pressure, body[1].volume
dump "solved.dmp"
q
q
"""


def make_mesh(divisions, audit):
    """Use a cube chart with a circular plane cut inside each of two faces."""
    vertex_by_key, points, triangles = {}, {}, []
    area_vector = audit["area_vector"]
    cap_chart_radius = sqrt((RADIUS / CENTER[0])**2 - 1)
    cut = divisions // 4
    cut_fraction = cut / divisions

    def vertex(axis, sign, i, j):
        tangents = [coordinate for coordinate in range(3) if coordinate != axis]
        key = [0, 0, 0]
        key[axis], key[tangents[0]], key[tangents[1]] = sign * divisions, i, j
        key = tuple(key)
        if key in vertex_by_key:
            return vertex_by_key[key]
        polar_cap = axis < 2 and sign == -1
        ring = max(abs(i), abs(j))
        chart = [coordinate / divisions for coordinate in key]
        if polar_cap and ring:
            outer_radius = hypot(i, j) / ring
            t = ring / divisions
            if ring <= cut:
                radial = cap_chart_radius * t / cut_fraction
            else:
                radial = cap_chart_radius + (outer_radius - cap_chart_radius) * (
                    (t - cut_fraction) / (1 - cut_fraction))
            chart[tangents[0]], chart[tangents[1]] = (
                i * radial / hypot(i, j), j * radial / hypot(i, j))
        factor = RADIUS / hypot(*chart)
        point = tuple(c + k * factor for c, k in zip(CENTER, chart))
        if polar_cap and ring == cut:
            point = tuple(0 if index == axis else xyz for index, xyz in enumerate(point))
        number = len(points) + 1
        vertex_by_key[key], points[number] = number, point
        return number

    for normal_axis, sign in product(range(3), (-1, 1)):
        for i, j in product(range(-divisions, divisions), repeat=2):
            a, b, c, d = [vertex(normal_axis, sign, u, v) for u, v in
                           ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))]
            diagonals = (((a, b, c), (a, c, d)), ((a, b, d), (b, c, d)))
            pick = (i + j) % 2
            if normal_axis < 2 and sign < 0:
                # Join a cut-ring corner to the opposite grid vertex
                # so the cap has no triangle with all three corners on its rim.
                if any(all(points[n][normal_axis] == 0 for n in face)
                       for face in diagonals[pick]):
                    pick = 1 - pick
            diagonal = diagonals[pick]
            for triangle in diagonal:
                xyz = tuple(points[index] for index in triangle)
                outward = area_vector(*xyz)[normal_axis] * sign > 0
                triangles.append(triangle if outward else triangle[::-1])

    initial = audit["integrals"]((tuple(points[n] for n in face) for face in triangles),
                                 (0, 0, 0))[0]
    # Rescale about the vessel origin to hit the polyhedral target exactly.
    # This leaves both window planes invariant.
    scale = (VOLUME / initial) ** (1 / 3)
    return {n: tuple(scale * c for c in p) for n, p in points.items()}, triangles


def emit(base, divisions, audit):
    points, triangles = make_mesh(divisions, audit)
    edges, faces = {}, []

    def quadrant(points):
        values = [[p[k] for p in points] for k in (0, 1)]
        assert all(min(v) >= 0 or max(v) <= 0 for v in values)
        return " ".join(axis + ("neg" if min(v) < 0 else "pos")
                        for axis, v in zip(("x", "y"), values))

    def tags(indices):
        coords = [points[n] for n in indices]
        if all(p[0] == 0 for p in coords):
            return "xzero ywindow"
        if all(p[1] == 0 for p in coords):
            return "yzero xwindow"
        return quadrant(coords)

    for face_id, triangle in enumerate(triangles, 1):
        loop = []
        for start, end in pairwise((*triangle, triangle[0])):
            key = tuple(sorted((start, end)))
            edge_id = edges.setdefault(key, len(edges) + 1)
            loop.append(edge_id if (start, end) == key else -edge_id)
        face_tags = quadrant([points[n] for n in triangle])
        faces.append(f"{face_id} {' '.join(map(str, loop))} constraints {face_tags}")
    head, _ = base.split("\nvertices\n", 1)
    head = re.sub(r"^// .*\n", "", head, flags=re.M)
    head, replaced = re.subn(r"(formula: [xy])-1(?:\.0)? = 0", rf"\g<1>-{TIP} = 0", head)
    if replaced != 2:
        raise ValueError("Expected the two unit-tip window constraints")
    vertices = "\n".join(f"{n} {' '.join(format(c, '.17g') for c in p)} constraints {tags([n])}"
                         for n, p in points.items())
    edge_rows = "\n".join(f"{n} {u} {v} constraints {tags([u, v])}"
                          for (u, v), n in edges.items())
    body = "1 " + " ".join(map(str, range(1, len(faces) + 1))) + f" volume {VOLUME:.17g}"
    return ("// Zero-load spherical control with shortened vane tips.\n" + head + "\nvertices\n"
            + vertices + "\nedges\n" + edge_rows + "\nfaces\n" + "\n".join(faces)
            + "\nbodies\n" + body + "\n")


def check(cli, base, out, divisions, audit, commands):
    out.mkdir()
    seed = emit(base, divisions, audit).encode("ascii")
    (out / "sphere.fe").write_bytes(seed)
    (out / "run.cmd").write_bytes(commands)
    energies = []
    for log in ("transcript.txt", "replay.txt"):
        with (out / log).open("wb") as transcript:
            subprocess.run([str(cli), "-p1", "-x", "sphere.fe"], input=commands,
                           cwd=out, stdout=transcript, stderr=subprocess.STDOUT,
                           check=True, timeout=180)
        observed = (out / log).read_text(errors="replace")
        if re.search(r"(?:ERROR|WARNING) \d+|WARNING! Zero area", observed, re.I):
            raise ValueError(f"Evolver warning in {log}")
        energy, pressure, volume = map(float, re.search(
            r"SPHERE ([-+.e\d ]+)\n", observed, re.I)[1].split())
        energies.append(energy)
        if log == "transcript.txt":
            (out / "solved.dmp").rename(out / "first.dmp")
    mesh = audit["audit"](out / "first.dmp")
    vertices, edges, facets, *_ = audit["mesh_from_dump"](out / "first.dmp", False)
    contacts = 0
    for loop, _, _ in facets.values():
        xyz = [vertices[edges[abs(e)][0][int(e < 0)]][0] for e in loop]
        normalized = [(x / TIP, y / TIP, z) for x, y, z in xyz]
        contacts += sum(audit["intersects_material"](normalized, plane)
                        for plane in audit["PLANES"])
    widths = mesh["openings"]
    tip_clearance = min(loop["tip_margin"] for loop in widths.values()) + 1 - TIP
    residuals = dict(relative_energy=energy / EXACT_ENERGY - 1,
                     relative_pressure=pressure / EXACT_PRESSURE - 1,
                     target_volume=volume - VOLUME, volume_closure=mesh["volume"] - volume,
                     relative_replay=abs(energies[1] - energies[0]) / abs(energies[0]))
    topology = (mesh["components"] == 1 and mesh["euler"] == 2
                and mesh["nonmanifold_vertex_links"] == 0
                and mesh["wall_violation"] < 0 and contacts == 0 and tip_clearance > 0
                and set(widths) == {"xwindow", "ywindow"}
                and all(w["closed_loop"] and w["width"] >= 0.01
                        and w["max_plane_error"] <= 1e-8 for w in widths.values()))
    passed = (topology and mesh["edge_ratio"] <= 10 and mesh["area_ratio"] <= 100
              and abs(residuals["relative_energy"]) <= 0.001
              and abs(residuals["relative_pressure"]) <= 0.002
              and abs(residuals["target_volume"]) <= 1e-8
              and abs(residuals["volume_closure"]) <= 1e-8
              and residuals["relative_replay"] <= 1e-12)
    return dict(input_sha256=sha256(seed).hexdigest(), energy=energy, pressure=pressure,
                volume=volume, errors=residuals, mesh_counts=mesh["vef"],
                edge_ratio=mesh["edge_ratio"], area_ratio=mesh["area_ratio"],
                min_wall_clearance=-mesh["wall_violation"], min_tip_clearance=tip_clearance,
                min_loop_width=min(w["width"] for w in widths.values()),
                contacts=contacts, topology=topology, passed=passed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("base", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--steps", type=int, choices=(60, 120), default=60)
    parser.add_argument("--finish", action="store_true", help="add five plain gradient steps")
    args = parser.parse_args()
    audit = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                               "fluid-statics-prism-reference" / "run_reference.py"))
    args.out.mkdir(parents=True)
    cli = args.cli.resolve(strict=True)
    base = args.base.read_text()
    commands = COMMANDS.format(steps=args.steps, finish="g 5\n" if args.finish else "").encode("ascii")
    results = {divisions: check(cli, base, args.out / f"n{divisions}", divisions, audit, commands)
               for divisions in (8, 16)}
    record = dict(cli_sha256=sha256(cli.read_bytes()).hexdigest(),
                  commands_sha256=sha256(commands).hexdigest(), steps=args.steps,
                  plain_steps=5 if args.finish else 0, radius=RADIUS,
                  reference_energy=EXACT_ENERGY, reference_pressure=EXACT_PRESSURE,
                  results=results)
    (args.out / "results.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(record, indent=2))
    return int(not all(row["passed"] for row in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
