"""Read-only post-exit audit of check-grid.py projects. Pass engine, then projects."""
import csv
import hashlib
import json
import math
from pathlib import Path
from itertools import product
import sys


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def table(path):
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def embedded(path):
    text = path.read_text(encoding="utf-8")
    assert text.count("/* evolver-design 1") == 1
    return json.JSONDecoder().raw_decode(text.split("/* evolver-design 1")[1].lstrip())[0]


def audit_plate(spec, folder, link):
    # Independent fixture checks. Full byte regeneration belongs to the host.
    assert spec["spec"]["start"] == "cold" and not spec["user_text_base64"]
    assert spec["command"] in ("fluid_solve", "fluid_report()")
    assert "predecessor" not in link
    plate = embedded(Path(__file__).resolve().parents[4] / "gui/fluid/templates/01-sessile-drop.fe")
    design = embedded(folder / "model.fe")
    frozen = spec["spec"]["design"]
    params = frozen["parameters"]
    assert params[:2] == plate["parameters"]
    assert frozen == dict(plate, parameters=params)
    resolved = [dict(p, expression=link["values"][p["name"]])
                if not p["runtime"] and p["name"] in link["values"] else p for p in params]
    assert design == dict(frozen, parameters=resolved)


engine = digest(Path(sys.argv[1]))
assert sys.argv[2:]
for project in map(Path, sys.argv[2:]):
    runs = project / "runs"
    lane = project.name.split("-", 1)[0]
    if lane == "duplicate":
        assert (project / "repeat.log").read_bytes() == b"xxx"
        lane = "retryfollow"
    if lane in ("interrupt", "publishkill", "restartkill", "successkill"):
        reservation, = runs.glob("*/reservation.json")
        link = json.loads(reservation.read_bytes())
        assert link["run_id"] == reservation.parent.name and link["attempt_id"] == "0.a1"
        assert link["spec_sha256"] == digest(runs / link["sweep_id"] / "spec.json")
        assert link["commands_sha256"] == digest(reservation.with_name("run.cmd"))
        recovery = table(runs / "ledger.csv")
        assert not list(runs.glob("*/sweep.json")) and len(recovery) == 2
        assert {r["run_id"] for r in recovery} == {link["sweep_id"], link["run_id"]}
        assert all(not r["energy"] for r in recovery)
        result = reservation.with_name("results.json")
        assert result.exists() == (lane != "interrupt")
        if result.exists():
            payload = json.loads(result.read_bytes())
            assert payload["run_id"] == link["run_id"]
            if lane == "successkill":
                assert math.isfinite(float(payload["engine_energy"])) and not payload.get("error")
            else:
                assert payload["engine_energy"] is None and payload["error"] == "worker_exit during solve"
        for key in ("sweep_id", "run_id"):
            folder = runs / link[key]
            status = json.loads((folder / "status.json").read_bytes())
            entry, = [r for r in recovery if r["run_id"] == folder.name]
            assert status["status"] == entry["status"] and status["elapsed_s"] > 0
            if key == "run_id" and lane == "restartkill":
                assert status["status"] == "failed" and not (folder / "status.original.json").exists()
                for name in ("results.json", "model.fe", "run.cmd", "transcript.txt"):
                    assert status[name + "_sha256"] == digest(folder / name)
                assert status["engine_build"] == entry["engine_build"] == engine
                continue
            assert status["status"] == "interrupted"
            original = folder / "status.original.json"
            assert status["recovery"]["original_status_sha256"] == digest(original)
            before = json.loads(original.read_bytes())
            assert before["status"] in ("running", "queued")
            assert before["id"] == status["id"] == folder.name
            assert before["run_kind"] == status["run_kind"] == entry["kind"]
        print(project, "PASS recovered status originals and frozen reservation")
        continue
    if project.name.startswith(("specquota-", "pointquota-")):
        records = [json.loads(p.read_bytes()) for p in runs.glob("[0-9]*/status.json")]
        expected = ["sweep", "sweep_point"] if project.name.startswith("pointquota-") else ["sweep"]
        assert sorted(r["run_kind"] for r in records) == expected
        assert all(r["status"] == "interrupted" and r["elapsed_s"] >= 0 for r in records)
        assert not (runs / "ledger.csv").exists()
        assert not list(runs.glob("mcp-*")) and not list(runs.glob("*/reservation.json"))
        assert len(list(runs.glob("*/spec.json"))) == len(expected) - 1
        print(project, "PASS quota stopped before worker creation")
        continue
    report, = runs.glob("*/sweep.json")
    meta = json.loads(report.read_bytes())
    parent = json.loads(report.with_name("status.json").read_bytes())
    rows = table(report.with_suffix(".csv"))
    marker = b"// changed during preparation\n" if lane == "preparechange" else b"// changed after dispatch\n"
    for summary in meta["rows"]:
        # Older projects predate receipts. New runs require them in check-grid.py.
        if "failure_record" not in summary:
            continue
        receipt = summary["failure_record"]
        folder = runs / summary["run_id"]
        reserved = (folder / "reservation.json").read_bytes()
        if lane in ("preparechange", "linkchange"):
            reserved = reserved.removesuffix(marker)
        reservation = json.loads(reserved)
        status = json.loads((folder / "status.json").read_bytes())
        result = json.loads((folder / "results.json").read_bytes())
        assert summary["status"] == status["status"] in ("failed", "cancelled")
        assert receipt["run_id"] == result["run_id"] == status["id"] == folder.name
        assert receipt["attempt_id"] == reservation["attempt_id"]
        assert receipt["elapsed_s"] == status["elapsed_s"] == summary["elapsed_s"]
        assert receipt["reason"] == meta["error"]
        assert receipt["status_sha256"] == digest(folder / "status.json")
        assert receipt["results_sha256"] == digest(folder / "results.json")
    ledger = table(runs / "ledger.csv") if (runs / "ledger.csv").exists() else []
    assert parent["elapsed_s"] == 0 and parent["run_kind"] == "sweep"
    if lane.startswith("retry"):
        # These fault fixtures keep the first failure outside
        # the final CSV, but both charges must survive server shutdown.
        success = lane in ("retry", "retryfollow")
        replaced = success or lane in ("retrytwice", "retrylate")
        count = int(replaced) + int(lane == "retryfollow")
        stopped = lane in ("retrystop", "retrysilentstop")
        assert len(rows) == len(meta["rows"]) == meta["completed"] == count
        assert len(ledger) == len(list(runs.glob("*/reservation.json"))) == 1 + count
        assert parent["status"] == ("ok" if success else "cancelled" if stopped else "partial")
        receipt = meta["rows"][0]["replaces"] if replaced else meta["pending_failure"]
        assert receipt["attempt_id"] == "0.a1" and receipt["run_id"] == ledger[0]["run_id"]
        assert receipt["reason"] == ("silent_timeout" if lane == "retrysilentstop" else "worker_exit") + " during solve"
        frozen = report.with_name("spec.json")
        spec = json.loads(frozen.read_bytes())
        assert spec["spec"]["retry_once"] and digest(frozen) == meta["spec_sha256"]
        if lane == "retrybudget":
            assert meta["error"] == "hard_deadline during restart"
            assert 3 <= receipt["elapsed_s"] <= 4
        elif not replaced:
            assert meta["error"] == ("stopped during restart" if stopped else "Sweep retry evidence changed")
        if lane == "retryengine":
            assert digest(project / Path(sys.argv[1]).name) != engine
        first = runs / receipt["run_id"]
        for i, entry in enumerate(ledger):
            folder = runs / entry["run_id"]
            status = json.loads((folder / "status.json").read_bytes())
            link = json.loads((folder / "reservation.json").read_bytes())
            dispatch = json.loads((folder / "dispatch.json").read_bytes())
            assert entry["status"] == status["status"] == ("ok" if i and success else "failed")
            assert status["id"] == dispatch["run_id"] == link["run_id"] == folder.name
            assert status["engine_build"] == dispatch["engine_build"] == entry["engine_build"] == engine
            assert link["spec_sha256"] == digest(frozen) and link["sweep_id"] == report.parent.name
            assert link["point"] == int(i == 2)
            assert link["attempt_id"] == ("1.a1" if i == 2 else f"0.a{i+1}")
            assert dispatch["source_closure"] == "generated_plate_v1"
            assert dispatch["reservation_sha256"] == digest(folder / "reservation.json")
            assert dispatch["datafile_sha256"] == digest(folder / "model.fe") == digest(first / "model.fe")
            assert dispatch["commands_sha256"] == link["commands_sha256"] == dispatch["step_sha256"]
            assert (digest(folder / "run.cmd") != link["commands_sha256"]) == (lane == "retrycmd")
            audit_plate(spec, folder, link)
            if not i:
                assert status["elapsed_s"] == receipt["elapsed_s"] > 0
                for key in ("status", "results"):
                    data = (folder / (key + ".json")).read_bytes()
                    if lane == "retry" + key or (lane == "retrylate" and key == "results"):
                        assert data.endswith(b" ")
                        data = data[:-1]
                    assert hashlib.sha256(data).hexdigest() == receipt[key + "_sha256"]
            else:
                summary = meta["rows"][i-1]
                assert summary["run_id"] == rows[i-1]["run_id"] == folder.name != first.name
                if i == 2:
                    assert "replaces" not in link and "replaces" not in summary
                    assert link["values"] == {"rr": "2"} and rows[1]["rr"] == "2"
                    assert status["elapsed_s"] == summary["elapsed_s"] > 0
                    assert summary["dispatch_sha256"] == digest(folder / "dispatch.json")
                    continue
                assert summary["status"] == rows[0]["status"] == entry["status"]
                assert link["replaces"] == receipt and status["elapsed_s"] == summary["elapsed_s"] > 0
                assert summary["dispatch_sha256"] == digest(folder / "dispatch.json")
                assert digest(folder / "run.cmd") == digest(first / "run.cmd")
        print(project, "PASS restart receipts, charges and final rows", len(ledger), len(rows))
        continue
    assert len(rows) == len(ledger) == len(meta["rows"]) == meta["completed"]
    assert len(set(row["run_id"] for row in rows)) == len(rows)
    points = list(runs.glob("[0-9]*/run.cmd"))
    mutation = {"dispatchchange": "dispatch.json", "changed": "run.cmd", "specchange": "spec.json",
                "modelchange": "model.fe", "linkchange": "reservation.json",
                "preparechange": "reservation.json"}.get(lane)
    if mutation:
        target = (report if lane == "specchange" else points[0]).with_name(mutation)
        assert target.read_bytes().endswith(marker)
    if "spec_sha256" in meta:
        frozen = report.with_name("spec.json")
        assert (digest(frozen) != meta["spec_sha256"]) == (lane == "specchange")
        spec = json.loads(frozen.read_bytes().removesuffix(marker))
        assert spec["sweep_id"] == report.parent.name and spec["design_sha256"] == meta["design_sha256"]
        assert len(list(runs.glob("*/reservation.json"))) == len(points)
        for command in points:
            link = json.loads(command.with_name("reservation.json").read_bytes().removesuffix(marker))
            assert link["spec_sha256"] == meta["spec_sha256"] and link["sweep_id"] == report.parent.name
            assert link["run_id"] == command.parent.name and link["attempt_id"] == f'{link["point"]}.a1'
            if rows:
                entry = ledger[link["point"]]
                assert entry["run_id"] == link["run_id"] and entry["design_sha256"] == link["design_sha256"]
                assert json.loads(entry["params"]) == link["values"]
            prelaunch = lane == "preparechange" and meta["error"] == "Sweep inputs changed before launch"
            if prelaunch:
                assert not command.read_bytes() and not command.with_name("transcript.txt").read_bytes()
            assert (link["commands_sha256"] != digest(command)) == (prelaunch or lane in ("changed", "preparestop"))
    if mutation:
        assert parent["status"] == "partial" and len(points) == len(rows) == meta["failed"] == 1
        status = json.loads(points[0].with_name("status.json").read_bytes())
        assert status["status"] == ledger[0]["status"] == rows[0]["status"] == "failed"
        assert status["elapsed_s"] > 0 and not rows[0]["energy"] and not ledger[0]["energy"]
        early = lane == "dispatchchange" and meta["error"] == "Cannot verify dispatch.json"
        if early:
            assert b"run.cmd" not in target.with_name("transcript.txt").read_bytes()
        assert (early or "inputs changed" in meta["error"]) and "spec_sha256" in meta
        print(project, "PASS altered", mutation, "failed and charged once")
        continue
    if lane in ("applychange", "dispatchdeny", "priorchange", "priorcharge"):
        assert parent["status"] == "partial" and meta["failed"] == 1
        assert len(points) == len(rows) == (2 if lane.startswith("prior") else 1)
        row, entry, summary = rows[-1], ledger[-1], meta["rows"][-1]
        folder = runs / row["run_id"]
        status = json.loads((folder / "status.json").read_bytes())
        assert status["id"] == summary["run_id"] == row["run_id"] == entry["run_id"]
        assert status["status"] == summary["status"] == row["status"] == entry["status"] == "failed"
        assert not row["energy"] and not entry["energy"] and not summary["inputs_verified"]
        assert status["elapsed_s"] == summary["elapsed_s"] > 0
        assert status["engine_build"] == engine
        if lane.startswith("prior"):
            dispatch = json.loads((folder / "dispatch.json").read_bytes())
            assert summary["dispatch_sha256"] == digest(folder / "dispatch.json")
            assert dispatch["predecessor"] == rows[0]["run_id"] == ledger[0]["run_id"]
            assert rows[0]["status"] == ledger[0]["status"] == "ok"
            previous = runs / rows[0]["run_id"]
            changed = {name for name, expected in dispatch["predecessor_sha256"].items()
                       if digest(previous / name) != expected}
            if lane == "priorcharge":
                assert changed == {"status.json"}
                assert json.loads((previous / "status.json").read_bytes())["elapsed_s"] == 0
                assert meta["rows"][0]["elapsed_s"] > 0
            else:
                assert changed == {"results.json"}
            assert "inputs changed" in meta["error"]
        else:
            assert "solve" not in [s["stage"] for s in summary["stage_log"]]
            if lane == "applychange":
                applied, = runs.glob("mcp-*/model.fe")
                assert (folder / "model.fe").read_bytes() == applied.read_bytes() + marker
                assert not (folder / "dispatch.json").exists()
            else:
                assert (folder / "dispatch.json").is_dir() and meta["error"] == "overwrite"
        print(project, "PASS rejected altered input or denied storage, one failed charge")
        continue
    if not rows:
        assert meta["error"] and parent["status"] == "partial" and len(points) == 1
        assert json.loads(points[0].with_name("status.json").read_bytes())["status"] == "interrupted"
        print(project, "PASS no accepted row after denied publication")
        continue
    assert len(points) == len(rows)
    fault = {"exit": "worker_exit", "hard": "hard_deadline", "silent": "silent_timeout"}.get(lane)
    if fault:
        assert len(rows) == meta["failed"] == 1 and not rows[0]["energy"]
        assert parent["status"] == ("cancelled" if meta["cancelled"] else "partial")
        assert rows[0]["status"] == ("cancelled" if meta["cancelled"] else "failed")
        assert meta["rows"][0]["watch_error"] == meta["error"] == fault + " during solve"
    elif meta["cancelled"]:
        assert parent["status"] == "cancelled"
        assert len(rows) == 1
        if lane == "latestop":
            assert rows[0]["status"] == "ok" and math.isfinite(float(rows[0]["energy"]))
        else:
            assert rows[0]["status"] == "cancelled" and not rows[0]["energy"]
    else:
        assert parent["status"] == "ok" and meta["points"] == len(rows)
        assert all(row["status"] == "ok" for row in rows)
    axes = meta["spec"]["parameters"]
    combine = zip if meta["spec"].get("combine") == "zip" else product
    tuples = combine(*(axis["values"] for axis in axes))
    parameters = meta["spec"].get("design", {}).get("parameters", [])
    static = {p["name"] for p in parameters if p.get("runtime") is False}
    history = ""
    for index, (row, entry, summary) in enumerate(zip(rows, ledger, meta["rows"])):
        assert summary["point"] == index
        folder = runs / row["run_id"]
        status = json.loads((folder / "status.json").read_bytes())
        assert status["id"] == entry["run_id"] == summary["run_id"] == row["run_id"]
        assert status["status"] == entry["status"] == summary["status"] == row["status"]
        assert entry["energy"] == row["energy"]
        if "spec_sha256" in meta:
            link = json.loads((folder / "reservation.json").read_bytes())
            assert link["point"] == index
            assert link["design_sha256"] == status["design_sha256"]
            assert spec["command"] == status["schedule"]
            # Verify the previous accepted row and its bytes before trusting a warm link.
            # These records describe command replay, not a restartable checkpoint.
            if index and meta["spec"]["start"] == "warm":
                previous = rows[index - 1]
                assert link["predecessor"] == previous["run_id"] and previous["status"] == "ok"
                assert digest(folder / "model.fe") == digest(runs / previous["run_id"] / "model.fe")
            else:
                assert "predecessor" not in link
            if row["status"] == "ok":
                provenance = json.loads((folder / "results.json").read_bytes())["provenance"]
                assert provenance["engine_build"] == engine
                assert provenance["design_sha256"] == link["design_sha256"]
                assert provenance["datafile_sha256"] == digest(folder / "model.fe")
                assert provenance["commands_sha256"] == link["commands_sha256"]
        assert entry["engine_build"] == status["engine_build"] == ("" if lane == "preparestop" else engine)
        assert status["elapsed_s"] >= 0
        if fault and summary.get("dispatch_sha256"):
            result = json.loads((folder / "results.json").read_bytes())
            assert result["run_id"] == row["run_id"]
            assert result["error"] == summary["watch_error"]
            assert result["engine_energy"] is None and not result["converged"]
            assert result["provenance"]["commands_sha256"] == digest(folder / "run.cmd")
            assert status["run_kind"] == entry["kind"] == "sweep_point"
            assert link["attempt_id"] == f"{index}.a1"
            charge = status["elapsed_s"]
            assert type(charge) in (int, float) and math.isfinite(charge) and charge > 0
            assert charge == summary["elapsed_s"], "failed attempt charge changed"
            assert [s["stage"] for s in summary["stage_log"]][-2:] == ["solve", "cleanup"]
        if "stage_log" in summary:
            times = [s["elapsed_s"] for s in summary["stage_log"]]
            assert times == sorted(times) and 0 <= times[0] <= times[-1]
            assert times[-1] <= summary["elapsed_s"] == status["elapsed_s"]
            assert 0 <= summary["last_activity_s"] <= times[-1]
            assert summary["stage_log"][-1]["stage"] == "cleanup"
        commands = (folder / "run.cmd").read_text(encoding="utf-8")
        if summary.get("dispatch_sha256"):
            dispatch = json.loads((folder / "dispatch.json").read_bytes())
            assert summary["inputs_verified"] and summary["dispatch_sha256"] == digest(folder / "dispatch.json")
            assert dispatch["run_id"] == row["run_id"] and dispatch["engine_build"] == engine
            assert dispatch["reservation_sha256"] == digest(folder / "reservation.json")
            assert dispatch["commands_sha256"] == digest(folder / "run.cmd")
            assert dispatch["datafile_sha256"] == digest(folder / "model.fe")
            if dispatch.get("source_closure") == "generated_plate_v1":
                audit_plate(spec, folder, link)
            assert dispatch["schedule_sha256"] == hashlib.sha256(status["schedule"].encode()).hexdigest()
            assert dispatch["step_sha256"] == hashlib.sha256(commands[len(history):].encode()).hexdigest()
            assert dispatch.get("predecessor") == link.get("predecessor")
            if "predecessor" in link:
                hashes = dispatch["predecessor_sha256"]
                assert set(hashes) == {"model.fe", "run.cmd", "results.json", "dispatch.json",
                                       "status.json", "reservation.json"}
                for name, expected in hashes.items():
                    assert digest(runs / link["predecessor"] / name) == expected
        elif "dispatch_sha256" in summary:
            assert lane == "preparestop" and not summary["inputs_verified"]
        if lane == "preparestop":
            assert not commands and not (folder / "model.fe").read_bytes()
            assert summary["watch_error"] == "stopped during prepare"
            assert not entry["energy"] and entry["status"] == "cancelled"
            for name in ("model.fe", "run.cmd", "results.json", "transcript.txt"):
                assert digest(folder / name) == status[name + "_sha256"]
            continue
        if lane in ("cleanupstop", "latestop"):
            assert len(ledger) == len(list(runs.glob("*/reservation.json"))) == 1
            assert status["elapsed_s"] == summary["elapsed_s"] > 0
            assert link["attempt_id"] == "0.a1"
            result = json.loads((folder / "results.json").read_bytes())
            assert result["run_id"] == row["run_id"]
            if lane == "cleanupstop":
                assert summary["watch_error"] == result["error"] == "stopped during cleanup"
                assert result["engine_energy"] is None and not result["converged"]
            else:
                assert float(result["engine_energy"]) == float(entry["energy"]) == float(row["energy"])
        assert commands.startswith(history)
        step = commands[len(history):].splitlines()
        values = next(tuples)
        assignments = []
        for axis, value in zip(axes, values):
            name = axis["name"]
            assert row[name] == format(value, ".17g")
            if name not in static:
                assignments.append(f"{name} := {row[name]};")
        assert step[:len(assignments)] == assignments
        assert step[len(assignments)] == entry["schedule"] == status["schedule"]
        assert len(step) == len(assignments) + 2 and "EVOLVER_REPLAY_ENERGY" in step[-1]
        if meta["spec"]["start"] == "warm":
            history = commands
        for name, value in json.loads(entry["params"]).items():
            assert row[name] == value
        for name in ("model.fe", "run.cmd", "results.json", "transcript.txt"):
            assert digest(folder / name) == status[name + "_sha256"], folder / name
        for name, expected in status["artifacts_sha256"].items():
            assert digest(folder / name) == expected, folder / name
    print(project, "PASS", len(rows), "unique rows, ledger, status and artifact hashes")
