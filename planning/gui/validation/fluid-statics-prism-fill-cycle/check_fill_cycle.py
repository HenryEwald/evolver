"""Replay a 1% gas-volume increase and its reversal on the hand prism sphere."""

import argparse
from hashlib import sha256
import json
from math import dist, pi
from pathlib import Path
import re
import runpy
import subprocess


def schedule(seed_policy):
    lines = [r'''procedure check_fill_row(integer sample) {
    printf "FILL_ROW %d %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n",
        sample,total_energy,body[1].pressure,body[1].volume,body[1].target,
        m_x.value,m_y.value,m_z.value;
}''']
    samples = {0: ("baseline", 0, 0)}

    def snapshot():
        index = len(samples) - 1
        lines.extend((f"check_fill_row({index})", f'dump "sample-{index:02}.dmp"'))

    snapshot()
    for leg, multiplier in (("increase", 1.01), ("return", 1)):
        if seed_policy == "dilate":
            lines.extend((f"fill_scale := ({multiplier} * full_target / body[1].target)^(1/3)",
                          "set vertex x x*fill_scale", "set vertex y y*fill_scale",
                          "set vertex z z*fill_scale"))
        lines.append(f"body[1].target := full_target * {multiplier}")
        for step in range(1, 11):
            lines.append("g 1")
            samples[len(samples)] = (leg, step, 0)
            snapshot()
        for step in range(20, 301, 20):
            lines.append("g 20")
            samples[len(samples)] = (leg, 10, step)
            snapshot()
    lines.extend(("q", "q", ""))
    return "\n".join(lines).encode("ascii"), samples


def replay(cli, directory, model, commands, samples):
    directory.mkdir()
    (directory / "initial.dmp").write_bytes(model)
    (directory / "run.cmd").write_bytes(commands)
    log = directory / "transcript.txt"
    with log.open("wb") as output:
        subprocess.run([str(cli), "-p1", "-x", "initial.dmp"], input=commands, cwd=directory,
                       stdout=output, stderr=subprocess.STDOUT, check=True, timeout=300)
    return read_rows(log, samples)


def read_rows(log, samples):
    transcript = log.read_text(errors="replace")
    if "Surface Evolver Version 2.70a" not in transcript:
        raise ValueError(f"Expected the 2.70a CLI in {log}")
    if re.search(r"(?:ERROR|WARNING) \d+|WARNING! Zero area", transcript, re.I):
        raise ValueError(f"Evolver diagnostic in {log}")
    rows = [(int(index), tuple(map(float, values.split())))
            for index, values in re.findall(r"FILL_ROW (\d+) ([-+.e\d ]+)", transcript)]
    if [index for index, _ in rows] != list(samples):
        raise ValueError(f"Missing or duplicate measurements in {log}")
    return dict(rows)


def audit_cycle(work, engine, samples, audit, measure, sphere):
    base_target = sphere["VOLUME"]
    rows = []
    for index, (leg, prepare, relax) in samples.items():
        energy, pressure, volume, observed_target, *moments = engine[index]
        target = 1.01 * base_target if leg == "increase" else base_target
        radius = (3 * target / (4 * pi)) ** (1 / 3)
        analytic = dict(TIP=sphere["TIP"], VOLUME=target,
                        EXACT_ENERGY=4 * pi * radius**2, EXACT_PRESSURE=2 / radius)
        mesh = measure(work / f"sample-{index:02}.dmp", (energy, pressure, volume), audit, analytic)
        issues = mesh["failed"]
        if 0 < prepare < 10:
            issues = [issue for issue in issues if issue not in ("energy", "pressure", "volume")]
        if abs(volume - mesh["independent_volume"]) > 1e-8:
            issues.append("volume closure")
        if abs(observed_target - target) > 1e-12:
            issues.append("target assignment")
        moment_error = dist(moments, mesh["moments"])
        engine_centroid = [-moment / (audit["HOST_VOLUME"] - volume) for moment in moments]
        centroid_error = dist(engine_centroid, mesh["liquid_centroid"])
        if max(moment_error, centroid_error, mesh["translated_centroid_error"]) > 1e-8:
            issues.append("moment or centroid closure")
        if rows and mesh["layout_sha256"] != rows[0]["layout_sha256"]:
            issues.append("element incidence or constraint membership")
        rows.append(dict(mesh, leg=leg, preparation_step=prepare, relaxation_step=relax,
                         target=observed_target, target_residual=volume - observed_target,
                         relative_energy_error=energy / analytic["EXACT_ENERGY"] - 1,
                         relative_pressure_error=pressure / analytic["EXACT_PRESSURE"] - 1,
                         moment_error=moment_error, centroid_error=centroid_error, failed=issues))
    return rows


