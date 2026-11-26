"""Check the axial translation mode of the prepared rectangular vane seed."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import runpy
import subprocess


LOAD = 0.05
SHIFT = 0.125
TOLERANCE = 1e-8
COMMANDS = f"""load_strength := {LOAD}
recalc
prism_row(0)
set vertex z z-{SHIFT}
recalc
prism_row(1)
dump "down.dmp"
set vertex z z+{2 * SHIFT}
recalc
prism_row(2)
dump "up.dmp"
q
q
"""


def run(cli, prepared, out):
    audit = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                               "fluid-statics-prism-reference" / "run_reference.py"))
    seed = prepared.read_bytes()
    out.mkdir(parents=True)
    (out / "prepared.dmp").write_bytes(seed)
    commands = COMMANDS.encode("ascii")
    (out / "run.cmd").write_bytes(commands)
    with (out / "transcript.txt").open("wb") as transcript:
        subprocess.run([str(cli), "-p1", "-x", "prepared.dmp"], cwd=out,
                       input=commands, stdout=transcript, stderr=subprocess.STDOUT,
                       check=True, timeout=30)
    transcript = (out / "transcript.txt").read_text(errors="replace")
    if re.search(r"(?:ERROR|WARNING) \d+", transcript, re.I):
        raise ValueError("Evolver reported an error or numbered warning")
    row_names = ("volume", "target", "energy", "area", "mx", "my", "mz")
    rows = {
        int(id_text): dict(zip(row_names, map(float, values.split()), strict=True))
        for id_text, values in re.findall(r"PRISM ROW (\d+) ([-+.e\d ]+)", transcript, re.I)
    }
    if set(rows) != {0, 1, 2}:
        raise ValueError("Expected the baseline and both translated measurements")
    baseline = rows[0]
    reference = audit["audit"](out / "prepared.dmp")
    checks = {}
    for index, (name, shift) in enumerate((("down", -SHIFT), ("up", SHIFT)), 1):
        mesh = audit["audit"](out / f"{name}.dmp")
        observed = rows[index]
        energy_change = observed["energy"] - baseline["energy"]
        expected = -LOAD * reference["volume"] * shift
        moment_change = mesh["moments"][2] - reference["moments"][2]
        centroid_change = mesh["liquid_centroid"][2] - reference["liquid_centroid"][2]
        expected_centroid_change = -reference["volume"] * shift / reference["liquid_volume"]
        residuals = {
            "energy": energy_change - expected,
            "volume": mesh["volume"] - reference["volume"],
            "area": observed["area"] - baseline["area"],
            "moment": moment_change - reference["volume"] * shift,
            "centroid": centroid_change - expected_centroid_change,
        }
        valid = (not mesh["free_material_intersections"] and mesh["wall_violation"] < 0
                 and mesh["components"] == 1 and mesh["euler"] == 2
                 and set(mesh["openings"]) == {"xwindow", "ywindow"}
                 and all(rim["closed_loop"] and rim["width"] >= 0.01
                         and rim["tip_margin"] >= -TOLERANCE
                         and rim["max_plane_error"] <= TOLERANCE
                         for rim in mesh["openings"].values()))
        if valid:
            residuals["window_width"] = max(
                abs(rim["width"] - reference["openings"][name]["width"])
                for name, rim in mesh["openings"].items())
        checks[name] = dict(shift=shift, observed=observed, energy_change=energy_change,
                            expected=expected, residuals=residuals, valid=valid,
                            passed=valid and max(map(abs, residuals.values())) <= TOLERANCE)
    hashes = {"cli": sha256(cli.read_bytes()).hexdigest(), "seed": sha256(seed).hexdigest(),
              "commands": sha256(commands).hexdigest()}
    (out / "results.json").write_text(json.dumps(dict(hashes=hashes, baseline=baseline,
                                                      checks=checks), indent=2) + "\n",
                                     encoding="utf-8")
    for name, check in checks.items():
        print(f"{name}: observed {check['energy_change']:+.15g}, "
              f"expected {check['expected']:+.15g}, passed {check['passed']}")
    return all(check["passed"] for check in checks.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("prepared", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    return int(not run(args.cli.resolve(strict=True), args.prepared, args.out))


if __name__ == "__main__":
    raise SystemExit(main())
