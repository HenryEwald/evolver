"""Run from a disposable directory with server, engine and template paths."""
import csv
import os
from base64 import b64decode
from hashlib import sha256
import json
from itertools import product
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

host, engine, template = (Path(p).resolve(strict=True) for p in sys.argv[1:4])
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
model = template.read_text(encoding="utf-8")
design = json.JSONDecoder().raw_decode(model.split("/* evolver-design 1")[-1].lstrip())[0]
design["parameters"].append(dict(id="sweep-r", name="rr", expression="1", runtime=True))
def verify_link(command, dispatched=True):
    reservation = json.loads(command.with_name("reservation.json").read_bytes())
    frozen = command.parents[1] / reservation["sweep_id"] / "spec.json"
    assert sha256(frozen.read_bytes()).hexdigest() == reservation["spec_sha256"]
    assert json.loads(frozen.read_bytes())["spec"]["design"]["parameters"]
    assert command.parent.name == reservation["run_id"]
    if not dispatched:
        assert command.read_bytes() == b"" and reservation["commands_sha256"] != sha256(b"").hexdigest()
    else:
        assert sha256(command.read_bytes()).hexdigest() == reservation["commands_sha256"]
    assert reservation["attempt_id"] == f'{reservation["point"]}.a1'
    return reservation


def interrupt(server, project, command_file, lane):
    server.kill()
    server.wait(timeout=10)
    command = command_file.read_bytes()
    records = list(project.glob("runs/[0-9]*/status.json"))
    assert len(records) == 2 and not list(project.glob("runs/*/sweep.json"))
    kinds = set()
    point = command_file.parent
    result = point / "results.json"
    saved = result.read_bytes() if result.exists() else None
    assert (saved is None) == (lane == "interrupt")
    assert list(project.glob("runs/*/reservation.json")) == [point / "reservation.json"]
    for path in records:
        before = path.read_bytes()
        status = json.loads(before)
        kinds.add(status["run_kind"])
        if path.parent == point and lane == "restartkill":
            assert status["status"] == "failed"
            terminal = before
            continue
        assert status["owner"]["pid"] == server.pid
        assert status["status"] in ("queued", "running")
        recover = [host, "--project", project, "--recover-run", path.parent.name,
                   "--reason", "Disposable sweep interruption test"]
        subprocess.run(recover, check=True, capture_output=True, timeout=10)
        after = path.read_bytes()
        assert json.loads(after)["status"] == "interrupted"
        assert path.with_name("status.original.json").read_bytes() == before
        repeat = subprocess.run(recover, capture_output=True, timeout=10)
        assert repeat.returncode and path.read_bytes() == after
    assert kinds == {"sweep", "sweep_point"}
    if saved is not None:
        assert result.read_bytes() == saved
    if lane == "restartkill":
        assert (point / "status.json").read_bytes() == terminal
        assert not (point / "status.original.json").exists()
    assert command_file.read_bytes() == command
    print("PASS", lane, "originals preserved, no duplicate recovery")