def preflight_scaling(source, audit, tip):
    vertices, edges, faces, *_ = audit["mesh_from_dump"](source, False)
    reference_triangles = [tuple(edges[abs(e)][0][int(e < 0)] for e in loop)
                           for loop, _, _ in faces.values()]
    expected = {0.50: (False, True), 1.01: (False, False), 1.10: (True, False)}
    evidence = {}
    for ratio, (want_wall, want_material) in expected.items():
        scale = ratio ** (1 / 3)
        scaled = {number: tuple(scale * coord for coord in p) for number, (p, _) in vertices.items()}
        wall_margin = min(bound - abs(p[axis]) for p in scaled.values()
                          for axis, bound in enumerate((3, 2, 2)))
        normalized = {number: (x / tip, y / tip, z) for number, (x, y, z) in scaled.items()}
        contacts = sum(any(audit["intersects_material"](tuple(normalized[n] for n in face), plane)
                           for plane in audit["PLANES"]) for face in reference_triangles)
        evidence[ratio] = dict(wall_margin=wall_margin, intersecting_facets=contacts,
                               passed=((wall_margin <= 0) == want_wall and bool(contacts) == want_material))
    return evidence


def run(cli, source, out, seed_policy, existing=False):
    root = Path(__file__).resolve().parent.parent
    audit = runpy.run_path(str(root / "fluid-statics-prism-reference/run_reference.py"))
    sphere = runpy.run_path(str(root / "fluid-statics-prism-trace/check_two_window_sphere.py"))
    measure = runpy.run_path(str(root / "fluid-statics-prism-seam-adjacency/check_sphere_convergence.py"))["measure"]
    model = source.read_bytes()
    preflight = preflight_scaling(source, audit, sphere["TIP"])
    commands, samples = schedule(seed_policy)
    if existing:
        for directory in (out / "first", out / "replay"):
            if (directory / "initial.dmp").read_bytes() != model or (directory / "run.cmd").read_bytes() != commands:
                raise ValueError(f"Input or command mismatch in {directory}")
        first = read_rows(out / "first" / "transcript.txt", samples)
        second = read_rows(out / "replay" / "transcript.txt", samples)
    else:
        out.mkdir(parents=True)
        first = replay(cli, out / "first", model, commands, samples)
        second = replay(cli, out / "replay", model, commands, samples)
    rows = audit_cycle(out / "first", first, samples, audit, measure, sphere)
    replay_error = max(abs(first[i][0] / second[i][0] - 1) for i in samples)
    windows = {}
    for leg in ("increase", "return"):
        energies = {row["relaxation_step"]: row["energy"] for row in rows
                    if row["leg"] == leg and row["preparation_step"] == 10}
        windows[leg] = [abs(energies[end] / energies[end - 100] - 1) for end in (100, 200, 300)]
    drift = [b - a for a, b in zip(rows[0]["liquid_centroid"], rows[-1]["liquid_centroid"], strict=True)]
    passed = (replay_error <= 1e-12 and all(max(values) <= 1e-6 for values in windows.values())
              and all(check["passed"] for check in preflight.values())
              and not any(row["failed"] for row in rows))
    evidence = dict(seed_policy=seed_policy, cli_sha256=sha256(cli.read_bytes()).hexdigest(),
                    input_sha256=sha256(model).hexdigest(),
                    commands_sha256=sha256(commands).hexdigest(), relative_replay_error=replay_error,
                    relative_energy_windows=windows, liquid_centroid_return_drift=drift,
                    frozen_scaling_preflight=preflight, rows=rows, passed=passed)
    destination = out / ("results-rechecked.json" if existing else "results.json")
    destination.write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    failures = [(i, row["failed"]) for i, row in enumerate(rows) if row["failed"]]
    print(f"Energy windows {windows}; relative replay error {replay_error}; sample failures {failures}")
    return passed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--seed-policy", choices=("gradient", "dilate"), default="gradient")
    parser.add_argument("--audit-existing", action="store_true", help="Check the existing transcripts and dumps")
    args = parser.parse_args()
    return int(not run(args.cli.resolve(strict=True), args.source, args.out, args.seed_policy, args.audit_existing))


if __name__ == "__main__":
    raise SystemExit(main())
