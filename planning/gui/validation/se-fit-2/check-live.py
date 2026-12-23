"""SE-FIT B5: what running, retried, cancelled and adaptive jobs report, real workers.

Run from a disposable directory that holds a copied fe/ folder:
  py check-live.py HOST ENGINE PLATE_FE TANK_FE
PLATE_FE is gui/fluid/templates/01-sessile-drop.fe, TANK_FE a generated model.fe
of fixture G (domed tank, gas sphere). The lanes run at once, about a minute.
"""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

import psutil

host, engine, plate, tank = (Path(p).resolve(strict=True) for p in sys.argv[1:5])
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
out = Path(tempfile.mkdtemp(prefix="live-", dir=Path.cwd()))
print(out, flush=True)
SLOW = "r 4; g 400"


def embedded(path):
    return json.JSONDecoder().raw_decode(path.read_text(encoding="utf-8").split("/* evolver-design 1")[-1].lstrip())[0]


class Host:
    def __init__(self, name):
        self.project, self.index = out / name, 0
        self.project.mkdir(exist_ok=True)
        self.process = subprocess.Popen(
            [host, "--mode", "headless", "--engine", engine, "--project", self.project, "--toolsets", "core,design,jobs"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
        self.timer = threading.Timer(150, self.process.kill)
        self.timer.start()
        self.progress = []
        self.request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="b5", version="1")))
        self.send(dict(method="notifications/initialized", params={}))

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.process.stdin.close()
        try:
            self.process.wait(20)
        finally:
            self.timer.cancel()
            if self.process.poll() is None:
                self.process.kill()

    def send(self, packet):
        print(json.dumps(dict(jsonrpc="2.0", **packet)), file=self.process.stdin, flush=True)

    def request(self, method, params):
        self.index += 1
        self.send(dict(id=self.index, method=method, params=params))
        for line in self.process.stdout:
            reply = json.loads(line)
            if reply.get("method") == "notifications/progress":
                self.progress.append(reply["params"])
            if reply.get("id") == self.index:
                assert "result" in reply, reply
                return reply["result"]
        raise RuntimeError("Host exited before reply")

    def good(self, tool, **arguments):
        reply = self.request("tools/call", dict(name=tool, arguments=arguments))
        assert not reply.get("isError"), reply
        return reply["structuredContent"]

    def watch(self, job, enough, limit=60):
        """Poll until enough(states) or the job ends; every live state must be complete."""
        states, deadline = [], time.monotonic() + limit
        while time.monotonic() < deadline:
            s = self.good("job_status", id=job)
            states.append(s)
            if s["state"] not in ("queued", "running"):
                return states
            if s["state"] == "running":
                assert 0 <= s["last_progress_s"] <= s["elapsed_s"] + 0.01, s
                assert "%" not in s["message"] and (s["total"] or "remaining_s" not in s), s
            if enough(states):
                return states
            time.sleep(0.05)
        raise TimeoutError(states[-3:])

    def finish(self, job, token=None):
        while True:
            meta = dict(_meta=dict(progressToken=token)) if token else {}
            reply = self.request("tools/call", dict(name="job_wait", arguments=dict(id=job, timeout_s=20), **meta))["structuredContent"]
            if reply["state"] not in ("queued", "running"):
                return reply

    def cancel(self, job):
        self.good("job_cancel", id=job)
        after = self.good("job_status", id=job)
        assert after["state"] == "cancelled" or after["message"] == "Cancellation requested" and "remaining_s" not in after, after
        done = self.finish(job)
        # A stopped job with finished parts is "partial"; both say it was cancelled.
        assert done["state"] in ("cancelled", "partial") and done["message"].startswith("Cancelled"), done
        assert "remaining_s" not in done and "last_progress_s" not in done, done
        time.sleep(0.2)
        assert self.good("job_status", id=job)["elapsed_s"] == done["elapsed_s"], "elapsed time grows after the end"
        return done


