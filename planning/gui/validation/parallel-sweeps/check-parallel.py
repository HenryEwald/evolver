"""Parallel sweep_run: equal results, failure policy, retry, Stop and budget, real workers.

Run from a disposable directory that holds a copied fe/ folder:
  py check-parallel.py HOST ENGINE PLATE_FE [check ...]
PLATE_FE is the bundled plate datafile (gui/fluid/templates/01-sessile-drop.fe).
Each check has its own project and host. The timed check runs alone.
"""
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

import psutil

host, engine, plate = (Path(p).resolve(strict=True) for p in sys.argv[1:4])
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
model = plate.read_text(encoding="utf-8")
prefix, embedded = model.split("/* evolver-design 1")
embedded = embedded.lstrip()
design, end = json.JSONDecoder().raw_decode(embedded)
design["parameters"].append(dict(id="sweep-r", name="rr", expression="1", runtime=True))
# rr := 2 reads a missing file; rr := 9 keeps the engine busy until it is stopped.
CASE = """
procedure guard() {
  if rr == 2 then { errprintf "malformed case\\n"; read "missing.cmd"; };
  if rr > 8 then { while 1 do { dummy_total := total_energy; }; };
}
dummy_total := 0
rr.on_assign_call := guard
"""
source = prefix + "/* evolver-design 1\n" + json.dumps(design) + embedded[end:] + "\n" + CASE
out = Path(tempfile.mkdtemp(prefix="parallel-", dir=Path.cwd()))
print(out, flush=True)


class Host:
    def __init__(self, name, engines=6, *options):
        self.project = out / name
        self.project.mkdir()
        self.index, self.most = 0, 0
        self.process = subprocess.Popen(
            [host, "--mode", "headless", "--engine", engine, "--project", self.project, "--toolsets", "core,design,jobs",
             "--engines", str(engines), *options],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
        self.timer = threading.Timer(150, self.process.kill)
        self.timer.start()
        self.watch = threading.Thread(target=self.count, daemon=True)
        self.watch.start()
        self.request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="parallel", version="1")))
        print(json.dumps(dict(jsonrpc="2.0", method="notifications/initialized", params={})), file=self.process.stdin, flush=True)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.timer.cancel()
        self.process.kill()
        self.process.wait()

    def engines(self):
        try:
            found = []
            for child in psutil.Process(self.process.pid).children():
                try:
                    if child.name().lower() == engine.name.lower():
                        found.append(child)
                except psutil.Error:
                    pass
            return found
        except psutil.Error:
            return []

    def count(self):
        while self.process.poll() is None:
            self.most = max(self.most, len(self.engines()))
            time.sleep(0.05)

    def request(self, method, params):
        self.index += 1
        print(json.dumps(dict(jsonrpc="2.0", id=self.index, method=method, params=params)), file=self.process.stdin, flush=True)
        for line in self.process.stdout:
            reply = json.loads(line)
            if reply.get("id") == self.index:
                assert "result" in reply, reply
                return reply["result"]
        raise RuntimeError("Host exited before reply")

    def tool(self, tool, **arguments):
        return self.request("tools/call", dict(name=tool, arguments=arguments))

    def start(self, **arguments):
        reply = self.tool("sweep_run", **arguments)
        assert not reply.get("isError"), reply
        return reply["structuredContent"]["id"]

    def finish(self, job):
        while True:
            state = self.tool("job_wait", id=job, timeout_s=20)["structuredContent"]
            if state["state"] not in ("queued", "running"):
                return state

    def session(self):
        (self.project / "input.fe").write_text(source, encoding="utf-8")
        opened = self.tool("session_open", design="input.fe")
        assert not opened.get("isError"), opened
        return opened["structuredContent"]["session"]

    def report(self, sweep):
        path = self.project / "runs" / sweep / "sweep.json"
        with path.with_suffix(".csv").open(newline="") as stream:
            return json.loads(path.read_bytes()), list(csv.DictReader(stream))

    def sweep(self, **arguments):
        state = self.finish(self.start(**arguments))
        return (state, *self.report(state["result"]["sweep_id"]))

    def idle(self, sessions=0):
        """No engine may outlive the sweep; open sessions keep theirs."""
        deadline = time.monotonic() + 10
        while len(self.engines()) > sessions:
            assert time.monotonic() < deadline, "engine left running"
            time.sleep(0.05)

    def solving(self, values, seconds=30):
        """Engines of the listed rr cases, once every case has been dispatched."""
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            live = [p for p in self.project.glob("runs/[0-9]*/dispatch.json") if (p.parent / "status.json").is_file()
                    and any(f"rr := {v};" in (p.parent / "run.cmd").read_text() for v in values)
                    and not (p.parent / "results.json").exists()]
            if len(live) >= len(values):
                return live
            time.sleep(0.02)
        raise TimeoutError(values)


