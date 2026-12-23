"""SE-FIT B3: failure policy of sweep_run and explicit cold branches, real workers.

Run from a disposable directory that holds a copied fe/ folder:
  py check-policy.py HOST ENGINE PLATE_FE
PLATE_FE is the bundled plate datafile (gui/fluid/templates/01-sessile-drop.fe).
The middle case (rr = 2) prints to standard error and hits a real engine error.
Each lane has its own project and host; all lanes run at once.
"""
from concurrent.futures import ThreadPoolExecutor
import csv
from hashlib import sha256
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
# The user text makes the assignment rr := 2 print an error and read a missing file.
CASE = """
procedure b3_guard() { if rr == 2 then { errprintf "b3 malformed case\\n"; read "b3-missing.cmd"; }; }
rr.on_assign_call := b3_guard
"""
source = prefix + "/* evolver-design 1\n" + json.dumps(design) + embedded[end:] + "\n" + CASE
out = Path(tempfile.mkdtemp(prefix="policy-", dir=Path.cwd()))
print(out, flush=True)


class Host:
    def __init__(self, name):
        self.project = out / name
        self.project.mkdir()
        self.index = 0
        self.process = subprocess.Popen(
            [host, "--mode", "headless", "--engine", engine, "--project", self.project, "--toolsets", "core,design,jobs"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
        self.timer = threading.Timer(150, self.process.kill)
        self.timer.start()
        self.request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="b3", version="1")))
        print(json.dumps(dict(jsonrpc="2.0", method="notifications/initialized", params={})), file=self.process.stdin, flush=True)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.timer.cancel()
        self.process.kill()
        self.process.wait()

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

    def start(self, tool, **arguments):
        reply = self.tool(tool, **arguments)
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

    def newest(self, seen=()):
        report, = [p for p in self.project.glob("runs/*/sweep.json") if p.parent.name not in seen]
        with report.with_suffix(".csv").open(newline="") as stream:
            return report, json.loads(report.read_bytes()), list(csv.DictReader(stream))


def check_failed(h, row, text="b3 malformed case"):
    folder = h.project / "runs" / row["run_id"]
    log = (folder / row["log"]["file"]).read_bytes()
    assert sha256(log).hexdigest() == row["log"]["sha256"] and text.encode() in log, log[-600:]
    for key in ("status", "results"):
        assert sha256((folder / (key + ".json")).read_bytes()).hexdigest() == row["failure_record"][key + "_sha256"]


def cold(policy):
    with Host("cold-" + policy) as h:
        state = h.finish(h.start("sweep_run", parallel=1, session=h.session(), schedule="fluid_report", on_failure=policy,
                                 parameters=[dict(name="rr", values=[1, 2, 3])]))
        report, meta, rows = h.newest()
        want = ["ok", "failed", "ok"] if policy == "skip" else ["ok", "failed"]
        assert [r["status"] for r in rows] == [r["status"] for r in meta["rows"]] == want, (meta, state)
        assert not rows[1]["energy"] and rows[0]["energy"], rows
        assert meta["not_started"] == (0 if policy == "skip" else 1) and bool(meta["error"]) == (policy == "stop")
        check_failed(h, meta["rows"][1])
        # A failed cold case restarts alone; a finished one does not.
        refused = h.tool("cold_branch_start", run_id=report.parent.name, case="0")
        assert refused.get("isError") and "failed case" in json.dumps(refused), refused
        return f"PASS cold {policy}: rows {want}, stderr kept, state {state['state']}"


