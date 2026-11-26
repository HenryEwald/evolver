"""Locate the first failed W2 vane audit in a maintained prism run."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import runpy
import subprocess


AUDIT = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                           "fluid-statics-prism-reference" / "run_reference.py"))


def trace_commands(original, blocks):
    procedure_at = original.index("procedure prism_maintain(")
    schedule_at = original.index("prism_row(0)", procedure_at)
    preparation, relax = original[schedule_at:].split('dump "prepared.dmp"\n', 1)
    procedure = original[procedure_at:schedule_at]
    signature, edits = procedure.split("  foreach edge ee", 1)
    collapse, regularize = ("  foreach edge ee" + edits).split("  u; u; u;\n", 1)
    refine, finish = regularize.split("\n", 1)
    assert finish == "  u; u; u; V;\n}\n"
    commands = [original[:procedure_at], preparation]
    names = []

    def checkpoint(label, operation, inside_procedure=False):
        name = f"{len(names):03d}-{label}"
        names.append(name)
        terminator = ";" if inside_procedure else ""
        commands.extend([operation, f'dump "{name}.dmp"{terminator}\n'])

    checkpoint("prepared", "")
    for branch in relax.splitlines():
        if branch in {"g 20", "u", "V"}:
            checkpoint({"g 20": "gradient", "u": "flip", "V": "average"}[branch],
                       branch + "\n")
        elif branch.startswith("prism_maintain("):
            nominal = branch.removeprefix("prism_maintain(").removesuffix(")")
            index = len(names)
            name = f"trace_maintain_{index}"
            commands.append(signature.replace("prism_maintain", name))
            checkpoint("collapse", collapse, True)
            for _ in range(3):
                checkpoint("flip", "  u;\n", True)
            checkpoint("split", refine + "\n", True)
            for _ in range(3):
                checkpoint("flip", "  u;\n", True)
            checkpoint("after-maintenance", "  V;\n", True)
            commands.extend(["}\n", f"{name}({nominal})\n"])
        elif branch.startswith("prism_row("):
            commands.append(branch + "\n")
            if branch == f"prism_row({10 + blocks})":
                checkpoint("block-end", "")
                break
    commands.append('q\nq\n')
    return "".join(commands), names


def run(cli, original, destination, blocks):
    destination.mkdir(parents=True)
    commands, stages = trace_commands((original / "run.cmd").read_text(), blocks)
    seed = (original / "reference.fe").read_bytes()
    (destination / "reference.fe").write_bytes(seed)
    script = commands.encode("ascii")
    (destination / "run.cmd").write_bytes(script)
    with (destination / "transcript.txt").open("wb") as transcript:
        subprocess.run([str(cli), "-p1", "-x", "reference.fe"], cwd=destination,
                       input=script, stdout=transcript, stderr=subprocess.STDOUT,
                       check=True, timeout=240)
    transcript = (destination / "transcript.txt").read_text(errors="replace")
    if re.search(r"(?:ERROR|WARNING) \d+", transcript, re.I):
        raise ValueError("Evolver reported an error or numbered warning")
    audit = AUDIT["audit"]
    records = {}
    for stage in stages:
        mesh = audit(destination / f"{stage}.dmp")
        records[stage] = {key: mesh[key] for key in (
            "vef", "volume", "euler", "nonmanifold_vertex_links", "repeated_endpoint_pairs",
            "edge_ratio", "area_ratio", "free_material_intersections",
            "first_material_intersections", "openings", "intended_caps")}
    hashes = {"cli": sha256(cli.read_bytes()).hexdigest(), "seed": sha256(seed).hexdigest(),
              "commands": sha256(script).hexdigest()}
    endpoint_matches = None
    if blocks == 10:
        read_mesh = AUDIT["mesh_from_dump"]
        endpoint_matches = (read_mesh(original / "zero.dmp", False)
                            == read_mesh(destination / f"{stages[-1]}.dmp", False))
    evidence = dict(hashes=hashes, endpoint_matches=endpoint_matches, stages=records)
    (destination / "trace.json").write_text(json.dumps(evidence, indent=2) + "\n",
                                            encoding="utf-8")
    first = next((stage for stage in stages if records[stage]["free_material_intersections"]),
                 None)
    print(f"{original.name}: {len(stages)} checkpoints, first vane intersection: {first}")
    if blocks == 10:
        print(f"Uninstrumented zero-load mesh reproduced: {endpoint_matches}")
        if not endpoint_matches:
            raise ValueError("Trace changed the zero-load endpoint")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("maintained_case", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--blocks", type=int, default=10, choices=range(1, 11))
    args = parser.parse_args()
    run(args.cli.resolve(strict=True), args.maintained_case, args.out, args.blocks)


if __name__ == "__main__":
    main()
