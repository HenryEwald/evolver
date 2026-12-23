"""SE-FIT B4: saved case queue with explicit resume, real host and engine.

Run from a disposable directory that holds a copied fe/ folder:
  py check-queue.py HOST ENGINE CLI
Each lane has its own project and host; the lanes run at once.
"""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import time

import psutil

host, engine = (Path(p).resolve(strict=True) for p in sys.argv[1:3])
cli = Path(sys.argv[3]).resolve(strict=True)
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
cube = Path("fe/cube.fe").read_text(encoding="utf-8")
out = Path(tempfile.mkdtemp(prefix="queue-", dir=Path.cwd()))
print(out, flush=True)
SLOW = "r 4; g 400"  # long enough to close the host while it runs


class Host:
    def __init__(self, project, *options, worker=engine):
        self.project, self.index = project, 0
        self.process = subprocess.Popen(
            [host, "--mode", "headless", "--engine", worker, "--project", project, "--toolsets", "core,design,jobs", *options],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
        self.timer = threading.Timer(100, self.process.kill)
        self.timer.start()
        self.request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="b4", version="1")))
        print(json.dumps(dict(jsonrpc="2.0", method="notifications/initialized", params={})), file=self.process.stdin, flush=True)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        """Normal shutdown: end of input, as when the client exits."""
        self.timer.cancel()
        if self.process.poll() is None:
            self.process.stdin.close()
            self.process.wait(30)

    def kill(self):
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

    def good(self, tool, **arguments):
        reply = self.tool(tool, **arguments)
        assert not reply.get("isError"), reply
        return reply["structuredContent"]

    def refused(self, text, tool, **arguments):
        reply = self.tool(tool, **arguments)
        assert reply.get("isError") and text in json.dumps(reply), (text, reply)

    def finish(self, job):
        while True:
            state = self.good("job_wait", id=job, timeout_s=20)
            if state["state"] not in ("queued", "running"):
                return state


def project(name):
    folder = out / name
    (folder / "lib").mkdir(parents=True)
    for tank in "abc":
        (folder / f"tank-{tank}.fe").write_text(f'#include "lib/loads-{tank}.inc"\n' + cube, encoding="utf-8")
        (folder / f"lib/loads-{tank}.inc").write_text(f"// loads {tank}\nPARAMETER load_{tank} = 1\n", encoding="utf-8")
    return folder


def ten(slow=()):
    """Cases 1-4 tank-a, 5 tank-b with 6-7 continuing from it, 8-10 tank-c."""
    cases = [dict(file=f"tank-{t}.fe", label=f"{n * 15} deg", commands=SLOW if n in slow else f"g {n}")
             for n, t in enumerate("aaaab__ccc", 1) if t != "_"]
    cases[5:5] = [dict(after="5", label="90 deg", commands="r; g 6"), dict(after="6", label="105 deg", commands="g 7")]
    return cases


def record(folder, queue, case):
    return json.loads((folder / "runs" / queue / f"case-{case}.json").read_bytes())


def wait_for(path):
    deadline = time.monotonic() + 60
    while not path.exists():
        assert time.monotonic() < deadline, path
        time.sleep(0.01)


def frozen(folder, queue, cases):
    """Bytes and modification times of every file that belongs to finished cases."""
    files = []
    for case in cases:
        files += [folder / "runs" / queue / f"case-{case}.json", *sorted((folder / "runs" / record(folder, queue, case)["run_id"]).iterdir())]
    return {p: (sha256(p.read_bytes()).hexdigest(), p.stat().st_mtime_ns) for p in files}


def attempts(folder, queue):
    return sorted(p.stem[8:] for p in (folder / "runs" / queue).glob("attempt-*.json"))


