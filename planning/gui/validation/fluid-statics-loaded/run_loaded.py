"""Compare transverse-load equilibria on the radius-2 circular inner wall."""

import argparse
from hashlib import sha256
import json
from math import fsum, sqrt
from pathlib import Path
import re
import runpy
import subprocess


HERE = Path(__file__).resolve().parent.parent
HAND = runpy.run_path(str(HERE / "fluid-statics-side-drop-reference/run_reference.py"))
MOMENTS = runpy.run_path(str(HERE / "fluid-statics-cylinder-moments/check_moments.py"))

BOND = 0.05
ENERGY_WINDOW = 1e-6
PRESSURE_WINDOW = 2e-4
MOMENT_LIMIT = 0.002
TORQUE_LIMIT = 5e-5
STAGES = ("coarse", "coarse_check", "fine", "fine_check")


def hand_model(pose):
    source = HAND["seed"]("circle", pose, 60)
    # For transverse unit d, F = -B*d*(d.X)^2/2 on the free facets.
    # The curl of A = B*(dy,-dx,0)*z*(d.X)^2/2 converts this to axial
    # flux. Stokes supplies its free-oriented rim integral.
    rho2 = "(x^2+y^2)"
    head = "(audit_gx*x+audit_gy*y)"
    strip = f"-audit_bond*z*{head}*(8-{rho2}^1.5)/(3*{rho2}^1.5)"
    vector_potential = f"audit_bond*{head}^2*z/2"
    fields = f"""parameter audit_bond = 0
parameter audit_gx = 0
parameter audit_gy = 1
quantity load_free energy method facet_vector_integral global
vector_integrand:
q1: -audit_bond*audit_gx*{head}^2/2
q2: -audit_bond*audit_gy*{head}^2/2
q3: 0
quantity load_rim energy method edge_vector_integral
vector_integrand:
q1: audit_gy*({vector_potential})-y*({strip})
q2: -audit_gx*({vector_potential})+x*({strip})
q3: 0

"""
    source = source.replace("\nvertices\n", "\n" + fields + "vertices\n")
    start = source.index("\nedges\n")
    end = source.index("\nfaces\n")
    return source[:start] + source[start:end].replace(
        " constraint 1\n", " constraint 1 load_rim\n") + source[end:]


def commands(generated):
    bond = "bond_Water" if generated else "audit_bond"
    free_load = "gravity_Water" if generated else "load_free"
    rim_load = "gravity_wall_Water_Tube_0" if generated else "load_rim"
    gx, gy = ("gx", "gy") if generated else ("audit_gx", "audit_gy")
    load = f"{free_load}.value+{rim_load}.value"
    # Minimize over a rigid turn about z at each load checkpoint. This
    # coordinate is slow on the asymmetric hand meshes even when area settles.
    align = [f"{gx} := 1", f"{gy} := 0", "recalc", f"audit_mx := -({load})",
             f"{gx} := 0", f"{gy} := 1", "recalc", f"audit_my := -({load})",
             "audit_m := sqrt(audit_mx^2+audit_my^2)",
             "audit_s := audit_mx/audit_m", "audit_c := audit_my/audit_m",
             "foreach vertex vv do { audit_old_x := vv.x;",
             "vv.x := audit_c*vv.x-audit_s*vv.y;",
             "vv.y := audit_s*audit_old_x+audit_c*vv.y; };", "recalc"]
    lines = ["integral_order_1d := 16", "set body target 1"]
    flux = "free_flux.value"
    if generated:
        lines.extend([
            'exec "define quantity free_flux info_only method facet_vector_integral global '
            'vector_integrand: q1: 0 q2: 0 q3: z"',
            "gx := 0", "gy := 1", "gz := 0",
        ])
    else:
        lines.extend(["r", "g 20"])
        for steps in (100, 150, 200):
            lines.extend(["r", "g 20", "V", "u", f"g {steps}"])
    lines.extend([f"{bond} := {BOND / 2}", "recalc"])
    start, end = (["conj_grad on"], ["conj_grad off", "g 1"]) if generated else ([], [])
    if generated:
        lines.extend(["g 20", "V", "u"])
    lines.extend([*align, *start, "g 150", *end, f"{bond} := {BOND}", "recalc", *align])

    steps_by_stage = (550, 250, 550, 300) if generated else (350, 200, 550, 300)
    for stage, steps in zip(STAGES, steps_by_stage, strict=True):
        if stage == "fine":
            lines.extend(["r", "g 20", "V", "u"])
        lines.extend([*start, f"g {steps}", *end, *align, "g 10",
                      *HAND["measure"](stage, "circle", flux),
                      f'printf "LOAD {stage} %.17g %d\\n",',
                      f"{free_load}.value+{rim_load}.value,",
                      "sum(vertex where not on_constraint 1,hit_constraint 2);" if generated else "0;",
                      "foreach facet ff do {",
                      f'printf "TRI {stage} ' + " ".join(["%.17g"] * 9) + r'\n",',
                      ",\n".join(",".join(f"ff.vertex[{i}].{axis}" for axis in "xyz")
                                  for i in range(1, 4)) + ";", "}"])
    return "\n".join((*lines, "q", "q")) + "\n"


def coordinates(transcript, label, stage):
    for text in re.findall(rf"{label} {stage} ([-+.eE\d ]+)", transcript):
        v = tuple(map(float, text.split()))
        yield tuple(v[i:i+3] for i in range(0, len(v), 3))


