"""Audit frozen gravity fields on the generated radius-2 circular-wall drop."""

import argparse
from hashlib import sha256
import json
from math import fsum, hypot, sqrt
from pathlib import Path
import re
import runpy
import subprocess


BOND = .05
LIMIT = 1e-9
REPLAY_LIMIT = 1e-12
LEVEL_SET_LIMIT = 1e-8
SHIFT = .25
STRETCH = 9 / 8
DIRECTIONS = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1), "mixed": (2/3, -1/3, 2/3)}
STAGES = {
    "frozen": (),
    "up": ("set vertex z z+0.25",),
    "down": ("set vertex z z-0.5",),
    "turned": ("set vertex z z+0.25", "foreach vertex vv do { audit_x := vv.x; "
               "vv.x := audit_x*sqrt(3)/2-vv.y/2; vv.y := audit_x/2+vv.y*sqrt(3)/2; };"),
    "stretched": ("set vertex z z*9/8",),
    "refined": ("set vertex z z*8/9", "r"),
}


def axial_gauge(source):
    # The circular wall has no z flux. Integrate the missing radial strip
    # analytically in rho, then use the rim's wall-oriented angular differential.
    rho2 = "(x^2+y^2)"
    linear = f"(gx*x+gy*y)*z*(8-{rho2}^1.5)/(3*sqrt({rho2}))"
    axial = f"gz*z^2*(4-{rho2})/4"
    strip = f"-bond_Water*(({linear})+({axial}))/{rho2}"
    by_method = {
        "gravity_Water_instance": ("0", "0", "-bond_Water*z*(gx*x+gy*y+gz*z/2)"),
        "gravity_wall_Water_Tube_0_instance": (f"y*({strip})", f"-x*({strip})", "0"),
    }
    for method, values in by_method.items():
        pattern = rf"(^method_instance {method} .*\nvector_integrand:\n)q1: .*\nq2: .*\nq3: .*\n"
        source, count = re.subn(pattern, lambda m: m[1] + "".join(
            f"q{i}: {value}\n" for i, value in enumerate(values, 1)), source, flags=re.MULTILINE)
        if count != 1:
            raise ValueError(f"Expected one vector field for {method}")
    return source


def commands():
    lines = ["integral_order_1d := 16"]
    for stage, operations in STAGES.items():
        lines.extend((*operations, "bond_Water := 0", "recalc",
                      f'printf "SHAPE {stage} %.17g %.17g %d %d %.17g %.17g %.17g\\n",',
                      'total_energy,body[1].volume,facet_count,sum(edge,on_constraint 1),',
                      'min(vertex,2-abs(z)),max(vertex where on_constraint 1,abs(x^2+y^2-4)),',
                      'max(vertex where not on_constraint 1,x^2+y^2-4);'))
        for scope, label, obj, count in (("facet", "TRI", "ff", 3),
                                        ("edge", "RIM", "ee", 2)):
            where = " where on_constraint 1" if scope == "edge" else ""
            components = [",".join(f"{obj}.vertex[{index}].{axis}" for axis in "xyz")
                          for index in range(1, count + 1)]
            form = " ".join(["%.17g"] * (3 * count))
            lines.extend((f"foreach {scope} {obj}{where} do {{", f'printf "{label} {stage} {form}\\n",',
                          ",\n".join(components) + ";", "}"))
        for direction, values in DIRECTIONS.items():
            lines.extend(f"g{axis} := {value:.17g}" for axis, value in zip("xyz", values, strict=True))
            lines.extend((f"bond_Water := {BOND}", "recalc",
                          f'printf "LOAD {stage} {direction} %.17g %.17g %.17g\\n", '
                          'total_energy,gravity_Water.value,gravity_wall_Water_Tube_0.value;'))
        lines.append("bond_Water := 0")
    return ("\n".join((*lines, "q", "q")) + "\n").encode("ascii")


