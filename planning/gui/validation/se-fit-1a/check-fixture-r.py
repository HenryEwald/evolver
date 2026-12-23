"""SE-FIT fixture R: five independent cold cases with a fault at case 3 attempt 1.

Run from a disposable directory that holds a copied fe/ folder:
  py -I check-fixture-r.py HOST ENGINE TEMPLATE [lane ...]
Lanes: exit silent active changed deny stop (default: all).
exit/silent expect five final rows and six attempts, two for case 3.
active expects five rows and five attempts (slow active work is not retried).
changed/deny/stop expect no replacement, two accepted rows and three attempts.
Every lane reopens the project in a fresh host and requires all run files to
stay byte-identical (D-228: no automatic repair on launch).
"""
import csv
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

import psutil

host, engine, template = (Path(p).resolve(strict=True) for p in sys.argv[1:4])
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
model = template.read_text(encoding="utf-8")
design = json.JSONDecoder().raw_decode(model.split("/* evolver-design 1")[-1].lstrip())[0]
design["parameters"].append(dict(id="sweep-r", name="rr", expression="1", runtime=True))
VALUES = [1, 2, 3, 4, 5]
FAULT = 2  # zero-based point index of case 3


def tree(project):
    return {str(p.relative_to(project)): sha256(p.read_bytes()).hexdigest()
            for p in sorted((project / "runs").rglob("*")) if p.is_file()}


def folder_hashes(folder):
    return {p.name: sha256(p.read_bytes()).hexdigest() for p in sorted(folder.iterdir()) if p.is_file()}


class Host:
    def __init__(self, project):
        self.proc = subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", project,
                                      "--toolsets", "core,design,jobs"], stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, text=True, encoding="utf-8")
        self.timer = threading.Timer(300, self.proc.kill)
        self.timer.start()
        self.request(1, "initialize", dict(protocolVersion="2025-11-25", capabilities={},
                                            clientInfo=dict(name="fixture-r", version="1")))
        self.request(None, "notifications/initialized", {})

    def request(self, index, method, params):
        packet = dict(jsonrpc="2.0", method=method, params=params)
        if index:
            packet["id"] = index
        print(json.dumps(packet), file=self.proc.stdin, flush=True)
        if index:
            for line in self.proc.stdout:
                reply = json.loads(line)
                if reply.get("id") == index:
                    assert "result" in reply, reply
                    return reply["result"]
            raise RuntimeError("Host exited before reply")

    def call(self, index, name, **arguments):
        return self.request(index, "tools/call", dict(name=name, arguments=arguments))

    def close(self):
        self.proc.stdin.close()
        code = self.proc.wait(timeout=20)
        self.timer.cancel()
        assert code == 0, code


def reservations(project):
    out = {}
    for link in project.glob("runs/[0-9]*/reservation.json"):
        data = json.loads(link.read_bytes())
        out[data["attempt_id"]] = link.parent
    return out


def wait_for(predicate, deadline, what):
    while True:
        value = predicate()
        if value:
            return value
        assert time.monotonic() < deadline, "timed out waiting for " + what
        time.sleep(0.005)


