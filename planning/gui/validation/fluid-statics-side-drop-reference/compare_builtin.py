"""Compare a frozen generator output to the independent circular drop."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess

from run_reference import (
    INTEGRAL_LIMIT, PAIR_ENERGY_LIMIT, PAIR_PRESSURE_LIMIT, REPLAY_LIMIT, measure, parse,
)


def lifted_input(generated, out):
    """Change just the three cylindrical fields in a copy of this fixture."""
    source = generated.read_text(encoding="utf-8")
    angular_x = "2*z*y/(x^2+y^2)"
    angular_y = "-2*z*x/(x^2+y^2)"
    wetting = "-tension_Water*cos(theta_Water_Tube*pi/180)"
    replacements = (
        ("constraint 1 convex", "c", "-z*y*(2/(x^2+y^2)-1/6)", "z*x*(2/(x^2+y^2)-1/6)"),
        ("method_instance wetting_Water_Tube_0_instance", "q",
         f"{wetting}*({angular_x})", f"{wetting}*({angular_y})"),
        ("method_instance wetted_area_Water_Tube_0_instance", "q", angular_x, angular_y),
    )
    for header, component, first, second in replacements:
        start = source.index(header)
        end = source.index(f"{component}3:", start)
        block, count = re.subn(
            rf"^([ ]*{component}[12]:).*$",
            lambda m: m[1] + " " + (first if m[1].endswith("1:") else second),
            source[start:end], flags=re.M,
        )
        if count != 2:
            raise ValueError(f"Expected two components on {header}")
        source = source[:start] + block + source[end:]
    path = out / "circle-lifted.fe"
    path.write_text("// Diagnostic copy with cylindrical wall integrands\n" + source,
                    encoding="utf-8", newline="\n")
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("generated", type=Path)
    parser.add_argument("hand_results", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--cg", action="store_true", help="use conjugate gradient for the long blocks")
    parser.add_argument("--lifted-fields", action="store_true", help="test corrected wall fields in a copy")
    args = parser.parse_args()
    cli, generated = (path.resolve(strict=True) for path in (args.cli, args.generated))
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    model = lifted_input(generated, out) if args.lifted_fields else generated
    hand = json.loads(args.hand_results.read_text(encoding="utf-8"))
    oracle = hand["results"]["circle-60-pose0"]["stages"]["finest"]
    stages = ("frozen", "prepared", "coarse", "finest")
    # The runtime info quantity leaves the generated datafile bytes intact.
    commands = [
        'exec "define quantity audit_z_flux info_only method facet_vector_integral global '
        'vector_integrand: q1: 0 q2: 0 q3: z"',
        "integral_order_1d := 16", "recalc",
    ]
    long_block = ("conj_grad on",) if args.cg else ()
    end_block = ("conj_grad off", "g 1") if args.cg else ()
    for stage, steps in zip(stages, (
        (), ("set body target 1", "g 20"),
        ("V", "u", *long_block, "g 200", *end_block),
        ("r", "g 20", "V", "u", *long_block, "g 300", *end_block),
    )):
        commands.extend(steps)
        commands.extend(measure(stage, "circle", "audit_z_flux.value"))
        commands.extend([
            f'printf "BUILTIN {stage} %.17g %d\\n", wetted_area_Water_Tube_0.value,',
            "sum(vertex where not on_constraint 1,hit_constraint 2);",
        ])
    commands.extend(["q", "q"])
    script = "\n".join(commands) + "\n"
    (out / "circle-native.cmd").write_text(script, encoding="ascii", newline="\n")
    runs = []
    for name in ("native", "native-replay"):
        proc = subprocess.run([str(cli), "-p1", "-x", str(model)], cwd=out, input=script,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, timeout=300)
        (out / f"{name}.txt").write_text(proc.stdout, encoding="utf-8")
        proc.check_returncode()
        if re.search(r"(?:WARNING|ERROR) \d+", proc.stdout, re.I):
            raise ValueError(f"Engine diagnostic in {name}.txt")
        # The Design generator stores rim edges with the omitted wall's
        # orientation. The hand flux integral uses the free-surface boundary.
        rows = parse(proc.stdout, "circle", 60, stages, reverse_rim=True)
        auxiliary = re.findall(r"BUILTIN (\w+) ([-+.eE\d]+) (\d+)", proc.stdout)
        if tuple(stage for stage, _, _ in auxiliary) != stages:
            raise ValueError(f"Missing built-in field measurements in {name}.txt")
        for stage, area, guard_hits in auxiliary:
            row = rows[stage]
            row["builtin_wetted_area"] = float(area)
            row["wetted_area_residual"] = float(area) - row["wall_area"]
            row["volume_minus_free_flux"] = row["volume"] - row["flux"]
            if abs(row["wetted_area_residual"]) > INTEGRAL_LIMIT:
                row["failures"].append("wetted area closure")
            row["interior_guard_hits"] = int(guard_hits)
            if row["interior_guard_hits"]:
                row["failures"].append("extra contact")
        runs.append(rows)
    for stage, row in runs[0].items():
        row["relative_replay_energy_difference"] = runs[1][stage]["energy"] / row["energy"] - 1
        if abs(row["relative_replay_energy_difference"]) > REPLAY_LIMIT:
            row["failures"].append("CLI replay")
    final = runs[0]["finest"]
    delta = {metric: final[metric] / oracle[metric] - 1 for metric in ("energy", "pressure")}
    if abs(delta["energy"]) > PAIR_ENERGY_LIMIT:
        final["failures"].append("hand-reference energy")
    if abs(delta["pressure"]) > PAIR_PRESSURE_LIMIT:
        final["failures"].append("hand-reference pressure")
    inputs = dict.fromkeys((cli, generated, model, args.hand_results))
    evidence = dict(hashes={path.name: sha256(path.read_bytes()).hexdigest() for path in inputs},
                    stages=runs[0], refined_relative_differences=delta)
    (out / "results.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    for stage, row in runs[0].items():
        print(stage, row["failures"], flush=True)
    return int(any(row["failures"] for row in runs[0].values()))


if __name__ == "__main__":
    raise SystemExit(main())