def strip(rows):
    return [{k: v for k, v in row.items() if k != "run_id"} for row in rows]


def equal():
    """The same grid one at a time and in parallel: identical files, less time."""
    theta = [40, 44, 48, 52, 56, 60]
    result, seconds = {}, {}
    for parallel in (1, None):
        with Host(f"equal-{parallel}", 9) as h:
            began = time.monotonic()
            options = {} if parallel is None else dict(parallel=parallel)
            state, meta, rows = h.sweep(design=design, parameters=[dict(name="theta", values=theta), dict(name="rr", values=[1])], **options)
            seconds[parallel] = time.monotonic() - began
            assert state["state"] == "done" and meta["completed"] == 6 and not meta["error"], (state, meta)
            assert [r["point"] for r in meta["rows"]] == list(range(6)) and all(r["inputs_verified"] for r in meta["rows"])
            assert meta["parallel_actual"] == (1 if parallel else 6) == state["result"]["parallel_actual"], meta["parallel_actual"]
            assert h.most <= (2 if parallel else 9), h.most
            charged = sum(json.loads(p.read_bytes()).get("elapsed_s", 0) for p in h.project.glob("runs/[0-9]*/status.json"))
            assert abs(charged - sum(r["elapsed_s"] for r in meta["rows"])) < 1e-6
            result[parallel] = strip(rows)
            print(f"  parallel {parallel}: {seconds[parallel]:.1f} s, engine time {charged:.1f} s, most engines {h.most}", flush=True)
            h.idle()
    assert result[1] == result[None]
    return f"PASS equal: 6 rows identical to every digit, {seconds[1] / seconds[None]:.1f} times faster"


def policy(kind):
    with Host(kind) as h:
        values = [1, 2, 3, 4, 5, 6, 7, 8]
        state, meta, rows = h.sweep(session=h.session(), schedule="fluid_report", on_failure=kind, parallel=3,
                                    parameters=[dict(name="rr", values=values)])
        got = {int(r["rr"]): r["status"] for r in rows}
        assert list(got) == sorted(got) and got[2] == "failed" and meta["parallel_actual"] == 3, (got, meta)
        assert all(v == "ok" for k, v in got.items() if k != 2), got
        assert meta["rows"][1]["failure_record"]["run_id"] == meta["rows"][1]["run_id"]
        if kind == "skip":
            assert len(got) == 8 and not meta["error"] and meta["not_started"] == 0
        else:
            assert 2 <= len(got) <= 6 and meta["error"] and meta["not_started"] == 8 - len(got), (got, meta)
        return f"PASS {kind}: case 2 failed, {len(got) - 1} others kept, {meta['not_started']} not started, state {state['state']}"


def warm():
    with Host("warm") as h:
        state, meta, rows = h.sweep(session=h.session(), schedule="fluid_report", start="warm", traces="both",
                                    on_failure="skip", parameters=[dict(name="rr", values=[1, 2, 3, 4])])
        got = [(r["trace"], r["rr"], r["status"]) for r in rows]
        assert got == [("forward", "1", "ok"), ("forward", "2", "failed"), ("forward", "3", "blocked"), ("forward", "4", "blocked"),
                       ("reverse", "4", "ok"), ("reverse", "3", "ok"), ("reverse", "2", "failed"), ("reverse", "1", "blocked")], got
        assert meta["parallel_actual"] == 2 and meta["blocked"] == 3
        runs = h.project / "runs"
        link = json.loads((runs / rows[5]["run_id"] / "reservation.json").read_bytes())
        assert link["predecessor"] == rows[4]["run_id"]
        assert (runs / rows[5]["run_id"] / "run.cmd").read_text().count("rr := ") == 2
        return "PASS warm: two traces side by side, each in order with its own predecessors"