def queue():
    """Bounded: estimate after the first case, one retry, Stop, reopen, resume."""
    with Host("queue") as h:
        (h.project / "a.fe").write_bytes(Path("fe/cube.fe").read_bytes())
        cases = [dict(file="a.fe", commands="r 3; g 200"), dict(file="a.fe", commands=SLOW), dict(file="a.fe", commands="g 1")]
        q = h.good("case_queue_create", cases=cases, time_s=60, retry_once=True, on_failure="stop")["queue_id"]
        job = h.good("case_queue_run", queue=q)["id"]
        first = h.watch(job, lambda s: s[-1]["message"].startswith("Case 1, attempt 1: solving"))
        assert all("remaining_s" not in s for s in first), first[-1]
        live = h.watch(job, lambda s: s[-1]["message"] == "Case 2, attempt 1: solving")[-1]
        assert live["total"] == 3 and live["progress"] == 1 and live["remaining_s"] > 0, live
        worker = next(p for p in psutil.Process(h.process.pid).children() if p.name() == engine.name)
        worker.kill()
        retried = h.watch(job, lambda s: s[-1]["message"] == "Case 2, attempt 2: solving")
        assert any("restarting after a lost worker" in s["message"] for s in retried), retried[-1]
        assert h.cancel(job)["result"]["ran"] == 1, "a replaced attempt counts as a case"
    folder = h.project / "runs" / q
    runs = [json.loads((folder / f"attempt-2-{n}.json").read_bytes())["run_id"] for n in (1, 2)]
    status = [h.project / "runs" / r / "status.json" for r in runs]
    before = [s.read_bytes() for s in status]
    assert [json.loads(b)["status"] for b in before] == ["failed", "cancelled"], before
    with Host("queue") as h:
        row = h.good("case_queue_check", queue=q)["rows"][1]
        assert (row["state"], row["last_attempt"], row["attempts"]) == ("ready", "cancelled", 2), row
        assert h.finish(h.good("case_queue_run", queue=q)["id"])["state"] == "done"
        assert [s.read_bytes() for s in status] == before, "a resumed case changed its earlier attempts"
    return "PASS queue: estimate only after one finished case, retry shown, the cancelled attempt stays cancelled after reopen and resume"


def sweep():
    design = embedded(plate)
    design["parameters"].append(dict(id="sweep-r", name="rr", expression="1", runtime=True))
    with Host("sweep") as h:
        points = [1, 2, 3, 4, 5, 6]
        job = h.good("sweep_run", parallel=1, design=design, start="cold", schedule="fluid_report", parameters=[dict(name="rr", values=points)])["id"]
        states = h.watch(job, lambda s: s[-1]["progress"] >= 2 and "remaining_s" in s[-1])
        assert states[-1]["total"] == len(points) and all("remaining_s" not in s for s in states if s["progress"] == 0), states[-1]
        h.cancel(job)
    return "PASS sweep: known number of points, estimate only after the first, none after Stop"


def limit():
    design = embedded(tank)
    design["study"].update(refinements=0, conjugate_gradient=True, tolerance="1e-6")
    for feature in design["features"]:
        if feature["name"] == "Gas":
            feature["dims"]["radius"] = "0.7"
    with Host("limit") as h:
        job = h.good("limit_search_find", design=design, gas="Gas", axis="z", plane=0.8, tolerance=1e-4, bracket=[1, 9], width=0.05,
                     max_attempts=16, attempt_s=200, silence_s=150)["id"]
        states = h.watch(job, lambda s: s[-1]["progress"] >= 1 and " solve " in s[-1]["message"])
        assert all(s["total"] == 0 for s in states), states[-1]
        h.request("tools/call", dict(name="job_wait", arguments=dict(id=job, timeout_s=1), _meta=dict(progressToken="t")))
        assert h.progress and all("total" not in p for p in h.progress), h.progress
        h.cancel(job)
    kept = [json.loads(p.read_bytes()) for p in h.project.glob("runs/*/status.json")]
    assert "cancelled" in [k["status"] for k in kept if k["run_kind"] == "limit_search_probe"], kept
    return "PASS limit search: adaptive, no total or estimate, Stop records a cancelled attempt"


def critical():
    design = embedded(tank)
    design["study"].update(refinements=0, conjugate_gradient=True, tolerance="1e-6")
    with Host("critical") as h:
        job = h.good("critical_fill_find", design=design, gas="Gas", event="touches_wall", bracket=[0.5, 0.95], tolerance=0.01, per_round=1)["id"]
        states = h.watch(job, lambda s: s[-1]["progress"] >= 1)
        stages = {s.get("stage", "").split(": ")[-1] for s in states}
        assert {"loading", "solving"} <= stages and all(s["total"] == 0 for s in states), (stages, states[-1])
        if states[-1]["state"] == "running":
            assert "probes recorded, limit" in states[-1]["message"], states[-1]
            h.cancel(job)
    return "PASS critical fill: adaptive stages, the probe limit is not reported as a total"


lanes = [queue, sweep, limit, critical]
failed = 0
with ThreadPoolExecutor(len(lanes)) as pool:
    for lane, future in [(f, pool.submit(f)) for f in lanes]:
        try:
            print(future.result(), flush=True)
        except Exception as e:
            failed += 1
            print(f"FAIL {lane.__name__}: {type(e).__name__} {str(e)[:900]}", flush=True)
sys.exit(1 if failed else 0)