def warm():
    with Host("warm") as h:
        h.finish(h.start("sweep_run", parallel=1, session=h.session(), schedule="fluid_report", start="warm", traces="both",
                         on_failure="skip", parameters=[dict(name="rr", values=[1, 2, 3, 4])]))
        report, meta, rows = h.newest()
        got = [(r["trace"], r["rr"], r["status"]) for r in rows]
        assert got == [("forward", "1", "ok"), ("forward", "2", "failed"), ("forward", "3", "blocked"), ("forward", "4", "blocked"),
                       ("reverse", "4", "ok"), ("reverse", "3", "ok"), ("reverse", "2", "failed"), ("reverse", "1", "blocked")], got
        failed = meta["rows"][1]
        check_failed(h, failed)
        assert all(not r["energy"] and not r["run_id"] for r in rows if r["status"] == "blocked")
        assert meta["rows"][2]["blocked_by"] == meta["rows"][3]["blocked_by"] == failed["run_id"] and meta["blocked"] == 3
        runs = h.project / "runs"
        first = json.loads((runs / rows[4]["run_id"] / "reservation.json").read_bytes())
        assert "predecessor" not in first and (runs / rows[4]["run_id"] / "run.cmd").read_text().count("rr := ") == 1
        before = {p: p.read_bytes() for p in runs.glob("*/*") if p.is_file() and not p.parent.name.startswith("mcp-")}
        old = report.parent.name
        h.finish(h.start("cold_branch_start", run_id=old, case="2"))
        child, made, again = h.newest({old})
        assert [(r["trace"], r["branch"], r["rr"], r["status"]) for r in again] == [
            ("forward", "cold-1", "3", "ok"), ("forward", "cold-1", "4", "ok")], again
        parent = made["parent"]
        assert parent["sweep_id"] == old and parent["failed_point"] == 1 and parent["branch"] == "cold-0"
        assert parent["failure_record"] == failed["failure_record"] and parent["sweep_sha256"] == sha256(before[report]).hexdigest()
        link = json.loads((runs / again[0]["run_id"] / "reservation.json").read_bytes())
        assert link["parent"] == parent and "predecessor" not in link and link["branch"] == "cold-1"
        assert json.loads((runs / again[1]["run_id"] / "reservation.json").read_bytes())["predecessor"] == again[0]["run_id"]
        assert (runs / again[0]["run_id"] / "run.cmd").read_text().count("rr := ") == 1
        assert all(p.read_bytes() == data for p, data in before.items() if p.name != "ledger.jsonl")
        # Changed failure evidence blocks a further branch.
        target = runs / failed["run_id"] / "results.json"
        target.write_bytes(target.read_bytes() + b" ")
        refused = h.tool("cold_branch_start", run_id=old, case="2")
        assert refused.get("isError") and "evidence changed" in json.dumps(refused), refused
        return "PASS warm: descendants blocked, reverse ran, cold-1 names its parent, original bytes unchanged"


def solving(h, value, seen):
    """The live engine once the case with this rr value has been dispatched."""
    deadline = time.monotonic() + 60
    while time.monotonic() < deadline:
        for command in h.project.glob("runs/[0-9]*/run.cmd"):
            if command.parent.name in seen or f"rr := {value};" not in command.read_text():
                continue
            name = command.parent.name.encode() + b"/run.cmd"
            if any(name in p.read_bytes() for p in h.project.glob("runs/mcp-*/transcript.txt")):
                child = [p for p in psutil.Process(h.process.pid).children() if Path(p.exe()).samefile(engine)]
                if len(child) == 1:
                    seen.add(command.parent.name)
                    return child[0]
        time.sleep(0.01)
    raise TimeoutError(value)


def retry(mode):
    with Host("retry-" + mode) as h:
        job = h.start("sweep_run", parallel=1, design=design, start="cold", retry_once=True, on_failure="skip",
                      parameters=[dict(name="rr", values=[1, 2, 3])])
        seen = set()
        if mode == "stop":
            solving(h, 2, seen)
            assert h.tool("job_cancel", id=job)["structuredContent"]["requested"]
        else:
            solving(h, 2, seen).kill()
            solving(h, 2, seen).kill()
        state = h.finish(job)
        _, meta, rows = h.newest()
        attempts = list(h.project.glob("runs/*/reservation.json"))
        if mode == "stop":
            assert [r["status"] for r in rows] == ["ok", "cancelled"] and meta["cancelled"] and meta["not_started"] == 1, (meta, state)
            assert len(attempts) == 2
            return "PASS stop: active case cancelled, queued case never launched"
        assert [r["status"] for r in rows] == ["ok", "failed", "ok"] and len(attempts) == 4, (meta, state)
        assert meta["rows"][1]["replaces"]["run_id"] != meta["rows"][1]["run_id"]
        return "PASS retry once then skip: two attempts kept, third case ran"


with ThreadPoolExecutor() as pool:
    lanes = [pool.submit(cold, "skip"), pool.submit(cold, "stop"), pool.submit(warm), pool.submit(retry, "stop"), pool.submit(retry, "twice")]
bad = 0
for lane in lanes:
    if lane.exception():
        bad += 1
        print("FAIL", repr(lane.exception())[:1500])
    else:
        print(lane.result())
sys.exit(bad)
