"""D-228 fault injection. Run from an ignored build folder with copied fe/."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import threading
import time

parser = argparse.ArgumentParser()
for name in ("gui", "engine", "server"):
    parser.add_argument(name, type=lambda x: Path(x).resolve(strict=True))
args = parser.parse_args()
cwd = Path.cwd()
if not (cwd / "fe/cube.fe").is_file() or (cwd / ".git").exists():
    raise RuntimeError("Use a private build fixture with copied fe/")
out = Path(tempfile.mkdtemp(prefix="interruption-", dir=cwd))
print(out, flush=True)


def recover(path):
    return subprocess.run([args.server, "--project", path.parents[2],
                           "--recover-run", path.parent.name,
                           "--reason", "Disposable limit-search interruption test"],
                          capture_output=True, text=True, timeout=10)


with subprocess.Popen([args.gui, "-qwindowgeometry", "1600x960+-4000+-4000",
                       "--engine", args.engine, "--directory", ".", "--model",
                       "fe/cube.fe", "--verify-limit-search", out]) as host:
    try:
        deadline = time.monotonic() + 90
        while time.monotonic() < deadline and host.poll() is None:
            if len(list(out.glob("*/runs/*/mapping.json"))) == 2:
                break
            time.sleep(0.1)
        else:
            raise RuntimeError("No private probe reached mapped source")
        paths = list(out.glob("*/runs/*/status.json"))
        original = {p: p.read_bytes() for p in paths}
        records = [json.loads(b) for b in original.values()]
        assert {r["run_kind"] for r in records} == {"limit_search", "limit_search_probe"}
        assert all(r["owner"]["pid"] == host.pid and r["status"] == "queued" for r in records)
        refusal = recover(paths[0])
        assert refusal.returncode and "still running" in refusal.stderr, refusal
        print("PASS live owner refused")
    finally:
        # Only terminate this script's disposable child, never an existing GUI.
        if host.poll() is None:
            host.kill()
        host.wait(timeout=15)

project = paths[0].parents[2]
model = next(project.glob("runs/*/model.fe")).read_text(encoding="utf-8")
design = json.JSONDecoder().raw_decode(model.split("/* evolver-design 1")[-1].lstrip())[0]


def restart(seconds, blocked):
    # A separate host must reread the durable budget on every launch.
    with subprocess.Popen([args.server, "--mode", "headless", "--engine", args.engine,
                           "--project", project, "--job-hours", str(seconds / 3600),
                           "--toolsets", "core,design,jobs"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as server:
        timer = threading.Timer(45, server.kill)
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
                                           clientInfo=dict(name="interruption-test", version="1")))
            request(None, "notifications/initialized", {})
            spec = dict(design=design, gas="gas", axis="z", plane=0.413, bracket=[-1, 1],
                        width=0.0625, silence_s=0.01, attempt_s=0.01, retries=1)
            result = request(2, "tools/call", dict(name="limit_search_find", arguments=spec))
            if blocked:
                assert result.get("isError") and "over_budget" in str(result), result
            else:
                job = result["structuredContent"]["id"]
                done = request(3, "tools/call", dict(name="job_wait", arguments=dict(id=job, timeout_s=20)))
                assert done["structuredContent"]["state"] == "failed", done
            server.stdin.close()
            assert server.wait(timeout=10) == 0
        finally:
            timer.cancel()
            if server.poll() is None:
                server.kill()


restart(3600, True)
print("PASS unrecovered project blocks new search")
charged = 0
for path, data in original.items():
    assert path.read_bytes() == data
    backup = path.with_name("status.original.json")
    assert not backup.exists()
    result = recover(path)
    assert result.returncode == 0, result.stderr
    status = json.loads(path.read_bytes())
    assert backup.read_bytes() == data and status["status"] == "interrupted"
    assert status["elapsed_s"] == status["recovery"]["charged_s"] > 0
    charged += status["elapsed_s"]
    assert not path.with_name("limit-search.json").exists()
    assert recover(path).returncode and backup.read_bytes() == data
    print("PASS", status["run_kind"], status["elapsed_s"], "s, original preserved, repeat refused")

restart(charged * 0.99, True)
restart(charged + 60, False)
report, = project.glob("runs/*/limit-search.json")
search = json.loads(report.read_bytes())
assert len(search["attempts"]) == 2 and all(a["attempt"] == 1 for a in search["attempts"])
assert len(search["probes"]) == 2 and all(p["verdict"] == "hard_deadline" for p in search["probes"])
for path in project.glob("runs/*/status.json"):
    if path not in original:
        status = json.loads(path.read_bytes())
        assert status["status"] == "failed", status
print("PASS recovery charge enforced on restart, new deadline failure settled without replacement")