def close_after_four(name, **options):
    folder = project(name)
    h = Host(folder)
    queue = h.good("case_queue_create", title=name, cases=ten(slow={5}), time_s=60, **options)["queue_id"]
    assert not attempts(folder, queue)
    h.good("case_queue_run", queue=queue)
    wait_for(folder / "runs" / queue / "attempt-5-1.json")
    h.close()
    assert attempts(folder, queue) == ["1-1", "2-1", "3-1", "4-1", "5-1"]
    active = json.loads((folder / "runs" / queue / "attempt-5-1.json").read_bytes())["run_id"]
    status = json.loads((folder / "runs" / active / "status.json").read_bytes())["status"]
    assert status in ("interrupted", "cancelled"), status
    return folder, queue, frozen(folder, queue, range(1, 5))


def reopen():
    folder, queue, before = close_after_four("reopen")
    with Host(folder) as h:
        check = h.good("case_queue_check", queue=queue)
        assert (check["completed"], check["ready"], check["held"]) == (4, 6, 0) and check["can_resume"], check
        assert check["reserved_s"] == 360 and check["remaining_s"] > 360
        state = h.finish(h.good("case_queue_run", queue=queue)["id"])
        assert state["state"] == "done" and state["result"]["ran"] == 6 and state["result"]["completed"] == 10, state
        assert attempts(folder, queue) == sorted(["1-1", "2-1", "3-1", "4-1", "5-1", "5-2", "6-1", "7-1", "8-1", "9-1", "10-1"])
        assert frozen(folder, queue, range(1, 5)) == before
        for case, source in (("6", "5"), ("7", "6")):
            run, prior = (record(folder, queue, c) for c in (case, source))
            assert run["artifacts_sha256"]["model.fe"] == prior["artifacts_sha256"]["final.dmp"]
        flat = (folder / "runs" / record(folder, queue, "8")["run_id"] / "model.fe").read_text()
        assert "PARAMETER load_c = 1" in flat and "#include" not in flat
        h.refused("Every case is completed", "case_queue_run", queue=queue)
        return "PASS reopen: 4 of 10 kept with the same hashes and times, 6 run, 6-7 continue from the saved state"


def mutate():
    folder, queue, before = close_after_four("mutate")
    include = folder / "lib/loads-b.inc"
    original = include.read_bytes()
    include.write_bytes(original + b"// edited\n")
    with Host(folder) as h:
        check = h.good("case_queue_check", queue=queue)
        rows = {r["case"]: r for r in check["rows"]}
        assert [rows[str(n)]["state"] for n in range(1, 11)] == ["completed"] * 4 + ["changed", "blocked", "blocked"] + ["ready"] * 3, rows
        bad, = [c for c in rows["5"]["checks"] if c["state"] != "verified"]
        assert bad["name"] == "Include loads-b.inc" and rows["5"]["input_check"] == "Changed include"
        assert bad["approved"] == sha256(original).hexdigest() and bad["current"] == sha256(include.read_bytes()).hexdigest()
        state = h.finish(h.good("case_queue_run", queue=queue)["id"])
        assert state["state"] == "partial" and state["result"]["ran"] == 3 and state["result"]["held"] == 3, state
        assert attempts(folder, queue) == sorted(["1-1", "2-1", "3-1", "4-1", "5-1", "8-1", "9-1", "10-1"])
        assert frozen(folder, queue, range(1, 5)) == before
        include.write_bytes(original)
        assert h.good("case_queue_check", queue=queue)["ready"] == 3
        return "PASS mutate: 5 held for its include, 6-7 blocked, only 8-10 run, 1-4 keep hashes and times"


