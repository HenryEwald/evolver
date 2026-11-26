"""Continue the two-window hand sphere for three fixed energy windows."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import runpy
import subprocess


STEPS = range(0, 301, 20)
MEASURE = ('printf "WINDOW %.17g %.17g %.17g\\n", '
           'total_energy, body[1].pressure, body[1].volume;')


def commands():
    lines = []
    for step in STEPS:
        if step:
            lines.append("g 20")
        lines.extend((MEASURE, f'dump "step-{step:03}.dmp"'))
    lines.extend(("q", "q", ""))
    return "\n".join(lines).encode("ascii")


def measure(mesh_path, engine, reference, sphere):
    mesh = reference["audit"](mesh_path)
    vertices, edges, faces, *_ = reference["mesh_from_dump"](mesh_path, False)
    element_layout = (
        [(number, sorted(tags)) for number, (_, tags) in sorted(vertices.items())],
        [(number, ends, sorted(tags)) for number, (ends, tags) in sorted(edges.items())],
        [(number, loop, cap, sorted(tags)) for number, (loop, cap, tags) in sorted(faces.items())],
    )
    layout_hash = sha256(json.dumps(element_layout).encode("ascii")).hexdigest()
    tip = sphere["TIP"]
    contacts = 0
    for loop, _, _ in faces.values():
        points = [vertices[edges[abs(e)][0][int(e < 0)]][0] for e in loop]
        scaled = [(x / tip, y / tip, z) for x, y, z in points]
        contacts += any(reference["intersects_material"](scaled, plane) for plane in reference["PLANES"])

    energy, pressure, volume = engine
    openings = mesh["openings"]
    tip_margin = min((loop["tip_margin"] + 1 - tip for loop in openings.values()), default=-1)
    min_span = min((loop["width"] for loop in openings.values()), default=0)
    checks = {
        "energy": abs(energy / sphere["EXACT_ENERGY"] - 1) <= .001,
        "pressure": abs(pressure / sphere["EXACT_PRESSURE"] - 1) <= .002,
        "volume": abs(volume - sphere["VOLUME"]) <= 1e-8 and abs(mesh["volume"] - volume) <= 1e-8,
        "mesh": (mesh["min_edge_length"] > 0 and mesh["min_facet_area"] > 0
                 and mesh["edge_ratio"] <= 10 and mesh["area_ratio"] <= 100),
        "topology": (mesh["components"] == 1 and mesh["euler"] == 2 and
                     mesh["nonmanifold_vertex_links"] == 0 and mesh["repeated_endpoint_pairs"] == 0),
        "windows": (set(openings) == {"xwindow", "ywindow"} and min_span >= .01 and tip_margin > 0
                    and all(loop["closed_loop"] and loop["max_plane_error"] <= 1e-8
                            for loop in openings.values())),
        "containment": mesh["wall_violation"] < 0 and contacts == 0,
    }
    return dict(energy=energy, pressure=pressure, volume=volume, independent_volume=mesh["volume"],
                wall_margin=-mesh["wall_violation"], tip_margin=tip_margin, min_span=min_span,
                facet_count=len(faces), intersecting_facets=contacts, edge_ratio=mesh["edge_ratio"],
                area_ratio=mesh["area_ratio"], mesh_counts=mesh["vef"], constraints=mesh["constraints"],
                layout_sha256=layout_hash,
                moments=mesh["moments"], liquid_centroid=mesh["liquid_centroid"],
                translated_centroid_error=mesh["translation_error"],
                failed=[check for check, ok in checks.items() if not ok])


def run(cli, initial, work, reference, sphere):
    work.mkdir()
    model = initial.read_bytes()
    (work / "initial.dmp").write_bytes(model)
    stream = commands()
    (work / "run.cmd").write_bytes(stream)
    replay = work / "replay"
    replay.mkdir()
    (replay / "initial.dmp").write_bytes(model)
    energies = []
    for directory, log in ((work, "transcript.txt"), (replay, "replay.txt")):
        with (work / log).open("wb") as output:
            subprocess.run([str(cli), "-p1", "-x", "initial.dmp"], input=stream, cwd=directory,
                           stdout=output, stderr=subprocess.STDOUT, timeout=180, check=True)
        transcript = (work / log).read_text(errors="replace")
        if re.search(r"(?:ERROR|WARNING) \d+|WARNING! Zero area", transcript, re.I):
            raise ValueError(f"Evolver diagnostic in {work / log}")
        engine = [tuple(map(float, row.split())) for row in re.findall(r"WINDOW ([-+.e\d ]+)", transcript)]
        if len(engine) != len(STEPS):
            raise ValueError(f"Expected {len(STEPS)} measurements in {work / log}, got {len(engine)}")
        energies.append([row[0] for row in engine])
        if directory == work:
            rows = {step: measure(work / f"step-{step:03}.dmp", row, reference, sphere)
                    for step, row in zip(STEPS, engine, strict=True)}

    relative_changes = [abs(rows[end]["energy"] / rows[end - 100]["energy"] - 1)
                        for end in (100, 200, 300)]
    replay_error = max(abs(a / b - 1) for a, b in zip(*energies, strict=True))
    return dict(input_sha256=sha256(model).hexdigest(), commands_sha256=sha256(stream).hexdigest(),
                relative_changes=relative_changes, relative_replay_error=replay_error, rows=rows,
                passed=(max(relative_changes) <= 1e-6 and replay_error <= 1e-12 and
                        not any(row["failed"] for row in rows.values())))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("initial", type=Path, help="Output directory of the accepted sphere reference")
    parser.add_argument("out", type=Path)
    parser.add_argument("--mesh", choices=("n8", "n16"), action="append")
    parser.add_argument("--restart-step", type=int, choices=STEPS,
                        help="Restart from a dump written by an earlier window run")
    args = parser.parse_args()
    args.out.mkdir(parents=True)
    root = Path(__file__).resolve().parent.parent
    reference = runpy.run_path(str(root / "fluid-statics-prism-reference/run_reference.py"))
    sphere = runpy.run_path(str(root / "fluid-statics-prism-trace/check_two_window_sphere.py"))
    cli = args.cli.resolve(strict=True)
    dump = "first.dmp" if args.restart_step is None else f"step-{args.restart_step:03}.dmp"
    results = {name: run(cli, args.initial / name / dump, args.out / name, reference, sphere)
               for name in args.mesh or ("n8", "n16")}
    (args.out / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    for name, result in results.items():
        print(name, result["relative_changes"], result["relative_replay_error"],
              {step: row["failed"] for step, row in result["rows"].items() if row["failed"]})
    return int(not all(result["passed"] for result in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
