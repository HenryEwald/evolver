"""Bounded P11 checkpoint probes; diagnostic success is not PT2 acceptance.

Use a preserved .dmp and .cmd, and a new output directory. Always retain a
hash-bound receipt, including for timeouts, parse failures and engine errors.
The scripts and acceptance tolerances are never silently changed.
Use --final-checkpoint to require a new nonempty dump and bind its hash;
the supplied command file remains responsible for writing that dump.
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import time

TANK_VOLUME = 5.864306286700947
IDENTITY_TOLERANCE = 1e-14


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def audit(text, expected_fills, bond):
    rows = []
    topology = []
    failures = []
    warnings = {}
    for line in text.splitlines():
        line = re.sub(r"^(?:(?:Enter command:|more>)\s*)+", "", line.strip())
        warning = re.match(r"WARNING\s+(\d+)\b", line, re.IGNORECASE)
        if warning:
            code = warning[1]
            warnings[code] = warnings.get(code, 0) + 1
        if re.match(r"(?:ERROR(?:\s+\d+|:)|syntax error)", line, re.IGNORECASE):
            failures.append(line)
        if line.startswith("PT11_ROW"):
            try:
                fields = line.split(",")
                if fields[0] != "PT11_ROW":
                    raise ValueError("invalid row marker")
                values = [float(value) for value in fields[1:]]
                if len(values) != 21 or not all(map(math.isfinite, values)):
                    raise ValueError("expected 21 finite fields")
                if any(values[index] != int(values[index]) or values[index] < 0
                       for index in (12, 14, 15, 16, 17, 18)):
                    raise ValueError("invalid integer field")
                rows.append(values)
            except ValueError as error:
                failures.append("malformed row: " + str(error))
        if line.startswith("PT11_TOPOLOGY"):
            try:
                fields = line.split(",")
                if fields[0] != "PT11_TOPOLOGY":
                    raise ValueError("invalid topology marker")
                values = [float(value) for value in fields[1:]]
                if len(values) != 3 or not all(map(math.isfinite, values)):
                    raise ValueError("expected 3 finite fields")
                if values[2] < 0 or values[2] != int(values[2]):
                    raise ValueError("invalid facet count")
                topology.append(values)
            except ValueError as error:
                failures.append("malformed topology: " + str(error))
    if len(rows) != len(expected_fills) or len(topology) != len(expected_fills):
        failures.append("incomplete or duplicate row/topology stream")
    for index, fill in enumerate(expected_fills):
        matching = [row for row in rows if abs(row[0] - fill) <= IDENTITY_TOLERANCE
                    and abs(row[1] - bond) <= IDENTITY_TOLERANCE]
        meshes = [row for row in topology if abs(row[0] - fill) <= IDENTITY_TOLERANCE
                  and abs(row[1] - bond) <= IDENTITY_TOLERANCE]
        label = f"fill {fill:g}"
        if len(matching) != 1 or len(meshes) != 1:
            failures.append(label + ": missing or duplicate identity")
            continue
        row = matching[0]
        if index < len(rows) and rows[index] is not row:
            failures.append(label + ": wrong row order")
        if index < len(topology) and topology[index] is not meshes[0]:
            failures.append(label + ": wrong topology order")
        if row[15] != 1:
            failures.append(label + ": unconverged")
        if row[12] != 0 or not 0 <= row[13] <= 0.02:
            failures.append(label + ": obstacle crossings")
        if row[11] < -1e-9 or row[19] < -1e-8:
            failures.append(label + ": invalid containment/obstacle clearance")
        if not 0 <= row[20] <= 1e-7:
            failures.append(label + ": invalid volume residual")
        if meshes[0][2] != 0:
            failures.append(label + ": nonpositive facet area")
        target = (1 - fill) * TANK_VOLUME
        if not 0 < row[4] < TANK_VOLUME or abs(row[4] - target) / target > 1e-7:
            failures.append(label + ": wrong physical volume for fill")
        if row[2] <= 0 or row[14] <= 0 or row[14] > 6000:
            failures.append(label + ": invalid area/iteration count")
        if any(row[index] <= 0 for index in (16, 17, 18)):
            failures.append(label + ": invalid volume/mesh counts")
        if row[18] > 40000:
            failures.append(label + ": facet budget exceeded")
    # Preserve P11's existing conditional 1792 rule; every other numbered
    # warning remains fatal. Final audits above are required independently.
    for code in warnings:
        if code != "1792":
            failures.append("fatal numbered warning " + code)
    return dict(rows=rows, topology=topology, warnings=warnings,
                failures=failures, diagnostic_bounds_pass=not failures)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkpoint", type=Path)
    parser.add_argument("commands", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--timeout", type=int, default=240)
    parser.add_argument("--fills", default="0.8,0.5")
    parser.add_argument("--bond", type=float, default=0.3)
    parser.add_argument("--final-checkpoint", type=Path,
                        help="expected new dump written by the supplied commands; bind its hash in the receipt")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[3]
    cli = root / "build-native/bin/evolver.exe"
    checkpoint = args.checkpoint.resolve(strict=True)
    commands = args.commands.resolve(strict=True)
    final_checkpoint = args.final_checkpoint.resolve() if args.final_checkpoint else None
    if final_checkpoint and final_checkpoint.exists():
        parser.error("final checkpoint already exists; preserved dumps must not be overwritten")
    fills = [float(value) for value in args.fills.split(",")]
    if (args.timeout <= 0 or not fills or not all(map(math.isfinite, fills + [args.bond]))
            or any(not 0 < fill < 1 for fill in fills)
            or len(set(fills)) != len(fills)):
        parser.error("timeout must be positive; fills must be distinct and between 0 and 1; identities must be finite")
    script = commands.read_bytes()
    if any(len(line) > 240 for line in script.splitlines()):
        parser.error("command exceeds the CLI's 240-column probe limit")
    # Creating a fresh directory is mandatory: preserved attempts are immutable.
    args.output.mkdir(parents=True, exist_ok=False)
    executed = args.output / "commands.cmd"
    executed.write_bytes(script)
    audit_source = args.output / "audit-source.py"
    audit_source.write_bytes(Path(__file__).read_bytes())
    log = args.output / "probe.log"
    receipt = dict(format="PT11-loaded-probe-v1", checkpoint=str(checkpoint),
                   checkpoint_sha256=digest(checkpoint), commands_sha256=digest(executed),
                   cli_sha256=digest(cli), timeout_seconds=args.timeout,
                   audit_script_sha256=digest(audit_source),
                   expected_fills=fills, bond=args.bond, pt2_acceptance=False)
    if final_checkpoint:
        receipt["final_checkpoint"] = str(final_checkpoint)
    started = time.monotonic()
    environment = dict(os.environ, EVOLVERPATH=str(root / "fe") + ";" + str(root / "doc"))
    with executed.open("rb") as stdin, log.open("wb") as stdout:
        try:
            process = subprocess.run([str(cli), "-x", str(checkpoint)], stdin=stdin,
                                     stdout=stdout, stderr=subprocess.STDOUT,
                                     cwd=root, env=environment, timeout=args.timeout,
                                     creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            receipt.update(completed=True, exit_code=process.returncode)
        except subprocess.TimeoutExpired:
            receipt.update(completed=False, exit_code=None, reason="fixed diagnostic time limit")
        except OSError as error:
            receipt.update(completed=False, exit_code=None, reason=str(error))
    receipt["elapsed_seconds"] = time.monotonic() - started
    receipt["log_sha256"] = digest(log)
    receipt.update(audit(log.read_text(errors="replace"), fills, args.bond))
    if final_checkpoint:
        if final_checkpoint.is_file() and final_checkpoint.stat().st_size:
            receipt["final_checkpoint_sha256"] = digest(final_checkpoint)
        else:
            receipt["failures"].append("expected final checkpoint missing or empty")
    if not receipt["completed"] or receipt["exit_code"] != 0:
        receipt["failures"].append(receipt.get("reason", "CLI nonzero exit"))
    if digest(checkpoint) != receipt["checkpoint_sha256"] or digest(cli) != receipt["cli_sha256"]:
        receipt["failures"].append("input changed during execution")
    if digest(executed) != receipt["commands_sha256"]:
        receipt["failures"].append("commands changed during execution")
    if digest(audit_source) != receipt["audit_script_sha256"]:
        receipt["failures"].append("auditor source changed during execution")
    receipt["diagnostic_bounds_pass"] = not receipt["failures"]
    (args.output / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps({key: receipt[key] for key in
                      ("completed", "elapsed_seconds", "warnings", "failures",
                       "diagnostic_bounds_pass", "pt2_acceptance")}), flush=True)
    return 0 if receipt["diagnostic_bounds_pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
