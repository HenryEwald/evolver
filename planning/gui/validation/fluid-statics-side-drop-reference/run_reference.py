"""Build asymmetric hand seeds and replay flat and circular inner-wall drops."""

import argparse
from collections import Counter
from hashlib import sha256
import json
from math import atan2, cos, hypot, isfinite, pi, radians, sin, sqrt
from pathlib import Path
import re
import subprocess


RADIUS = 2
TARGET = 1
TRIANGLE = [(-0.75, -0.48), (0.66, -0.42), (-0.19, 0.79)]
STAGES = ("frozen", "prepared", "coarse", "refined", "fine", "finest")
VOLUME_LIMIT = 1e-8
INTEGRAL_LIMIT = 1e-9
REPLAY_LIMIT = 1e-12
PAIR_ENERGY_LIMIT = 0.001
PAIR_PRESSURE_LIMIT = 0.002


def seed(wall, pose, theta):
    """Build an oriented prism without its wall face."""
    vertices = []
    for depth in (0, 0.92):
        for s, t in TRIANGLE:
            s += depth * 0.16
            t -= depth * 0.11
            if pose == 90:
                s, t = -t, s
            if wall == "flat":
                vertices.append((s, RADIUS - depth, t))
            else:
                vertices.append(((RADIUS - depth) * sin(s / RADIUS),
                                 (RADIUS - depth) * cos(s / RADIUS), t))
    faces = [(3, 4, 5)]
    for a in range(3):
        b = (a + 1) % 3
        faces.extend([(a, b, b + 3), (a, b + 3, a + 3)])
    edges = {}
    face_edges = []
    for a, b, c in faces:
        row = []
        for u, v in ((a, b), (b, c), (c, a)):
            if (v, u) in edges:
                row.append(-edges[v, u])
            else:
                row.append(edges.setdefault((u, v), len(edges) + 1))
        face_edges.append(row)
    lines = [
        "// Hand reference at zero load, with angle measured through the liquid.",
        f"PARAMETER theta = {theta}", "GRAVITY_CONSTANT 0",
        "#define WALL_COS cos(theta*pi/180)",
    ]
    if wall == "flat":
        lines.extend(["constraint 1", "formula: y = 2", "energy:",
                      "e1: WALL_COS*z", "e2: 0", "e3: 0"])
    else:
        # On the rim chord, dphi = (x dy - y dx)/(x^2+y^2).
        # Close the strip between that chord and its radial lift for z flux.
        lines.extend([
            "GAP_CONSTANT 1", "constraint 1 convex", "formula: x^2+y^2 = 4",
            "energy:", "e1: WALL_COS*2*z*y/(x^2+y^2)",
            "e2: -WALL_COS*2*z*x/(x^2+y^2)", "e3: 0",
            "content:", "c1: -0.5*z*y*(4/(x^2+y^2)-1)",
            "c2: 0.5*z*x*(4/(x^2+y^2)-1)", "c3: 0",
        ])
    lines.extend([
        "quantity free_flux info_only method facet_vector_integral",
        "vector_integrand:", "q1: 0", "q2: 0", "q3: z", "", "vertices",
    ])
    for i, vertex in enumerate(vertices):
        xyz = " ".join(f"{x:.17g}" for x in vertex)
        lines.append(f"{i + 1} {xyz}" + (" constraint 1" if i < 3 else ""))
    lines.append("edges")
    for (u, v), index in edges.items():
        lines.append(f"{index} {u + 1} {v + 1}" + (" constraint 1" if max(u, v) < 3 else ""))
    lines.append("faces")
    for i, row in enumerate(face_edges, 1):
        lines.append(f"{i} " + " ".join(map(str, row)) + " free_flux")
    lines.extend(["bodies", "1 " + " ".join(map(str, range(1, len(faces) + 1))), "read"])
    return "\n".join(lines) + "\n"


def measure(stage, wall, flux="free_flux.value"):
    clearance = (
        "min(vertex,minimum(3-abs(x),minimum(y+2,2-abs(z))))"
        if wall == "flat" else "min(vertex,2-abs(z))"
    )
    return [
        f'printf "DROP {stage} %.17g %.17g %.17g %.17g %.17g %d %.17g %.17g %.17g %.17g\\n",',
        f"total_energy,body[1].pressure,body[1].volume,total_area,{flux},facet_count,",
        f"{clearance},min(edge,length),min(facet,area),",
        "max(vertex where not on_constraint 1,y-2);" if wall == "flat"
        else "max(vertex where not on_constraint 1,sqrt(x^2+y^2)-2);",
        "foreach edge ee where on_constraint 1 do",
        f'printf "RIM {stage} %.17g %.17g %.17g %.17g %.17g %.17g\\n",',
        "ee.vertex[1].x,ee.vertex[1].y,ee.vertex[1].z,ee.vertex[2].x,ee.vertex[2].y,ee.vertex[2].z;",
    ]