def moved():
    folder = project("moved")
    with Host(folder) as h:
        cases = [dict(file=f"tank-{t}.fe", commands="g 1") for t in "abc"]
        queue = h.good("case_queue_create", cases=cases, time_s=20)["queue_id"]
        states = lambda: [(r["state"], r["input_check"]) for r in h.good("case_queue_check", queue=queue)["rows"]]
        (folder / "tank-a.fe").rename(folder / "tank-z.fe")
        (folder / "lib/loads-b.inc").rename(folder / "loads-b.inc")
        got = states()
        assert got[0] == ("changed", "Source: Moved or missing") and got[1] == ("changed", "Include: Moved or missing") and got[2][0] == "ready", got
        (folder / "tank-z.fe").rename(folder / "tank-a.fe")
        (folder / "loads-b.inc").rename(folder / "lib/loads-b.inc")
        # The same path through a junction to a copy with equal bytes is another file.
        (folder / "lib").rename(folder / "lib-old")
        shutil.copytree(folder / "lib-old", out / "elsewhere")
        subprocess.run(["cmd", "/c", "mklink", "/J", str(folder / "lib"), str(out / "elsewhere")], check=True, capture_output=True)
        got = states()
        assert all(s == ("changed", "Include: Path now leads to another file") for s in got), got
        h.refused("No case can run", "case_queue_run", queue=queue)
        h.refused("outside allowed roots", "case_queue_create", cases=cases)
        (folder / "lib").rmdir()
        (folder / "lib-old").rename(folder / "lib")
        assert [s for s, _ in states()] == ["ready"] * 3
        assert not attempts(folder, queue)
        # Approval refuses text that reaches files it does not list.
        (folder / "bad.fe").write_text(cube + '\nread "other.cmd"\n')
        for case, text in ((dict(file="bad.fe"), "uses read"), (dict(file="tank-a.fe", commands='dump "x.dmp"'), "use dump"),
                           (dict(file="tank-a.fe", commands='system "dir"'), "use system"), (dict(file=str(Path(sys.executable))), "outside allowed roots"),
                           (dict(file="none.fe"), "not found"), (dict(after="1"), "earlier case")):
            h.refused(text, "case_queue_create", cases=[case])
        # A manifest edited after approval is not run.
        manifest = folder / "runs" / queue / "queue.json"
        manifest.write_bytes(manifest.read_bytes().replace(b'"g 1"', b'"g 9"'))
        h.refused("manifest changed", "case_queue_run", queue=queue)
        return "PASS moved: moved source, moved include, junction, unlisted files and an edited manifest are all held"


def budget():
    folder = project("budget")
    cases = [dict(file="tank-a.fe", commands="g 1"), dict(after="1", commands="g 1")]
    with Host(folder, "--job-hours", "0.01") as h:
        queue = h.good("case_queue_create", cases=cases, time_s=30)["queue_id"]
        check = h.good("case_queue_check", queue=queue)
        assert check["ready"] == 2 and not check["can_resume"] and check["refusal"].startswith("over_budget") and check["reserved_s"] == 60, check
        h.refused("over_budget", "case_queue_run", queue=queue)
        assert not attempts(folder, queue)
    with Host(folder, "--job-hours", "1", "--cli", cli) as h:
        state = h.finish(h.good("case_queue_run", queue=queue)["id"])
        assert state["state"] == "done" and state["result"]["completed"] == 2, state
        for case in "12":
            replay = h.good("replay_cli", run=record(folder, queue, case)["run_id"])
            assert replay["replay"] == "pass", replay
        return "PASS budget: nothing starts below the reserve, a larger budget runs both, both replay in the CLI"


def recovery():
    folder = project("recovery")
    h = Host(folder)
    queue = h.good("case_queue_create", cases=[dict(file="tank-a.fe", commands="g 1"), dict(file="tank-b.fe", commands=SLOW)], time_s=60)["queue_id"]
    h.good("case_queue_run", queue=queue)
    wait_for(folder / "runs" / queue / "attempt-2-1.json")
    lost = json.loads((folder / "runs" / queue / "attempt-2-1.json").read_bytes())["run_id"]
    h.kill()
    before = frozen(folder, queue, [1])
    with Host(folder) as h:
        check = h.good("case_queue_check", queue=queue)
        assert not check["can_resume"] and check["remaining_s"] is None and lost in check["refusal"] and "D-228" in check["refusal"], check
        h.refused("Recover that run", "case_queue_run", queue=queue)
    done = subprocess.run([host, "--project", folder, "--recover-run", lost, "--reason", "B4 host killed"], capture_output=True, text=True, timeout=30)
    assert done.returncode == 0, done
    with Host(folder) as h:
        state = h.finish(h.good("case_queue_run", queue=queue)["id"])
        assert state["state"] == "done" and state["result"]["ran"] == 1, state
        assert attempts(folder, queue) == ["1-1", "2-1", "2-2"] and frozen(folder, queue, [1]) == before
        old = json.loads((folder / "runs" / lost / "status.json").read_bytes())
        assert old["status"] == "interrupted" and old["elapsed_s"] > 0
        return "PASS recovery: a killed host blocks the queue until --recover-run, then only the lost case runs"


