"""Replay the hand sphere and cap controls and measure the cap contact polygon."""

import argparse
from collections import Counter
from hashlib import sha256
import json
from math import cos, dist, hypot, pi, radians, sin, sqrt
from pathlib import Path
import re
import subprocess


ROTATION = ((1, 8, 4), (8, 1, -4), (-4, 4, -7))
OFFSET = (4, -3, 2)


def rotated_mound(original, destination):
    """Transform the model and close the omitted wall in the world z gauge."""
    text = original.read_text()
    axes = list(zip(*ROTATION))
    local = []
    for axis in axes:
        terms = [f"({a})*({x}-({d}))" for a, x, d in zip(axis, "xyz", OFFSET)]
        local.append("((" + "+".join(terms) + ")/9)")
    u, v, w = local
    normal_z = axes[2][2]
    # On the wall z = z0 + (u_z * u + v_z * v)/9. The negative wall
    # normal makes its omitted z-prism flux -normal_z*z/9 per unit area.
    primitive = (f"(-({normal_z})/9*(({OFFSET[2]}+({axes[1][2]})/9*{v})*{u}"
                 f"+({axes[0][2]})/18*{u}^2))")
    lines = [f"formula: {w} = 0", "energy:"]
    lines.extend(f"e{i}: -WALLT*{v}*({a})/9" for i, a in enumerate(axes[0], 1))
    lines.append("content:")
    lines.extend(f"c{i}: {primitive}*({a})/9" for i, a in enumerate(axes[1], 1))
    lines.extend(["quantity free_flux info_only method facet_vector_integral",
                  "vector_integrand:", "q1: 0", "q2: 0", "q3: z"])
    start, end = text.index("formula:"), text.index("vertices")
    text = text[:start] + "\n".join(lines) + "\n\n" + text[end:]
    start, end = text.index("vertices"), text.index("edges")
    points = []
    for line in text[start:end].splitlines():
        match = re.match(r"(\d+)\s+([-.\d]+)\s+([-.\d]+)\s+([-.\d]+)(.*)", line)
        if match:
            pos = list(map(float, match.groups()[1:4]))
            world = [d + sum(a * x for a, x in zip(row, pos)) / 9
                     for row, d in zip(ROTATION, OFFSET)]
            line = f"{match[1]} " + " ".join(f"{x:.17g}" for x in world) + match[5]
        points.append(line)
    text = text[:start] + "\n".join(points) + "\n" + text[end:]
    start, end = text.index("faces"), text.index("bodies")
    faces = re.sub(r"^([1-5]\s+[-\d ]+)$", r"\1 free_flux", text[start:end], flags=re.M)
    destination.write_text(text[:start] + faces + text[end:], encoding="ascii", newline="\n")


def footprint(edges):
    starts = Counter(a for a, _ in edges)
    ends = Counter(b for _, b in edges)
    if not starts or starts != ends or max(starts.values()) != 1:
        raise ValueError("Expected a consistently directed contact loop")
    following = dict(edges)
    seen = set()
    point = edges[0][0]
    while point not in seen:
        seen.add(point)
        point = following[point]
    if len(seen) != len(edges):
        raise ValueError("Expected a single contact loop")
    twice_area = sum(ax * by - bx * ay for (ax, ay), (bx, by) in edges)
    if twice_area <= 0:
        raise ValueError("Expected positive contact polygon area")
    center = tuple(sum((a[i] + b[i]) * (a[0] * b[1] - b[0] * a[1]) for a, b in edges)
                   / (3 * twice_area) for i in range(2))
    perimeter, weighted_radius, minimum, maximum = 0, 0, float("inf"), 0
    for a, b in edges:
        dx, dy = b[0] - a[0], b[1] - a[1]
        length = hypot(dx, dy)
        if length == 0:
            raise ValueError("Zero-length contact edge")
        x, y = a[0] - center[0], a[1] - center[1]
        position = min(1, max(0, -(x * dx + y * dy) / length**2))
        minimum = min(minimum, hypot(x + position * dx, y + position * dy))
        maximum = max(maximum, hypot(x, y), dist(b, center))
        for u, weight in ((-sqrt(3 / 5), 5 / 18), (0, 4 / 9), (sqrt(3 / 5), 5 / 18)):
            t = (1 + u) / 2
            weighted_radius += length * weight * hypot(x + t * dx, y + t * dy)
        perimeter += length
    return dict(area=twice_area / 2, center=center, length=perimeter, count=len(edges),
                mean_radius=weighted_radius / perimeter, min_radius=minimum, max_radius=maximum)