def footprint(edges, wall):
    starts = Counter(a for a, _ in edges)
    ends = Counter(b for _, b in edges)
    if not starts or starts != ends or max(starts.values()) != 1:
        raise ValueError("Invalid directed rim")
    following = dict(edges)
    point = next(iter(following))
    seen = set()
    while point not in seen:
        seen.add(point)
        point = following[point]
    if len(seen) != len(edges):
        raise ValueError("Expected one rim loop")

    def chart(p):
        x, y, z = p
        return (x, z) if wall == "flat" else (RADIUS * atan2(x, y), z)

    chart_edges = [(chart(a), chart(b)) for a, b in edges]
    crosses = [a[0] * b[1] - a[1] * b[0] for a, b in chart_edges]
    chart_area = sum(crosses) / 2
    if chart_area <= 0:
        raise ValueError("Invalid rim winding")
    extents = [max(p[k] for p, _ in chart_edges) - min(p[k] for p, _ in chart_edges)
               for k in range(2)]
    center = [sum((a[k] + b[k]) * cross for (a, b), cross in zip(chart_edges, crosses))
              / (6 * chart_area) for k in range(2)]
    perimeter = weighted_radius = max_radius = 0
    min_radius = float("inf")
    for a, b in chart_edges:
        u, v = a[0] - center[0], a[1] - center[1]
        ds, dt = b[0] - a[0], b[1] - a[1]
        length = hypot(ds, dt)
        if length == 0:
            raise ValueError("Zero-length rim edge")
        nearest = min(1, max(0, -(u * ds + v * dt) / length**2))
        min_radius = min(min_radius, hypot(u + nearest * ds, v + nearest * dt))
        max_radius = max(max_radius, hypot(u, v))
        for node, weight in ((-sqrt(3 / 5), 5 / 18), (0, 4 / 9), (sqrt(3 / 5), 5 / 18)):
            t = (node + 1) / 2
            weighted_radius += length * weight * hypot(u + t * ds, v + t * dt)
        perimeter += length
    geometry = dict(extents=extents, center=center, mean_radius=weighted_radius / perimeter,
                    min_radius=min_radius, max_radius=max_radius)
    if wall == "flat":
        return chart_area, 0, geometry

    wall_area = strip_flux = 0
    # Integrate the radial lift of each measured chord in an independent
    # composite Simpson rule. The cylindrical surface itself has no z flux.
    for a, b in edges:
        dx, dy, dz = (v - u for u, v in zip(a, b))
        for i in range(129):
            t = i / 128
            x, y, z = a[0] + t * dx, a[1] + t * dy, a[2] + t * dz
            rho2 = x * x + y * y
            phi_prime = (x * dy - y * dx) / rho2
            weight = (1 if i in (0, 128) else 4 if i % 2 else 2) / 384
            wall_area += weight * z * RADIUS * phi_prime
            strip_flux += weight * z * (RADIUS**2 - rho2) * phi_prime / 2
    return wall_area, strip_flux, geometry


def parse(stdout, wall, theta, stages=STAGES, reverse_rim=False):
    rows = {}
    for stage, values in re.findall(r"DROP (\w+) ([-+.eE\d ]+)", stdout):
        energy, pressure, volume, area, flux, count, clearance, edge, facet, intrusion = (
            map(float, values.split())
        )
        rim = []
        for coordinates in re.findall(rf"RIM {stage} ([-+.eE\d ]+)", stdout):
            p = tuple(map(float, coordinates.split()))
            rim.append((p[3:], p[:3]) if reverse_rim else (p[:3], p[3:]))
        wall_area, strip_flux, geometry = footprint(rim, wall)
        failures = []
        residual = volume - flux - strip_flux
        if abs(residual) > INTEGRAL_LIMIT:
            failures.append("volume closure")
        if stage != "frozen" and abs(volume - TARGET) > VOLUME_LIMIT:
            failures.append("target volume")
        if min(clearance, edge, facet) <= 0 or intrusion > VOLUME_LIMIT:
            failures.append("clearance or degenerate mesh")
        gap = energy - area + cos(radians(theta)) * wall_area
        if wall == "flat" and abs(gap) > INTEGRAL_LIMIT:
            failures.append("wall energy")
        row = dict(energy=energy, pressure=pressure, volume=volume, area=area,
                   flux=flux, strip_flux=strip_flux, volume_closure=residual,
                   wall_area=wall_area, gap=gap, facets=int(count), rim_edges=len(rim),
                   rim=geometry, clearance=clearance, min_edge=edge, min_area=facet,
                   max_free_wall_intrusion=intrusion, failures=failures)
        if wall == "flat" and stage in STAGES[2:]:
            c = cos(radians(theta))
            factor = (1 - c)**2 * (2 + c)
            radius = (3 / (pi * factor)) ** (1 / 3)
            row["relative_energy_error"] = energy / (pi * radius**2 * factor) - 1
            row["relative_pressure_error"] = pressure / (2 / radius) - 1
            row["relative_contact_radius_error"] = geometry["mean_radius"] / (radius * sin(radians(theta))) - 1
            if stage == "finest":
                if abs(row["relative_energy_error"]) > 0.001:
                    failures.append("analytic energy")
                if abs(row["relative_pressure_error"]) > 0.002:
                    failures.append("analytic pressure")
                if abs(row["relative_contact_radius_error"]) > 0.01:
                    failures.append("analytic footprint radius")
        if not all(isfinite(value) for value in (energy, pressure, volume, area, flux, gap)):
            failures.append("nonfinite observable")
        rows[stage] = row
    if tuple(rows) != stages:
        raise ValueError("Missing or out-of-order stages")
    return rows