def run_lane(lane):
    project = Path(tempfile.mkdtemp(prefix="R-" + lane + "-", dir=Path.cwd()))
    print(project, flush=True)
    server = Host(project)
    spec = dict(design=design, parameters=[dict(name="rr", values=VALUES)], start="cold", retry_once=True, parallel=1)
    if lane in ("silent", "active"):
        spec["silence_s"] = 2
    job = server.call(2, "sweep_run", **spec)
    assert not job.get("isError"), job
    job = job["structuredContent"]["id"]
    deadline = time.monotonic() + 240
    untouched = {}
    original = {}
    if lane != "active":
        failed = wait_for(lambda: reservations(project).get(f"{FAULT}.a1"), deadline, "case 3 reservation")
        command = failed / "run.cmd"
        # The worker is solving once its transcript has read this case's commands.
        wait_for(lambda: any(failed.name.encode() in t.read_bytes() and b"run.cmd" in t.read_bytes()
                             for t in project.glob("runs/mcp-*/transcript.txt")), deadline, "case 3 dispatch")
        for key in ("0.a1", "1.a1"):
            untouched[key] = folder_hashes(reservations(project)[key])
        child, = [p for p in psutil.Process(server.proc.pid).children() if Path(p.exe()).samefile(engine)]
        if lane == "deny":
            (failed / "results.json").mkdir()
        if lane == "silent":
            child.suspend()
        else:
            child.kill()
        if lane in ("exit", "silent", "changed", "stop"):
            index = 30
            while True:
                index += 1
                state = server.call(index, "job_status", id=job)["structuredContent"]
                assert not state["ready"] and time.monotonic() < deadline, state
                if state["message"].startswith("Restart pending"):
                    break
                time.sleep(0.005)
            original = {name: (failed / name).read_bytes() for name in
                        ("results.json", "status.json", "run.cmd", "model.fe", "reservation.json", "dispatch.json")}
            if lane == "changed":
                command.write_bytes(original["run.cmd"] + b" ")
                original["run.cmd"] += b" "
            elif lane == "stop":
                cancel = server.call(20, "job_cancel", id=job)
                assert cancel["structuredContent"]["requested"], cancel
    for index in range(100, 120):
        done = server.call(index, "job_wait", id=job, timeout_s=20)["structuredContent"]
        if done["state"] not in ("queued", "running"):
            break
    else:
        raise TimeoutError(done)
    server.close()

    report, = project.glob("runs/*/sweep.json")
    meta = json.loads(report.read_bytes())
    with report.with_suffix(".csv").open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    links = reservations(project)
    assert len(list(project.glob("runs/[0-9]*/run.cmd"))) == len(links)
    for key, hashes in untouched.items():
        assert folder_hashes(links[key]) == hashes, key
    for name, data in original.items():
        assert (failed / name).read_bytes() == data, name
    if lane in ("exit", "silent", "active"):
        expected = ["0.a1", "1.a1", "2.a1", "2.a2", "3.a1", "4.a1"] if lane != "active" else \
            ["0.a1", "1.a1", "2.a1", "3.a1", "4.a1"]
        assert done["state"] == "done" and sorted(links) == expected, (done, sorted(links))
        assert len(rows) == len(meta["rows"]) == 5 and [r["point"] for r in meta["rows"]] == list(range(5))
        assert len({r["run_id"] for r in rows}) == 5
        for point, (row, summary) in enumerate(zip(rows, meta["rows"])):
            assert row["status"] == summary["status"] == "ok" and row["run_id"] == summary["run_id"]
            assert row["rr"] == str(VALUES[point])
            attempt = f"{point}.a2" if lane != "active" and point == FAULT else f"{point}.a1"
            assert links[attempt].name == row["run_id"], (attempt, row)
            assert ("replaces" in summary) == (attempt.endswith("a2"))
            folder = links[attempt]
            assert json.loads((folder / "status.json").read_bytes())["status"] == "ok"
            assert (folder / "run.cmd").read_text().count("rr := ") == 1
        if lane == "active":
            slow = [s["stage_log"][3]["elapsed_s"] - s["stage_log"][2]["elapsed_s"] for s in meta["rows"]]
            assert max(slow) > 2, slow
            print("PASS R active five rows five attempts, longest active solve", round(max(slow), 3), "s")
        else:
            receipt = meta["rows"][FAULT]["replaces"]
            assert receipt["run_id"] == failed.name and receipt["attempt_id"] == "2.a1"
            assert receipt["reason"] and receipt["elapsed_s"] > 0, receipt
            print("  case 3 attempt 1:", receipt["reason"], receipt["elapsed_s"], "s")
            for key in ("status", "results"):
                assert receipt[key + "_sha256"] == sha256(original[key + ".json"]).hexdigest()
            assert (links["2.a2"] / "run.cmd").read_bytes() == original["run.cmd"]
            assert (links["2.a2"] / "model.fe").read_bytes() == original["model.fe"]
            if lane == "silent":
                assert not child.is_running()
            print("PASS R", lane, "five rows six attempts, two for case 3, failed bytes preserved")
    else:
        assert sorted(links) == ["0.a1", "1.a1", "2.a1"], sorted(links)
        accepted = [r for r in rows if r["status"] == "ok"]
        assert [r["run_id"] for r in accepted] == [links["0.a1"].name, links["1.a1"].name], rows
        assert not any(r["run_id"] == failed.name and r["status"] == "ok" for r in rows)
        if lane == "deny":
            assert meta["error"], meta
        else:
            want = "stopped during restart" if lane == "stop" else "Sweep retry evidence changed"
            assert meta["error"] == want, meta
            assert meta["pending_failure"]["attempt_id"] == "2.a1", meta
            assert meta["cancelled"] == (lane == "stop"), meta
        print("PASS R", lane, "no replacement, three attempts, two accepted rows:", meta["error"])

    before = tree(project)
    reopened = Host(project)
    listed = reopened.request(3, "tools/list", {})
    assert listed["tools"]
    reopened.close()
    assert tree(project) == before, "reopen changed run files"
    print("PASS R", lane, "reopen kept", len(before), "run files byte-identical")


for lane in sys.argv[4:] or ("exit", "silent", "active", "changed", "deny", "stop"):
    run_lane(lane)