def measure(stage, cap, rotated=False):
    commands = [
        f'printf "DROP {stage} %.17g %.17g %.17g %.17g %d\\n", total_energy,'
        'body[1].pressure,body[1].volume,sum(facet where not fixed,area),'
        'sum(facet,not fixed)'
    ]
    if cap:
        commands.extend([
            "foreach edge ee where on_constraint 1 do",
            f'  printf "RIM {stage} %.17g %.17g %.17g %.17g %.17g %.17g\\n",',
            "    ee.vertex[1].x,ee.vertex[1].y,ee.vertex[1].z,",
            "    ee.vertex[2].x,ee.vertex[2].y,ee.vertex[2].z;",
        ])
    if rotated:
        commands.append(f'printf "ZFLUX {stage} %.17g\\n",free_flux.value')
    return commands


def local_point(xyz, rotated):
    if not rotated:
        return tuple(xyz[:2])
    shift = [x - d for x, d in zip(xyz, OFFSET)]
    return tuple(sum(a * x for a, x in zip(axis, shift)) / 9 for axis in list(zip(*ROTATION))[:2])


def run(case, cli, model, out, theta):
    cap = theta is not None
    rotated = case.endswith("-rotated")
    commands = [f"angle := {theta}"] if cap else [
        # Unit-volume cuboid centered at (0.7, -0.5, 0.4) in the shared host frame.
        "set vertex x 2*x-0.3", "set vertex y 0.625*y-0.8125", "set vertex z 0.8*z",
    ]
    commands.extend(["recalc", *measure("frozen", cap, rotated)])
    if case.endswith("-wetting"):
        commands.extend([
            "set vertex x x+0.4 where not fixed", "set vertex y y-0.3 where not fixed",
            "recalc", *measure("translated", cap),
            "set vertex y 1.25*y where not fixed", "set vertex z z/1.25 where not fixed",
            "recalc", *measure("stretched", cap),
        ])
    elif cap:
        commands.extend(["gogo", *measure("coarse", cap, rotated), "r", "g 10", "hessian",
                         "hessian", *measure("refined", cap, rotated)])
    else:
        # Preserve the translation modes of the free drop during relaxation.
        for _ in range(3):
            commands.extend(["r", "g 20", "u", "V", "g 30"])
        commands.extend([*measure("coarse", cap), "r", "g 20", "u", "V", "g 40",
                         *measure("refined", cap)])
    commands.extend(["q", "q"])
    commands = "\n".join(commands) + "\n"
    (out / f"{case}.cmd").write_text(commands, encoding="ascii", newline="\n")
    process = subprocess.run([str(cli), "-p1", "-x", str(model)], cwd=out,
                             input=commands, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, timeout=120)
    (out / f"{case}.txt").write_text(process.stdout, encoding="utf-8")
    process.check_returncode()
    if re.search(r"(?:WARNING|ERROR) \d+", process.stdout, re.I):
        raise ValueError(f"Engine error or warning in {case}.txt")
    if cap:
        c = cos(radians(theta))
        factor = (1 - c)**2 * (2 + c)
    else:
        factor = 4
    radius = (3 / (pi * factor)) ** (1 / 3)
    energy, pressure = pi * radius**2 * factor, 2 / radius
    expected = dict(energy=energy, pressure=pressure, volume=1)
    if cap:
        expected["contact_radius"] = radius * sin(radians(theta))
    results = {}
    for match in re.finditer(r"DROP (\w+) ([\d.+eE -]+)", process.stdout):
        stage, values = match.groups()
        measured_energy, measured_pressure, volume, area, facets = map(float, values.split())
        row = dict(energy=measured_energy, pressure=measured_pressure, volume=volume,
                   free_area=area, facets=int(facets), volume_residual=volume - 1)
        failures = []
        if abs(row["volume_residual"]) > 1e-8:
            failures.append("volume")
        if cap:
            contact = []
            for rim in re.finditer(rf"RIM {stage} ([\d.+eE -]+)", process.stdout):
                xyz = list(map(float, rim[1].split()))
                contact.append((local_point(xyz[:3], rotated), local_point(xyz[3:], rotated)))
            loop = footprint(contact)
            row["footprint"] = loop
            row["wetting_residual"] = measured_energy - area + c * loop["area"]
            row["relative_contact_radius_error"] = loop["mean_radius"] / expected["contact_radius"] - 1
            if abs(row["wetting_residual"]) > 1e-10:
                failures.append("wetting integral")
            if rotated:
                flux = re.search(rf"ZFLUX {stage} ([-+.eE\d]+)", process.stdout)
                if not flux:
                    raise ValueError(f"Missing free-surface flux at {stage}")
                u, v = loop["center"]
                center_z = OFFSET[2] + (ROTATION[2][0] * u + ROTATION[2][1] * v) / 9
                wall_flux = -ROTATION[2][2] / 9 * center_z * loop["area"]
                row["wall_flux"] = wall_flux
                row["volume_closure"] = volume - float(flux[1]) - wall_flux
                if abs(row["volume_closure"]) > 1e-10:
                    failures.append("closed-face volume")
        if stage in {"coarse", "refined"}:
            row["relative_energy_error"] = measured_energy / energy - 1
            row["relative_pressure_error"] = measured_pressure / pressure - 1
        if stage == "refined":
            if abs(row["relative_energy_error"]) > 0.001:
                failures.append("energy")
            if abs(row["relative_pressure_error"]) > 0.002:
                failures.append("pressure")
            if cap and abs(row["relative_contact_radius_error"]) > 0.01:
                failures.append("contact radius")
        row["failures"] = failures
        results[stage] = row
    stages = {"frozen", "translated", "stretched"} if case.endswith("-wetting") else {
        "frozen", "coarse", "refined"
    }
    if set(results) != stages:
        raise ValueError(f"Missing stage in {case}.txt")
    if case.endswith("-wetting"):
        expected_footprints = {
            "frozen": (1, (0.5, 0.5)), "translated": (1, (0.9, 0.2)),
            "stretched": (1.25, (0.9, 0.25)),
        }
        for stage, (area, center) in expected_footprints.items():
            rim = results[stage]["footprint"]
            if abs(rim["area"] - area) > 1e-10 or dist(rim["center"], center) > 1e-10:
                results[stage]["failures"].append("prescribed footprint")
        if abs(results["translated"]["energy"] - results["frozen"]["energy"]) > 1e-10:
            results["translated"]["failures"].append("translation energy")
    return dict(expected=expected, stages=results)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    cli, out = args.cli.resolve(strict=True), args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    cube, mound = [Path(name).resolve(strict=True) for name in ("fe/cube.fe", "fe/mound.fe")]
    rotated = out / "mound-rotated.fe"
    rotated_mound(mound, rotated)
    results = {}
    for name, model, theta in [("sphere", cube, None)] + [
        (f"cap-{theta}{suffix}", model, theta)
        for theta in (60, 90, 120) for suffix, model in (
            ("", mound), ("-wetting", mound), ("-rotated", rotated))
    ]:
        try:
            results[name] = run(name, cli, model, out, theta)
        except (subprocess.SubprocessError, ValueError) as error:
            results[name] = {"error": str(error)}
    for theta in (60, 90, 120):
        flat = results[f"cap-{theta}"]
        tilted = results[f"cap-{theta}-rotated"]
        if "error" in flat or "error" in tilted:
            continue
        for stage, row in tilted["stages"].items():
            original = flat["stages"][stage]
            delta = {key: row[key] - original[key] for key in ("energy", "pressure", "volume")}
            delta["mean_radius"] = row["footprint"]["mean_radius"] - original["footprint"]["mean_radius"]
            row["rotated_minus_flat"] = delta
            if (abs(delta["energy"]) > 2e-6 or abs(delta["pressure"]) > 1e-5
                    or abs(delta["mean_radius"]) > 1e-5 or abs(delta["volume"]) > 1e-8):
                row["failures"].append("rigid placement")
    hashes = {path.name: sha256(path.read_bytes()).hexdigest() for path in (cli, cube, mound, rotated)}
    (out / "results.json").write_text(
        json.dumps(dict(hashes=hashes, results=results), indent=2) + "\n", encoding="utf-8")
    for name, data in results.items():
        print(name, data.get("error") or {stage: row["failures"]
                                          for stage, row in data["stages"].items()})
    return int(any("error" in data or any(s["failures"] for s in data["stages"].values())
                   for data in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