for lane in sys.argv[4:] or ("cold", "warm", "deny", "stop"):
    scenario = lane
    if scenario == "duplicate":
        lane = "retryfollow"
    mutations = {"dispatchchange": "dispatch.json", "changed": "run.cmd", "modelchange": "model.fe",
                 "specchange": "spec.json", "linkchange": "reservation.json", "preparechange": "reservation.json"}
    restart = lane in ("successkill", "retrybudget", "publishkill", "restartkill", "retryfollow", "retry", "retrystop", "retryresults", "retrystatus", "retrycmd", "retryengine", "retrysilentstop", "retrylate", "retrytwice")
    assert restart or lane in mutations or lane in ("applychange", "priorchange", "dispatchdeny", "priorcharge", "badwatch", "preparestop", "cleanupstop", "latestop", "exit", "silent", "hard", "active", "cold", "warm", "warmreport", "deny", "stop", "five", "interrupt", "specquota", "pointquota", "session", "mixed")
    limit = {"specquota": 1024, "pointquota": 6400}.get(lane)
    options = ["--disk-gb", str(limit / 2**30)] if limit else []
    if lane in ("hard", "retrybudget"):
        options = ["--job-hours", str(4 / 3600)]
    project = Path(tempfile.mkdtemp(prefix=scenario + "-", dir=Path.cwd()))
    print(project, flush=True)
    engine = Path(sys.argv[2]).resolve(strict=True)
    if lane == "retryengine":
        import shutil
        engine = Path(shutil.copy2(engine, project))
    with subprocess.Popen([host, "--mode", "headless", "--engine", engine,
                           "--project", project, *options,
                           "--toolsets", "core,design,jobs"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8",
                           env=dict(os.environ, FIT_STOP=lane.removesuffix("stop"),
                                    FIT_REPEAT=str(project / "repeat.log") if scenario == "duplicate" else "")) as server:
        # Second warm solve refines the already refined model. Give the
        # outer test client headroom without changing worker deadlines.
        waits = 20 if lane == "warm" else 8
        timer = threading.Timer(20 * (waits + 1), server.kill)
        timer.start()
        try:
            def request(index, method, params):
                packet = dict(jsonrpc="2.0", method=method, params=params)
                if index:
                    packet["id"] = index
                print(json.dumps(packet), file=server.stdin, flush=True)
                if index:
                    for line in server.stdout:
                        reply = json.loads(line)
                        if reply.get("id") == index:
                            assert "result" in reply, reply
                            return reply["result"]
                    raise RuntimeError("Host exited before reply")

            request(1, "initialize", dict(protocolVersion="2025-11-25", capabilities={},
                                           clientInfo=dict(name="grid-test", version="1")))
            request(None, "notifications/initialized", {})
            spec = dict(design=design, parameters=[dict(name="rr", values=[1, 2])],
                        start="warm" if lane in ("warm", "warmreport", "priorchange", "priorcharge") else "cold")
            if lane in ("hard", "stop", "cleanupstop", "latestop", "deny", "dispatchdeny"):
                spec["retry_once"] = True
            if restart:
                spec["retry_once"] = True
                if lane != "retryfollow":
                    spec["parameters"][0]["values"] = [1]
            if lane == "session":
                prefix, embedded = model.split("/* evolver-design 1")
                _, end = json.JSONDecoder().raw_decode(embedded.lstrip())
                source = prefix + "/* evolver-design 1\n" + json.dumps(design) + embedded.lstrip()[end:]
                (project / "input.fe").write_text(source + "\n// session-grid-marker\n", encoding="utf-8")
                opened = request(19, "tools/call", dict(name="session_open", arguments=dict(design="input.fe")))
                assert not opened.get("isError"), opened
                del spec["design"]
                spec.update(session=opened["structuredContent"]["session"], schedule="fluid_report")
            if lane == "mixed":
                mixed = dict(design, parameters=design["parameters"] + [
                    dict(id="sweep-static", name="static_axis", expression="1", runtime=False)])
                spec.update(design=mixed, combine="zip", schedule="fluid_report",
                            parameters=[dict(name="rr", values=[1, 2]),
                                        dict(name="static_axis", values=[0.1, 0.2])])
            if lane == "five":
                names = ["grid_axis_" + str(i) for i in range(5)]
                axes = [[10*i + 1, 10*i + 2] for i in range(5)]
                grid = dict(design, parameters=design["parameters"] + [
                    dict(id=name, name=name, expression="1", runtime=True) for name in names])
                spec = dict(design=grid, start="cold", schedule="fluid_report",
                            parameters=[dict(name=n, values=v) for n, v in zip(names, axes)])
            if lane == "badwatch":
                rejected = request(17, "tools/call", dict(name="sweep_run",
                                   arguments=dict(spec, start="warm", retry_once=True)))
                assert rejected.get("isError") and "Retry requires cold" in json.dumps(rejected), rejected
                for value in (0, -1, "2", False):
                    rejected = request(18, "tools/call", dict(name="sweep_run",
                                       arguments=dict(spec, silence_s=value)))
                    assert rejected.get("isError") and "silence_s" in json.dumps(rejected), rejected
                server.stdin.close()
                assert server.wait(timeout=10) == 0
                assert not list(project.glob("runs/*/status.json"))
                print("PASS invalid silence limits refused before allocation")
                continue
            if lane in ("successkill", "cleanupstop", "latestop", "warmreport", "priorchange", "priorcharge"):
                spec["schedule"] = "fluid_report"
            if lane in ("silent", "active", "hard", "retrysilentstop"):
                spec["silence_s"] = 2
            result = request(2, "tools/call", dict(name="sweep_run", arguments=dict(spec, parallel=1)))
            assert not result.get("isError"), result
            job = result["structuredContent"]["id"]
            queued = time.monotonic()
            if lane in ("preparestop", "cleanupstop", "latestop"):
                stage = lane.removesuffix("stop")
                deadline = time.monotonic() + 30
                while True:
                    info = request(30, "tools/call", dict(name="job_status", arguments=dict(id=job)))
                    state = info["structuredContent"]
                    assert not state["ready"] and time.monotonic() < deadline, state
                    if state["message"] == "Barrier " + stage:
                        break
                    if stage == "prepare" and state["message"] == "Point 1: prepare":
                        break
                    if not state["message"].endswith(("report", "query")):
                        time.sleep(0.003)
                cancel = request(31, "tools/call", dict(name="job_cancel", arguments=dict(id=job)))
                assert cancel["structuredContent"]["requested"], cancel
            elif lane == "dispatchdeny":
                deadline = time.monotonic() + 10
                while not (reservation := next(project.glob("runs/[0-9]*/reservation.json"), None)):
                    assert time.monotonic() < deadline
                    time.sleep(0.005)
                target = reservation.with_name("dispatch.json")
                target.mkdir()
            elif lane in ("applychange", "priorchange", "priorcharge", "dispatchchange"):
                deadline = time.monotonic() + 15
                while True:
                    assert time.monotonic() < deadline
                    if lane == "applychange":
                        target = next(project.glob("runs/[0-9]*/model.fe"), None)
                        if target:
                            assert not target.with_name("run.cmd").exists()
                            break
                    else:
                        files = list(project.glob("runs/[0-9]*/dispatch.json"))
                        if len(files) == (2 if lane.startswith("prior") else 1):
                            if lane == "dispatchchange":
                                target = files[0]
                            else:
                                target, = project.glob("runs/[0-9]*/results.json")
                                if lane == "priorcharge":
                                    target = target.with_name("status.json")
                            break
                    time.sleep(0.001)
                if lane == "priorcharge":
                    previous = json.loads(target.read_bytes())
                    assert previous["status"] == "ok" and previous["elapsed_s"] > 0
                    previous["elapsed_s"] = 0
                    target.write_text(json.dumps(previous), encoding="utf-8")
                else:
                    with target.open("ab") as stream:
                        stream.write(b"// changed after dispatch\n")
            elif lane == "preparechange":
                deadline = time.monotonic() + 10
                while not (target := next(project.glob("runs/[0-9]*/reservation.json"), None)):
                    assert time.monotonic() < deadline
                    time.sleep(0.005)
                assert not target.with_name("run.cmd").exists()
                with target.open("ab") as stream:
                    stream.write(b"// changed during preparation\n")
            elif restart or lane in mutations or lane in ("deny", "stop", "interrupt", "silent", "exit"):
                deadline = time.monotonic() + 10
                while not (command_file := next(project.glob("runs/[0-9]*/run.cmd"), None)):
                    assert time.monotonic() < deadline
                    time.sleep(0.005)
                assert verify_link(command_file)["values"] == {"rr": "1"}
                if lane == "interrupt":
                    # Terminate only our disposable child after the command
                    # artifact exists and before the first point settles.
                    command = command_file.read_bytes()
                    assert b"rr := 1;" in command
                    interrupt(server, project, command_file, lane)
                    continue
                if lane in mutations:
                    target = command_file.with_name(mutations[lane])
                    if lane == "specchange":
                        target, = project.glob("runs/[0-9]*/spec.json")
                    with target.open("ab") as stream:
                        stream.write(b"// changed after dispatch\n")
                elif restart or lane in ("silent", "exit", "deny"):
                    import psutil
                    # Publication precedes dispatch. Only fault an active solve.
                    while not any(b"/run.cmd" in f.read_bytes()
                                  for f in project.glob("runs/mcp-*/transcript.txt")):
                        assert time.monotonic() < deadline
                        time.sleep(0.005)
                    child, = [p for p in psutil.Process(server.pid).children()
                              if Path(p.exe()).samefile(engine)]
                    if lane == "retrybudget":
                        # Exit with time for teardown but too little for another launch.
                        time.sleep(max(0, queued + 3.1 - time.monotonic()))
                    if lane == "deny":
                        command_file.with_name("results.json").mkdir()
                    if lane == "successkill":
                        # Let the owned worker return a real result.
                        child.wait(timeout=10)
                    elif lane in ("silent", "retrysilentstop"):
                        child.suspend()
                    else:
                        child.kill()
                    if restart:
                        folder = command_file.parent
                        if lane in ("publishkill", "successkill"):
                            result = folder / "results.json"
                            while not result.exists():
                                assert time.monotonic() < deadline
                            interrupt(server, project, command_file, lane)
                            continue
                        while True:
                            info = request(30, "tools/call", dict(name="job_status", arguments=dict(id=job)))
                            state = info["structuredContent"]
                            assert not state["ready"] and time.monotonic() < deadline, state
                            if state["message"].startswith("Restart pending"):
                                break
                            time.sleep(0.005)
                        if lane == "restartkill":
                            interrupt(server, project, command_file, lane)
                            continue
                        original = {name: (folder / name).read_bytes() for name in
                                    ("results.json", "status.json", "run.cmd", "model.fe", "reservation.json", "dispatch.json")}
                        if lane in ("retrystop", "retrysilentstop"):
                            cancel = request(20, "tools/call", dict(name="job_cancel", arguments=dict(id=job)))
                            assert cancel["structuredContent"]["requested"], cancel
                        elif lane == "retryengine":
                            with engine.open("ab") as stream:
                                stream.write(b"changed")
                        elif lane in ("retrytwice", "retrylate"):
                            while sum(b"/run.cmd" in f.read_bytes() for f in project.glob("runs/mcp-*/transcript.txt")) < 2:
                                assert time.monotonic() < deadline
                                time.sleep(0.005)
                            second, = [p for p in psutil.Process(server.pid).children() if Path(p.exe()).samefile(engine)]
                            assert second.pid != child.pid
                            if lane == "retrylate":
                                (folder / "results.json").write_bytes(original["results.json"] + b" ")
                            else:
                                second.kill()
                        elif lane not in ("retry", "retryfollow", "retrybudget"):
                            name = dict(retryresults="results.json", retrystatus="status.json", retrycmd="run.cmd")[lane]
                            time.sleep(0.2)
                            (folder / name).write_bytes(original[name] + b" ")
                else:
                    cancel = request(20, "tools/call", dict(name="job_cancel", arguments=dict(id=job)))
                    assert cancel["structuredContent"]["requested"], cancel
            for index in range(3, 3 + waits):
                done = request(index, "tools/call", dict(name="job_wait", arguments=dict(id=job, timeout_s=20)))
                if done["structuredContent"]["state"] not in ("queued", "running"):
                    break
            else:
                raise TimeoutError(done)
            server.stdin.close()
            assert server.wait(timeout=10) == 0
        finally:
            timer.cancel()
            if server.poll() is None:
                server.kill()
    if scenario == "duplicate":
        assert (project / "repeat.log").read_bytes() == b"xxx"
    if limit:
        assert "over_budget" in json.dumps(done), done
        assert not list(project.rglob("model.fe")) and not list(project.rglob("run.cmd"))
        assert not list(project.rglob("reservation.json"))
        assert len(list(project.glob("runs/[0-9]*/status.json"))) == (2 if lane == "pointquota" else 1)
        assert bool(list(project.rglob("spec.json"))) == (lane == "pointquota")
        print("PASS", lane, "no worker artifacts")
        continue
    report, = project.glob("runs/*/sweep.json")
    meta = json.loads(report.read_bytes())
    if restart:
        links = list(project.glob("runs/*/reservation.json"))
        with report.with_suffix(".csv").open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        if lane in ("retry", "retryfollow", "retrytwice", "retrylate"):
            count = 2 if lane == "retryfollow" else 1
            assert len(links) == count + 1 and len(rows) == len(meta["rows"]) == count, meta
            row = meta["rows"][0]
            if count == 2:
                successor = meta["rows"][1]
                assert successor["point"] == 1 and successor["status"] == "ok" and "replaces" not in successor
                assert rows[1]["run_id"] == successor["run_id"] and rows[1]["rr"] == "2"
            assert row["status"] == ("ok" if lane in ("retry", "retryfollow") else "failed"), meta
            second = folder.parent / row["run_id"]
            link = json.loads((second / "reservation.json").read_bytes())
            assert link["attempt_id"] == "0.a2" and rows[0]["run_id"] == second.name
            receipt = row["replaces"]
            assert receipt == link["replaces"] and row["elapsed_s"] > 0
            for name, data in original.items():
                if lane == "retrylate" and name == "results.json":
                    assert meta["error"] == "Sweep inputs changed before publication"
                    data += b" "
                assert (folder / name).read_bytes() == data
            for name in ("run.cmd", "model.fe"):
                assert (second / name).read_bytes() == original[name]
        else:
            assert len(links) == 1 and not rows and not meta["rows"], meta
            if lane == "retrybudget":
                assert meta["error"] == "hard_deadline during restart", meta
                assert done["structuredContent"]["confirmation_kind"] == "over_budget"
                assert 3 <= meta["pending_failure"]["elapsed_s"] <= 4
            else:
                assert meta["error"] == ("stopped during restart" if lane in ("retrystop", "retrysilentstop") else "Sweep retry evidence changed"), meta
            receipt = meta["pending_failure"]
        assert receipt["run_id"] == folder.name and receipt["attempt_id"] == "0.a1"
        assert receipt["elapsed_s"] == json.loads(original["status.json"])["elapsed_s"] > 0
        for key in ("status", "results"):
            assert receipt[key + "_sha256"] == sha256(original[key + ".json"]).hexdigest()
        print("PASS", lane, len(links), "attempts", len(rows), "rows")
        continue
    for summary in meta["rows"]:
        if summary["status"] == "ok":
            assert "failure_record" not in summary
            continue
        folder = report.parent.parent / summary["run_id"]
        reserved = (folder / "reservation.json").read_bytes()
        if lane in ("preparechange", "linkchange"):
            assert folder == target.parent
            reserved = reserved.removesuffix(b"// changed during preparation\n" if lane == "preparechange"
                                             else b"// changed after dispatch\n")
        reservation = json.loads(reserved)
        status = json.loads((folder / "status.json").read_bytes())
        assert summary["failure_record"] == dict(
            run_id=status["id"], attempt_id=reservation["attempt_id"],
            reason=meta["error"], elapsed_s=status["elapsed_s"],
            status_sha256=sha256((folder / "status.json").read_bytes()).hexdigest(),
            results_sha256=sha256((folder / "results.json").read_bytes()).hexdigest())
    with report.with_suffix(".csv").open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    assert (meta["spec_sha256"] != sha256(report.with_name("spec.json").read_bytes()).hexdigest()) == (lane == "specchange")
    if lane == "session":
        frozen = json.loads(report.with_name("spec.json").read_bytes())
        assert "session" not in frozen["spec"] and frozen["spec"]["design"]["parameters"][-1]["name"] == "rr"
        assert b"session-grid-marker" in b64decode(frozen["user_text_base64"])
    if lane in ("dispatchdeny", "applychange", "priorchange", "priorcharge"):
        assert len(rows) == (2 if lane.startswith("prior") else 1)
        assert rows[-1]["status"] == "failed" and not rows[-1]["energy"]
        assert not meta["rows"][-1]["inputs_verified"]
        folder = project / "runs" / rows[-1]["run_id"]
        status = json.loads((folder / "status.json").read_bytes())
        assert status["elapsed_s"] == meta["rows"][-1]["elapsed_s"] > 0
        assert status["status"] == "failed" and len(rows) == len(list(project.glob("runs/*/reservation.json")))
        if lane == "dispatchdeny":
            assert target.is_dir() and meta["error"] == "overwrite"
            assert len(meta["rows"][-1]["dispatch_sha256"]) == 64
            assert "solve" not in [s["stage"] for s in meta["rows"][-1]["stage_log"]]
            assert b"run.cmd" not in (folder / "transcript.txt").read_bytes()
            print("PASS denied dispatch write", meta["error"])
            continue
        if lane == "priorcharge":
            assert json.loads(target.read_bytes())["elapsed_s"] == 0 < meta["rows"][0]["elapsed_s"]
        else:
            assert target.read_bytes().endswith(b"// changed after dispatch\n")
        if lane == "applychange":
            assert "applied source mismatch" in meta["error"] and not target.with_name("dispatch.json").exists()
        else:
            assert "inputs changed" in meta["error"] and rows[0]["status"] == "ok"
            assert target.parent.name == rows[0]["run_id"]
        print("PASS", lane, meta["error"])
        continue
    if lane in mutations:
        # The polling writer can win the race with persist's first readback.
        early = lane == "dispatchchange" and meta["error"] == "Cannot verify dispatch.json"
        assert (early or "inputs changed" in meta["error"]) and len(rows) == 1, (meta["error"], done)
        if early:
            assert b"run.cmd" not in target.with_name("transcript.txt").read_bytes()
        assert rows[0]["status"] == "failed" and not rows[0]["energy"]
        if lane == "preparechange":
            assert meta["error"] in ("Sweep inputs changed before launch", "Sweep inputs changed before dispatch")
            assert target.read_bytes().endswith(b"// changed during preparation\n")
            assert b"run.cmd" not in target.with_name("transcript.txt").read_bytes()
        else:
            assert target.read_bytes().endswith(b"// changed after dispatch\n")
        assert len(list(project.rglob("reservation.json"))) == 1
        print("PASS changed", mutations[lane], "preserved, no acceptance or successor")
        continue
    for row in rows:
        link = verify_link(project / "runs" / row["run_id"] / "run.cmd", lane != "preparestop")
        assert link["sweep_id"] == report.parent.name
        if lane in ("cold", "exit", "mixed", "session", "warmreport"):
            dispatch = json.loads((project / "runs" / row["run_id"] / "dispatch.json").read_bytes())
            expected = "unverified" if lane in ("session", "warmreport") else "generated_plate_v1"
            assert dispatch["source_closure"] == expected, dispatch
        assert all(row[name] == value for name, value in link["values"].items())
        if spec["start"] == "warm" and link["point"]:
            assert link["predecessor"] == rows[0]["run_id"]
    if lane == "five":
        assert done["structuredContent"]["state"] == "done" and len(rows) == 32, done
        assert len({r["run_id"] for r in rows}) == 32
        assert [r["run_id"] for r in meta["rows"]] == [r["run_id"] for r in rows]
        for row, expected in zip(rows, product(*axes)):
            assert tuple(int(row[n]) for n in names) == expected
            folder = project / "runs" / row["run_id"]
            assert json.loads((folder / "status.json").read_bytes())["status"] == "ok"
            commands = (folder / "run.cmd").read_text()
            for name, value in zip(names, expected):
                assert commands.count(name + " := ") == 1 and f"{name} := {value};" in commands
        print("PASS 32 cold Cartesian tuples, unique runs, CSV and commands")
        continue
    if lane in ("preparestop", "cleanupstop", "latestop"):
        summary, = meta["rows"]
        row, = rows
        expected = "ok" if stage == "late" else "cancelled"
        assert meta["cancelled"] and row["status"] == expected
        if stage == "late":
            assert row["energy"] and not summary.get("watch_error")
        else:
            assert summary["watch_error"] == "stopped during " + stage, summary
            assert not row["energy"]
        with (project / "runs/ledger.csv").open(newline="") as stream:
            entry, = csv.DictReader(stream)
        assert entry["run_id"] == row["run_id"] and entry["status"] == expected
        assert entry["energy"] == row["energy"]
        assert len(list(project.glob("runs/*/reservation.json"))) == 1
        print("PASS", lane, summary["elapsed_s"])
        continue
    if lane in ("silent", "exit", "hard", "stop"):
        expected = dict(silent="silent_timeout", exit="worker_exit",
                        hard="hard_deadline", stop="stopped")[lane]
        summary, = meta["rows"]
        assert summary["watch_error"] == expected + " during solve", summary
        assert [x["stage"] for x in summary["stage_log"]] == ["prepare", "apply", "solve", "cleanup"]
        with (project / "runs/ledger.csv").open(newline="") as stream:
            charge, = csv.DictReader(stream)
        row, = rows
        assert not row["energy"] and not charge["energy"]
        if lane == "hard":
            # The project budget timer may cancel before the next worker tick.
            assert summary["last_activity_s"] > 2 and 3.45 <= summary["elapsed_s"] <= 4
        else:
            assert meta["cancelled"] == (lane == "stop")
        assert charge["status"] == row["status"] == ("cancelled" if meta["cancelled"] else "failed")
        status = json.loads((project / "runs" / row["run_id"] / "status.json").read_bytes())
        assert charge["run_id"] == summary["run_id"] == row["run_id"]
        assert status["elapsed_s"] == summary["elapsed_s"] > 0
        if lane in ("silent", "exit"):
            assert not child.is_running()
        print("PASS", expected, summary["elapsed_s"], summary["last_activity_s"])
        if lane != "stop":
            continue
    if lane == "warmreport":
        assert [s["stage"] for s in meta["rows"][1]["stage_log"]] == [
            "prepare", "solve", "report", "query", "cleanup"]
        assert not any(r["watch_error"] for r in meta["rows"])
    if lane == "active":
        for summary in meta["rows"]:
            assert [x["stage"] for x in summary["stage_log"]] == [
                "prepare", "apply", "solve", "report", "query", "cleanup"]
            assert summary["stage_log"][3]["elapsed_s"] - summary["stage_log"][2]["elapsed_s"] > 2
    if lane == "stop":
        assert meta["cancelled"] and len(rows) == 1 and rows[0]["status"] == "cancelled", (meta, done)
        point = project / "runs" / rows[0]["run_id"]
        assert json.loads((point / "status.json").read_bytes())["status"] == "cancelled"
        assert len(list(project.glob("runs/[0-9]*/run.cmd"))) == 1
        print("PASS stop cancelled point, no next launch")
        continue
    if lane == "deny":
        assert meta["error"] and not rows and not meta["rows"], (meta, done)
        assert len(list(project.glob("runs/[0-9]*/run.cmd"))) == 1
        print("PASS denied publication", meta["error"])
        continue
    assert done["structuredContent"]["state"] == "done" and len(rows) == 2, done
    assert [r["point"] for r in meta["rows"]] == [0, 1]
    assert len({r["run_id"] for r in rows}) == 2
    design_hashes = set()
    for index, row in enumerate(rows):
        assert row["run_id"] == meta["rows"][index]["run_id"] and row["status"] == "ok"
        folder = project / "runs" / row["run_id"]
        assert json.loads((folder / "status.json").read_bytes())["status"] == "ok"
        commands = (folder / "run.cmd").read_text()
        if lane == "mixed":
            assert "static_axis :=" not in commands
            expected = format([0.1, 0.2][index], ".17g")
            assert row["static_axis"] == expected
            source = (folder / "model.fe").read_text(encoding="utf-8")
            generated = json.JSONDecoder().raw_decode(source.split("/* evolver-design 1")[-1].lstrip())[0]
            assert generated["parameters"][-1]["expression"] == expected
            design_hashes.add(json.loads((folder / "reservation.json").read_bytes())["design_sha256"])
        assert commands.count("rr := ") == (index + 1 if spec["start"] == "warm" else 1)
        assert f"rr := {index + 1};" in commands
    if lane == "mixed":
        assert len(design_hashes) == 2
    print("PASS", lane, "two unique points and replay history")
