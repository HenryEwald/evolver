"""Write independent Evolver seeds and an analytic unit-volume cap worksheet."""

import argparse
from collections import defaultdict
import csv
from math import cos, isclose, pi, radians, sin
from pathlib import Path


HOST_VOLUME = 6 * 4 * 4
WALLS = ("x+3", "3-x", "y+2", "2-y", "z+2", "2-z")
HEIGHT = 1.0
INNER, OUTER = 1.1, 1.6
SIDES = 32
TARGET = SIDES / 2 * (OUTER**2 - INNER**2) * sin(2 * pi / SIDES) * HEIGHT
SEED_VOLUME = 0.75 * TARGET
VANE_TIP = 1.0

# Stations run from -y to -x through +x and +y. The remaining quadrant is dry.
STATIONS = (-8, 0, 8, 16)
QUADRANT = (("xpos", "yneg"), ("xpos", "ypos"), ("xneg", "ypos"))
WINDOWS = {0: ("yzero", "xwindow"), 8: ("xzero", "ywindow")}
COORDS = ("x", "y", "z")


def wedge_point(station, radius, z):
    axis = {0: (1, 0), 8: (0, 1), 16: (-1, 0), -8: (0, -1)}
    angle = 2 * pi * station / SIDES
    x, y = axis.get(station, (cos(angle), sin(angle)))
    return radius * x, radius * y, z