def analyze(transcript, generated):
    rows = HAND["parse"](transcript, "circle", 60, STAGES, reverse_rim=generated)
    for stage, row in rows.items():
        triangles = list(coordinates(transcript, "TRI", stage))
        rim = list(coordinates(transcript, "RIM", stage))
        if generated:
            rim = [(b, a) for a, b in rim]
        if (len(triangles), len(rim)) != (row["facets"], row["rim_edges"]):
            raise ValueError(f"Missing oriented elements at {stage}")
        free = tuple(map(fsum, zip(*(MOMENTS["face_flux"](face) for face in triangles))))
        strip = MOMENTS["strip_flux"](rim, HAND["RADIUS"])
        volume, mx, my, mz = (u + v for u, v in zip(free, strip, strict=True))
        load, hits = re.search(rf"LOAD {stage} ([-+.eE\d]+) (\d+)", transcript).groups()
        gravity_error = float(load) + BOND * my
        row.update(closed_volume=volume, centroid=(mx/volume, my/volume, mz/volume),
                   gravity=float(load), gravity_residual=gravity_error,
                   capillary_plus_gap=row["gap"]-float(load), guard_hits=int(hits))
        if abs(volume-row["volume"]) > HAND["INTEGRAL_LIMIT"]:
            row["failures"].append("independent closed volume")
        if abs(gravity_error) > HAND["INTEGRAL_LIMIT"]:
            row["failures"].append("gravity closure")
        row["angular_torque"] = BOND * mx
        if abs(row["angular_torque"]) > TORQUE_LIMIT:
            row["failures"].append("azimuthal torque")
        if row["min_area"] < 1e-4 * row["area"] / row["facets"]:
            row["failures"].append("skinny facet")
        if row["min_edge"] < 0.005 * sqrt(row["area"] / row["facets"]):
            row["failures"].append("short edge")
        if int(hits):
            row["failures"].append("extra contact")
    return rows


def run(cli, out, model, generated):
    out.mkdir()
    (out / "drop.fe").write_bytes(model)
    script = commands(generated)
    (out / "run.cmd").write_text(script, encoding="ascii", newline="\n")
    attempts = []
    for label in ("first", "replay"):
        transcript_path = out / f"{label}.txt"
        with transcript_path.open("wb") as transcript_file:
            subprocess.run([str(cli), "-p1", "-x", "drop.fe"], cwd=out,
                           input=script.encode("ascii"), stdout=transcript_file,
                           stderr=subprocess.STDOUT, timeout=300, check=True)
        transcript = transcript_path.read_text(encoding="utf-8", errors="replace")
        if "Version 2.70a" not in transcript or re.search(r"(?:ERROR|WARNING) \d+", transcript):
            raise ValueError(f"Unexpected engine output in {transcript_path}")
        attempts.append(analyze(transcript, generated))
    first, replay = attempts
    for stage, row in first.items():
        error = abs(row["energy"] / replay[stage]["energy"] - 1)
        row["relative_replay_error"] = error
        if error > HAND["REPLAY_LIMIT"]:
            row["failures"].append("CLI replay")
    for base in ("coarse", "fine"):
        last = first[base + "_check"]
        prior = first[base]
        for name, limit in (("energy", ENERGY_WINDOW), ("pressure", PRESSURE_WINDOW)):
            change = last[name] / prior[name] - 1
            last[f"relative_{name}_window"] = change
            if abs(change) > limit:
                last["failures"].append(f"{name} convergence window")
    print(out.name, {stage: row["failures"] for stage, row in first.items()}, flush=True)
    return dict(input_sha256=sha256(model).hexdigest(),
                commands_sha256=sha256(script.encode("ascii")).hexdigest(), rows=first)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("corrected", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--reuse-hand", type=Path, help="reuse hand runs in an earlier results.json")
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    out = args.out.resolve()
    out.mkdir(parents=True)
    cli_hash = sha256(cli.read_bytes()).hexdigest()
    cases = {}
    models = {}
    if args.reuse_hand:
        evidence = json.loads(args.reuse_hand.read_text(encoding="utf-8"))
        if evidence["cli_sha256"] != cli_hash or evidence["bond"] != BOND:
            raise ValueError("Reference must use the same CLI and Bond number")
        for pose in (0, 90):
            name = f"pose{pose}"
            case = evidence["cases"][name]
            if (case["input_sha256"] != sha256(hand_model(pose).encode("ascii")).hexdigest()
                    or case["commands_sha256"] != sha256(commands(False).encode("ascii")).hexdigest()):
                raise ValueError(f"Reference input or schedule differs for {name}")
            cases[name] = case
    else:
        models.update({f"pose{pose}": (hand_model(pose).encode("ascii"), False) for pose in (0, 90)})
    models["corrected"] = (args.corrected.read_bytes(), True)
    if args.baseline:
        models["baseline"] = (args.baseline.read_bytes(), True)
    cases.update({name: run(cli, out / name, *model) for name, model in models.items()})
    oracle = cases["pose0"]["rows"]["fine_check"]
    pairs = {}
    for name in ("pose90", "corrected"):
        row = cases[name]["rows"]["fine_check"]
        pairs[name] = dict(energy=row["energy"]/oracle["energy"]-1,
                           pressure=row["pressure"]/oracle["pressure"]-1,
                           centroid_y=row["centroid"][1]/oracle["centroid"][1]-1)
        for metric, limit in (("energy", HAND["PAIR_ENERGY_LIMIT"]),
                              ("pressure", HAND["PAIR_PRESSURE_LIMIT"]),
                              ("centroid_y", MOMENT_LIMIT)):
            if abs(pairs[name][metric]) > limit:
                row["failures"].append(f"hand-reference {metric}")
    evidence = dict(cli_sha256=cli_hash, bond=BOND,
                    cases=cases, finest_relative_differences=pairs)
    (out / "results.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print(pairs, flush=True)
    return int(any(row["failures"] for name, case in cases.items() if name != "baseline"
                   for row in case["rows"].values()))


if __name__ == "__main__":
    raise SystemExit(main())