def run(cli, out, wall, pose, theta):
    name = f"{wall}-{theta}-pose{pose}"
    model = out / f"{name}.fe"
    model.write_text(seed(wall, pose, theta), encoding="ascii", newline="\n")
    commands = ["integral_order_1d := 16", "recalc", *measure("frozen", wall),
                "set body target 1"]
    # Refine the sharp triangular seed before relaxing at the target.
    commands.extend(["r", "g 20", *measure("prepared", wall)])
    for stage, steps in zip(STAGES[2:], (100, 150, 200, 300)):
        commands.extend(["r", "g 20", "V", "u", f"g {steps}", *measure(stage, wall)])
    commands.extend(["q", "q"])
    script = "\n".join(commands) + "\n"
    (out / f"{name}.cmd").write_text(script, encoding="ascii", newline="\n")
    runs = []
    for suffix in ("", "-replay"):
        proc = subprocess.run([str(cli), "-p1", "-x", str(model)], cwd=out, input=script,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, timeout=180)
        (out / f"{name}{suffix}.txt").write_text(proc.stdout, encoding="utf-8")
        proc.check_returncode()
        if re.search(r"(?:WARNING|ERROR) \d+", proc.stdout, re.I):
            raise ValueError(f"Engine diagnostic in {name}{suffix}.txt")
        runs.append(parse(proc.stdout, wall, theta))
    for stage, row in runs[0].items():
        row["relative_replay_energy_difference"] = runs[1][stage]["energy"] / row["energy"] - 1
        if abs(row["relative_replay_energy_difference"]) > REPLAY_LIMIT:
            row["failures"].append("CLI replay")
    return {"input_sha256": sha256(model.read_bytes()).hexdigest(), "stages": runs[0]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    cli, out = args.cli.resolve(strict=True), args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    results = {}
    pairs = {}
    for wall, theta in [("flat", 60), ("flat", 90), ("flat", 120), ("circle", 60)]:
        names = [f"{wall}-{theta}-pose{pose}" for pose in (0, 90)]
        for pose, name in zip((0, 90), names):
            try:
                results[name] = run(cli, out, wall, pose, theta)
            except (subprocess.SubprocessError, ValueError) as error:
                results[name] = {"error": str(error)}
            case = results[name]
            print(name, case.get("error") or {s: r["failures"] for s, r in case["stages"].items()},
                  flush=True)
        if all("stages" in results[name] for name in names):
            a, b = (results[name]["stages"]["finest"] for name in names)
            energy_delta = b["energy"] / a["energy"] - 1
            pressure_delta = b["pressure"] / a["pressure"] - 1
            passed = abs(energy_delta) <= PAIR_ENERGY_LIMIT and abs(pressure_delta) <= PAIR_PRESSURE_LIMIT
            pairs[f"{wall}-{theta}"] = dict(energy_delta=energy_delta, pressure_delta=pressure_delta,
                                           passed=passed)
    (out / "results.json").write_text(
        json.dumps(dict(cli_sha256=sha256(cli.read_bytes()).hexdigest(), results=results, pairs=pairs),
                   indent=2) + "\n", encoding="utf-8")
    return int(any("error" in case or any(r["failures"] for r in case["stages"].values())
                   for case in results.values()) or not all(p["passed"] for p in pairs.values()))


if __name__ == "__main__":
    raise SystemExit(main())