def write_seed(out, capped):
    vertices, triangles = {}, []
    tag = {}
    # Connected rim vertices are shared by adjacent quadrants. The +y rim in
    # the capped case has two separate copies at the same initial coordinates.
    open_windows = {0} if capped else {0, 8}
    for sector, (begin, end) in enumerate(zip(STATIONS, STATIONS[1:])):
        def rim(station):
            key = None if station in open_windows else sector
            ids = []
            for corner, (radius, z) in enumerate(((INNER, -HEIGHT / 2),
                                                   (OUTER, -HEIGHT / 2),
                                                   (OUTER, HEIGHT / 2),
                                                   (INNER, HEIGHT / 2))):
                name = (key, station, corner)
                if name not in vertices:
                    pos = wedge_point(station, radius, z)
                    vertices[name] = (len(vertices) + 1, pos)
                    tag[vertices[name][0]] = (WINDOWS[station] if key is None
                                               else QUADRANT[sector])
                ids.append(vertices[name][0])
            return ids

        def quad(indices, constraints, label=""):
            a, b, c, d = indices
            triangles.extend([((a, b, c), constraints, label),
                              ((a, c, d), constraints, label)])

        if begin not in open_windows:
            quad(rim(begin), QUADRANT[sector], "start cap")
        for station in range(begin, end):
            lo, hi = rim(station), rim(station + 1)
            for j in range(4):
                k = (j + 1) % 4
                quad((lo[j], hi[j], hi[k], lo[k]), QUADRANT[sector])
        if end not in open_windows:
            quad(rim(end)[::-1], QUADRANT[sector], "end cap")

    edges = {}
    incidences = defaultdict(list)
    rows = []
    signed_volume = 0.0
    positions = dict(vertices.values())
    for facet, (indices, constraints, label) in enumerate(triangles, 1):
        oriented = []
        for u, v in zip(indices, indices[1:] + indices[:1]):
            key = min(u, v), max(u, v)
            if key not in edges:
                shared = tuple(t for t in tag[u] if t in tag[v])
                edges[key] = len(edges) + 1, shared or constraints
            sign = 1 if key == (u, v) else -1
            incidences[key].append((facet, sign))
            oriented.append(str(sign * edges[key][0]))
        a, b, c = (positions[i] for i in indices)
        signed_volume += sum(a[i] * (b[(i + 1) % 3] * c[(i + 2) % 3]
                                     - b[(i + 2) % 3] * c[(i + 1) % 3])
                             for i in range(3)) / 6
        rows.append(f"{facet} {' '.join(oriented)} constraints {' '.join(constraints)} // {label}")

    graph = defaultdict(set)
    for pair in incidences.values():
        assert len(pair) == 2 and pair[0][1] == -pair[1][1]
        left, right = pair[0][0], pair[1][0]
        graph[left].add(right)
        graph[right].add(left)
    remaining = set(graph)
    components = 0
    while remaining:
        components += 1
        pending = [remaining.pop()]
        while pending:
            unseen = graph[pending.pop()] & remaining
            remaining -= unseen
            pending.extend(unseen)
    euler = len(vertices) - len(edges) + len(triangles)
    assert components == 1 + capped and euler == 2 * components
    assert isclose(signed_volume, SEED_VOLUME, abs_tol=1e-12, rel_tol=0)

    head = ["// Independent rectangular vane seed. Unit tension, zero gravity.",
            "// Four half-sheets cover radius 0 to 1 through the full host height.",
            "// Kept sectors 1101, crossings " + ("1000" if capped else "1100"),
            f"parameter full_target = {TARGET:.17g}"]
    for number, wall in enumerate(WALLS, 1):
        head.extend([f"constraint {number} global nonnegative", f"formula: {wall} = 0"])
    for name, formula in (("xpos", "x"), ("xneg", "-x"), ("ypos", "y"), ("yneg", "-y"),
                          ("xwindow", f"x-{VANE_TIP}"), ("ywindow", f"y-{VANE_TIP}")):
        head.extend([f"constraint {name} nonnegative", f"formula: {formula} = 0"])
    for axis in COORDS[:2]:
        head.extend([f"constraint {axis}zero", f"formula: {axis} = 0"])
    for axis in COORDS:
        head.extend([f"quantity m_{axis} info_only method facet_vector_integral global",
                     "vector_integrand:"])
        for j, other in enumerate(COORDS, 1):
            head.append(f"q{j}: {axis}^2/2" if axis == other else f"q{j}: 0")
    for number, pos in positions.items():
        if number == 1:
            head.extend(["", "vertices"])
        xyz = " ".join(f"{coordinate:.17g}" for coordinate in pos)
        head.append(f"{number} {xyz} constraints {' '.join(tag[number])}")
    head.extend(["", "edges"])
    for (u, v), (number, constraints) in edges.items():
        head.append(f"{number} {u} {v} constraints {' '.join(constraints)}")
    head.extend(["", "faces", *rows, "", "bodies",
                 "1 " + " ".join(str(i) for i in range(1, len(rows) + 1))
                 + f" volume {SEED_VOLUME:.17g}"])
    out.write_text("\n".join(head) + "\n", encoding="ascii", newline="\n")
    print(f"{out.name}: V/E/F {len(vertices)}/{len(edges)}/{len(triangles)}, "
          f"components {components}, Euler {euler}, "
          f"signed volume {signed_volume:.17g}, openings {list(sorted(open_windows))}")


def write_caps(out):
    with out.open("w", encoding="ascii", newline="") as file:
        writer = csv.writer(file, lineterminator="\n")
        writer.writerow(("case", "theta_deg", "volume", "tension", "radius",
                         "wetted_radius", "energy", "liquid_minus_gas_pressure",
                         "frozen_mound_energy"))
        for theta in (60, 90, 120):
            c = cos(radians(theta))
            k = (1 - c)**2 * (2 + c)
            r = (3 / (pi * k))**(1 / 3)
            writer.writerow(("cap", theta, 1, 1, r, r * sin(radians(theta)),
                             pi * r**2 * k, 2 / r, 5 - c))
        r = (3 / (4 * pi))**(1 / 3)
        writer.writerow(("sphere", "", 1, 1, r, "", 4 * pi * r**2, 2 / r, ""))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    out = parser.parse_args().out
    out.mkdir(parents=True, exist_ok=True)
    print(f"host volume {HOST_VOLUME}, full gas target {TARGET:.17g}, "
          f"liquid fill {1 - TARGET / HOST_VOLUME:.17g}")
    write_seed(out / "prism-w2.fe", capped=False)
    write_seed(out / "prism-capped.fe", capped=True)
    write_caps(out / "analytic-cap.csv")


if __name__ == "__main__":
    main()