def retry():
    with Host("retry") as h:
        job = h.start(design=design, retry_once=True, on_failure="skip", parallel=3,
                      parameters=[dict(name="rr", values=[1, 2, 3, 4, 5])])
        h.solving([1, 2, 3])
        # Kill every worker that is on its first case.
        killed = 0
        for child in h.engines():
            try:
                child.kill()
                killed += 1
            except psutil.Error:
                pass
        state = h.finish(job)
        meta, rows = h.report(state["result"]["sweep_id"])
        replaced = [r for r in meta["rows"] if "replaces" in r]
        assert killed >= 3 and len(replaced) >= 2, (killed, meta)
        assert all(r["status"] == "ok" for r in replaced) and len(rows) == 5, rows
        assert len({r["run_id"] for r in rows} | {r["replaces"]["run_id"] for r in replaced}) == 5 + len(replaced)
        return f"PASS retry: {killed} workers killed at once, {len(replaced)} cases replaced once and solved"


def cancel():
    with Host("cancel") as h:
        job = h.start(session=h.session(), schedule="fluid_report", parallel=4,
                      parameters=[dict(name="rr", values=[9, 10, 11, 12, 13, 14])])
        h.solving([9, 10, 11, 12])
        began = time.monotonic()
        h.tool("job_cancel", id=job)
        state = h.finish(job)
        took = time.monotonic() - began
        meta, rows = h.report(state["result"]["sweep_id"])
        assert state["state"] == "cancelled" and meta["cancelled"] and meta["stopped"] == 4 and meta["not_started"] == 2, (state, meta)
        assert [r["status"] for r in rows] == ["cancelled"] * 4 and took < 15, (rows, took)
        return f"PASS cancel: 4 running cases stopped in {took:.1f} s, 2 never launched"


def budget():
    with Host("budget", 6, "--job-hours", "0.005") as h:
        state, meta, rows = h.sweep(session=h.session(), schedule="fluid_report", parallel=4,
                                    parameters=[dict(name="rr", values=[9, 10, 11, 12, 13, 14])])
        charged = sum(json.loads(p.read_bytes()).get("elapsed_s", 0) for p in h.project.glob("runs/[0-9]*/status.json"))
        assert state["result"]["needs_confirmation"] and state["result"]["kind"] == "over_budget", state
        assert meta["error"].startswith("hard_deadline") and 10 < charged <= 18 + 0.5, (charged, meta)
        h.idle(1)
        again = h.finish(h.start(design=design, parameters=[dict(name="rr", values=[1])]))
        assert again["result"].get("needs_confirmation"), again
        return f"PASS budget: 4 running cases ended at {charged:.1f} of 18 engine seconds"


def lanes():
    got = {}
    for engines in (2, 3):
        with Host(f"engines-{engines}", engines) as h:
            state, meta, rows = h.sweep(design=design, parallel=8, parameters=[dict(name="rr", values=[1, 2, 3])])
            assert state["state"] == "done" and h.most <= engines, (state, h.most)
            got[engines] = meta["parallel_actual"]
    assert got == {2: 1, 3: 2}, got
    return "PASS lanes: budgets of 2 and 3 engines run 1 and 2 cases at once"


def solo(name, check):
    try:
        print(check(), flush=True)
        return 0
    except Exception as why:
        print("FAIL", name, repr(why)[:1500], flush=True)
        return 1


checks = dict(skip=lambda: policy("skip"), stop=lambda: policy("stop"), warm=warm, retry=retry, cancel=cancel, budget=budget, lanes=lanes)
chosen = sys.argv[4:] or ["equal", *checks]
bad = solo("equal", equal) if "equal" in chosen else 0
with ThreadPoolExecutor() as pool:
    bad += sum(pool.map(lambda name: solo(name, checks[name]), [c for c in chosen if c != "equal"]))
sys.exit(bad)