def face_flux(points):
    a, b, c = points
    projected_area = ((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2
    x, y, z = zip(*points)

    def integral(values):
        return projected_area * (sum(values) * sum(z) + sum(a * b for a, b in zip(values, z))) / 12

    return projected_area * sum(z) / 3, integral(x), integral(y), integral(z) / 2


def strip_flux(edges, radius):
    pieces = []
    # The two radial Gauss nodes integrate polynomials through cubic order.
    for a, b in edges:
        dx, dy, dz = (v - u for u, v in zip(a, b))
        for i in range(129):
            t = i / 128
            x, y, z = a[0] + t * dx, a[1] + t * dy, a[2] + t * dz
            rho = hypot(x, y)
            angular_rate = (x * dy - y * dx) / (rho * rho)
            weight = (1 if i in (0, 128) else 4 if i % 2 else 2) / 384
            half = (radius - rho) / 2
            for node in (-1 / sqrt(3), 1 / sqrt(3)):
                radial = rho + half * (1 + node)
                flux = weight * angular_rate * half * radial * z
                pieces.append((flux, flux * radial * x / rho, flux * radial * y / rho, flux * z / 2))
    return tuple(map(fsum, zip(*pieces)))


def parse(transcript, reference):
    stages = {}
    for stage, line in re.findall(r"SHAPE (\w+) ([-+.eE\d ]+)", transcript):
        energy, volume, facets, rim_edges, clearance, rim_error, intrusion = map(float, line.split())

        def points(label):
            for row in re.findall(rf"{label} {stage} ([-+.eE\d ]+)", transcript):
                values = tuple(map(float, row.split()))
                yield tuple(values[i:i+3] for i in range(0, len(values), 3))

        triangles = list(points("TRI"))
        # The generator's rim edge sign is opposite the free surface boundary.
        rim = [(b, a) for a, b in points("RIM")]
        if (len(triangles), len(rim)) != (facets, rim_edges):
            raise ValueError(f"Missing elements at {stage}")
        reference["footprint"](rim, "circle")
        free = tuple(map(fsum, zip(*(face_flux(triangle) for triangle in triangles))))
        strip = strip_flux(rim, reference["RADIUS"])
        closed = [u + v for u, v in zip(free, strip, strict=True)]
        loads = {}
        for direction, values in re.findall(rf"LOAD {stage} (\w+) ([-+.eE\d ]+)", transcript):
            total, free_gravity, wall_gravity = map(float, values.split())
            expected = -BOND * fsum(g * moment for g, moment in zip(DIRECTIONS[direction], closed[1:]))
            loads[direction] = dict(total=total, free=free_gravity, wall=wall_gravity, expected=expected,
                                    residual=free_gravity + wall_gravity - expected,
                                    energy_delta_residual=total - energy - expected)
        if tuple(loads) != tuple(DIRECTIONS):
            raise ValueError(f"Missing gravity fields at {stage}")
        stages[stage] = dict(energy=energy, volume=volume, facets=int(facets), rim_edges=int(rim_edges),
                             end_clearance=clearance, rim_residual=rim_error, free_intrusion=intrusion,
                             free=free, strip=strip, closed=closed, volume_residual=volume-closed[0], loads=loads)
    if tuple(stages) != tuple(STAGES):
        raise ValueError("Missing stages")
    return stages


def identities(stages):
    volume, mx, my, mz = stages["frozen"]["closed"]
    turned = (volume, sqrt(3)/2*mx - my/2, mx/2 + sqrt(3)/2*my, mz)
    transforms = {"up": (volume, mx, my, mz + SHIFT * volume),
                  "down": (volume, mx, my, mz - SHIFT * volume), "turned": turned,
                  "stretched": tuple(value * (STRETCH**2 if i == 3 else STRETCH)
                                     for i, value in enumerate(turned))}
    comparisons = {}
    for name, expected in transforms.items():
        observed = stages[name]
        comparisons[name] = dict(
            moments=[actual - expected_value for actual, expected_value in
                     zip(observed["closed"], expected, strict=True)],
            gravity={axis: row["free"] + row["wall"] + BOND * fsum(g * m for g, m in zip(
                DIRECTIONS[axis], expected[1:])) for axis, row in observed["loads"].items()},
        )
    return comparisons


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--axial-gauge", action="store_true")
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    source = args.source.read_bytes()
    args.out.mkdir(parents=True)
    model = axial_gauge(source.decode("utf-8")).encode("utf-8") if args.axial_gauge else source
    (args.out / "drop.fe").write_bytes(model)
    script = commands()
    (args.out / "run.cmd").write_bytes(script)
    reference = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                                  "fluid-statics-side-drop-reference/run_reference.py"))
    runs = []
    for name in ("first", "replay"):
        proc = subprocess.run([str(cli), "-p1", "-x", "drop.fe"], cwd=args.out, input=script,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
        transcript = proc.stdout.decode(errors="replace")
        (args.out / f"{name}.txt").write_text(transcript, encoding="utf-8")
        proc.check_returncode()
        if "Surface Evolver Version 2.70a" not in transcript or re.search(r"(?:ERROR|WARNING) \d+", transcript):
            raise ValueError(f"Unexpected CLI output in {name}.txt")
        runs.append(parse(transcript, reference))
    stages, replay = runs
    transform = identities(stages)
    residuals = [abs(row["volume_residual"]) for row in stages.values()]
    replay_error = 0
    for stage, row in stages.items():
        replay_error = max(replay_error, abs(row["energy"] / replay[stage]["energy"] - 1))
        for name, load in row["loads"].items():
            residuals.extend((abs(load["residual"]), abs(load["energy_delta_residual"])))
            replay_error = max(replay_error, abs(load["total"] / replay[stage]["loads"][name]["total"] - 1))
    for row in transform.values():
        residuals.extend(map(abs, (*row["moments"], *row["gravity"].values())))
    shape_valid = all(row["end_clearance"] > 0 and
                      max(row["rim_residual"], row["free_intrusion"]) <= LEVEL_SET_LIMIT
                      for row in stages.values())
    result = dict(cli_sha256=sha256(cli.read_bytes()).hexdigest(), model_sha256=sha256(model).hexdigest(),
                  commands_sha256=sha256(script).hexdigest(), stages=stages, transforms=transform,
                  max_absolute_residual=max(residuals), relative_energy_replay=replay_error,
                  shape_valid=shape_valid)
    (args.out / "results.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Maximum absolute residual {max(residuals):.6g}; relative energy replay {replay_error:.6g}; "
          f"geometry valid {shape_valid}")
    return int(max(residuals) > LIMIT or replay_error > REPLAY_LIMIT or not shape_valid)


if __name__ == "__main__":
    raise SystemExit(main())