def worker_of(h, not_pid=0):
    deadline = time.monotonic() + 40
    while time.monotonic() < deadline:
        found = [p for p in psutil.Process(h.process.pid).children() if p.pid != not_pid and p.name() == engine.name]
        if found:
            return found[0]
        time.sleep(0.01)
    raise TimeoutError("worker")


def faults():
    folder = project("faults")
    with Host(folder) as h:
        cases = [dict(file="tank-a.fe", commands="no_such_command_b4"), dict(after="1", commands="g 1"), dict(file="tank-b.fe", commands=SLOW), dict(file="tank-c.fe", commands="g 1")]
        queue = h.good("case_queue_create", cases=cases, time_s=60, on_failure="stop")["queue_id"]
        state = h.finish(h.good("case_queue_run", queue=queue)["id"])
        assert state["result"]["failed"] == 1 and state["result"]["ran"] == 1 and attempts(folder, queue) == ["1-1"], state
        # Resume with skip and one retry: the failed case and its dependent stay held.
        job = h.good("case_queue_run", queue=queue, on_failure="skip", retry_once=True)["id"]
        h.refused("already running", "case_queue_run", queue=queue)
        wait_for(folder / "runs" / queue / "attempt-3-1.json")
        first = worker_of(h)
        first.kill()
        wait_for(folder / "runs" / queue / "attempt-3-2.json")
        worker_of(h, first.pid)
        assert h.good("job_cancel", id=job)["requested"]
        state = h.finish(job)
        assert attempts(folder, queue) == ["1-1", "3-1", "3-2"], state
        rows = {r["case"]: r["state"] for r in h.good("case_queue_check", queue=queue)["rows"]}
        assert rows == {"1": "failed", "2": "blocked", "3": "ready", "4": "ready"}, rows
        state = h.finish(h.good("case_queue_run", queue=queue)["id"])
        assert state["state"] == "partial" and state["result"]["completed"] == 2, state
        # A saved result that no longer matches is held, never replaced.
        done = record(folder, queue, "4")["run_id"]
        target = folder / "runs" / done / "results.json"
        target.write_bytes(target.read_bytes() + b" ")
        assert h.good("case_queue_check", queue=queue)["rows"][3]["state"] == "result_changed"
    return "PASS faults: failure keeps its dependent held, one retry after a lost worker, Stop starts nothing more"


def build():
    folder = project("build")
    # Another file with the same behaviour: extra bytes after the program image.
    other = out / "other" / engine.name
    other.parent.mkdir()
    other.write_bytes(engine.read_bytes() + b"b4")
    with Host(folder) as h:
        queue = h.good("case_queue_create", cases=[dict(file="tank-a.fe", commands="g 1")], time_s=20)["queue_id"]
    with Host(folder, worker=other) as h:
        row, = h.good("case_queue_check", queue=queue)["rows"]
        assert row["input_check"] == "Changed engine" and row["state"] == "changed", row
        h.refused("No case can run", "case_queue_run", queue=queue)
        return "PASS build: a different engine file holds every open case"


lanes = [reopen, mutate, moved, budget, recovery, faults, build]
bad = 0
with ThreadPoolExecutor(4) as pool:
    for lane, future in [(f, pool.submit(f)) for f in lanes]:
        if future.exception():
            bad += 1
            print("FAIL", lane.__name__, repr(future.exception())[:1800])
        else:
            print(future.result())
sys.exit(bad)
