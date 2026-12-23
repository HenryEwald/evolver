"""Use check-grid.py's disposable directory, server, engine and template arguments."""
import csv
from hashlib import sha256
import psutil
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

retry = sys.argv[-1] == "--retry"
if retry:
    sys.argv.pop()
host, engine, template = (Path(p).resolve(strict=True) for p in sys.argv[1:])
assert not Path(".git").exists() and Path("fe/cube.fe").is_file()
model = template.read_text(encoding="utf-8")
design = json.JSONDecoder().raw_decode(model.split("/* evolver-design 1")[-1].lstrip())[0]
design["parameters"].append(dict(id="sweep-r", name="rr", expression="1", runtime=True))
spec = dict(design=design, parameters=[dict(name="rr", values=[1, 2])], start="cold")
if retry:
    spec["retry_once"] = True
project = Path(tempfile.mkdtemp(prefix="balance-", dir=Path.cwd()))
print(project, flush=True)
runs = project / "runs"


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def exercise(seconds, lane):
    before = set(runs.glob("*/status.json"))
    originals = {p: digest(p) for status in before for p in status.parent.iterdir() if p.is_file()}
    with subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", project,
                           "--engines", "4", "--job-hours", str(seconds / 3600),
                           "--toolsets", "core,design,jobs"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as server:
        timer = threading.Timer(40, server.kill)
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
                            return reply["result"]
                    raise RuntimeError("Server exited")

            def call(name, **args):
                result = request(2, "tools/call", dict(name=name, arguments=args))
                assert not result.get("isError"), result
                return result["structuredContent"]

            request(1, "initialize", dict(protocolVersion="2025-11-25", capabilities={},
                                         clientInfo=dict(name="grid-budget", version="1")))
            request(None, "notifications/initialized", {})
            jobs = [call("sweep_run", parallel=1, **spec)["id"] for _ in range(2 if lane == "pair" else 1)]
            if lane == "retry":
                while not any(b"/run.cmd" in f.read_bytes() for f in runs.glob("mcp-*/transcript.txt")):
                    assert server.poll() is None
                    time.sleep(.01)
                child, = [p for p in psutil.Process(server.pid).children() if Path(p.exe()).samefile(engine)]
                child.kill()
            if lane in ("stop", "stallstop"):
                while True:
                    info = call("job_status", id=jobs[0])
                    assert not info["ready"], info
                    if "solve" in info["message"]:
                        break
                    time.sleep(.01)
                if lane == "stallstop":
                    child, = [p for p in psutil.Process(server.pid).children() if Path(p.exe()).samefile(engine)]
                    child.suspend()
                assert call("job_cancel", id=jobs[0])["requested"]
            for job in jobs:
                info = call("job_wait", id=job, timeout_s=20)
                assert info["ready"], info
                if lane in ("stop", "stallstop"):
                    assert info["state"] == "cancelled" and not info.get("needs_confirmation"), info
                else:
                    assert info.get("confirmation_kind") == "over_budget", info
            if lane in ("pair", "single", "stallstop", "retry"):
                # Same host must retain settled charges after releasing the worker.
                another = call("sweep_run", parallel=1, **spec)["id"]
                denied = call("job_wait", id=another, timeout_s=5)
                assert denied.get("confirmation_kind") == "over_budget", denied
            server.stdin.close()
            assert server.wait(timeout=10) == 0
        finally:
            timer.cancel()
            if server.poll() is None:
                server.kill()

    assert all(digest(p) == expected for p, expected in originals.items())
    if lane == "stallstop":
        assert not child.is_running()
    added = set(runs.glob("*/status.json")) - before
    if lane == "exhausted":
        assert not added
        print("PASS exhausted, no allocation")
        return
    with (runs / "ledger.csv").open(newline="") as stream:
        ledger = list(csv.DictReader(stream))
    reports = [p.with_name("sweep.json") for p in added if p.with_name("sweep.json").exists()]
    assert len(added) == 2 * len(reports) + int(lane == "retry") and len(reports) == len(jobs), added
    charges = []
    for report in reports:
        assert json.loads(report.with_name("status.json").read_bytes())["elapsed_s"] == 0
        row, = json.loads(report.read_bytes())["rows"]
        expected = "stopped" if lane in ("stop", "stallstop") else "hard_deadline"
        assert row["watch_error"] == expected + " during solve", row
        point = runs / row["run_id"]
        entry, = [r for r in ledger if r["run_id"] == point.name]
        assert not entry["energy"] and entry["status"] == row["status"] in ("cancelled", "failed")
        status = json.loads((point / "status.json").read_bytes())
        assert status["elapsed_s"] == row["elapsed_s"] > 0
        assert status["engine_build"] == entry["engine_build"] == digest(engine)
        for name in ("model.fe", "run.cmd", "results.json", "transcript.txt"):
            assert status[name + "_sha256"] == digest(point / name)
        link = json.loads((point / "reservation.json").read_bytes())
        assert link["run_id"] == point.name and link["attempt_id"] == ("0.a2" if lane == "retry" else "0.a1")
        if lane == "retry":
            receipt = row["replaces"]
            assert link["replaces"] == receipt and receipt["attempt_id"] == "0.a1"
            failed = runs / receipt["run_id"]
            assert receipt["reason"] == "worker_exit during solve"
            assert digest(failed / "status.json") == receipt["status_sha256"]
            assert digest(failed / "results.json") == receipt["results_sha256"]
            assert json.loads((failed / "status.json").read_bytes())["elapsed_s"] == receipt["elapsed_s"] > 0
            assert [r["run_id"] for r in ledger] == [failed.name, point.name]
            charges.append(receipt["elapsed_s"])
        assert link["sweep_id"] == report.parent.name and link["spec_sha256"] == digest(report.with_name("spec.json"))
        assert link["commands_sha256"] == status["run.cmd_sha256"]
        if lane in ("stop", "stallstop"):
            assert entry["status"] == "cancelled"
        charges.append(row["elapsed_s"])
    print("CHARGES" if lane == "retry" else "PASS", lane, charges, flush=True)
    return charges


if retry:
    # Restart delay consumes wall time but the budget charges worker time.
    charges = exercise(5, "retry")
    exercise(5, "exhausted")
    exercise(sum(charges) - .01, "exhausted")
    assert sum(charges) <= 5, f"FIX-181: charged {sum(charges):.3f}s against 5s"
    print("PASS retry within shared budget")
    sys.exit(0)

# Carry real cleanup time across restarts. Two workers share four more seconds.
prior, = exercise(10, "stop")
pair = exercise(prior + 4, "pair")
assert 2.9 <= sum(pair) <= 4 and max(pair) < 2.5, pair
balance = prior + sum(pair)
single, = exercise(balance + 2, "single")
assert 1.45 <= single <= 2, single
exercise(balance + single - .01, "exhausted")
spent = balance + single
cleanup, = exercise(spent + 3, "stallstop")
assert 2.45 <= cleanup <= 3
exercise(spent + cleanup - .01, "exhausted")
