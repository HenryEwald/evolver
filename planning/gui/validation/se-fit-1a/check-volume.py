"""SE-FIT A2.1: gas volume limit search with real private workers.

Run from a disposable directory that holds a copied fe/ folder:
  py -I check-volume.py HOST ENGINE CLI TEMPLATE [REFINEMENTS]
TEMPLATE is a generated model.fe of fixture G (domed tank, gas sphere).
REFINEMENTS defaults to 0 (about a minute); 1 is the real fixture G mesh and
takes several minutes because each solve needs about 70 s.
A pilot measures both endpoint extremes; the plane is their midpoint. Then
three independent hosts run at once: rising max z, falling min z and a signed
Bo search (regression). A separate CLI replays both bracket runs.
"""
from concurrent.futures import ThreadPoolExecutor
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading

host, engine, cli, template = (Path(p).resolve(strict=True) for p in sys.argv[1:5])
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
model = template.read_text(encoding="utf-8")
design = json.JSONDecoder().raw_decode(model.split("/* evolver-design 1")[-1].lstrip())[0]
design["gravity"]["bond"] = "0"
design["study"]["refinements"] = int(sys.argv[5]) if len(sys.argv) > 5 else 0
out = Path(tempfile.mkdtemp(prefix="volume-", dir=Path.cwd()))
print(out, flush=True)
LO, HI, WIDTH = 0.2, 0.35, 0.02


def search(name, **changes):
    project = out / name
    project.mkdir()
    spec = dict(design=design, gas="Gas", parameter="gas_volume", axis="z", plane=0,
                bracket=[LO, HI], width=WIDTH, attempt_s=400, silence_s=300)
    spec.update(changes)
    with subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", project,
                           "--toolsets", "core,design,jobs"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as server:
        timer = threading.Timer(1100, server.kill)
        timer.start()
        try:
            def request(index, method, params):
                packet = dict(jsonrpc="2.0", method=method, params=params)
                if index:
                    packet["id"] = index
                print(json.dumps(packet), file=server.stdin, flush=True)
                for line in server.stdout if index else ():
                    reply = json.loads(line)
                    if reply.get("id") == index:
                        assert "result" in reply, reply
                        return reply["result"]

            request(1, "initialize", dict(protocolVersion="2025-11-25", capabilities={},
                                          clientInfo=dict(name="volume-test", version="1")))
            request(None, "notifications/initialized", {})
            started = request(2, "tools/call", dict(name="limit_search_find", arguments=spec))
            job = started["structuredContent"].get("id")
            assert job, started
            state, index = "running", 2
            while state in ("queued", "running"):
                index += 1
                reply = request(index, "tools/call", dict(name="job_wait", arguments=dict(id=job, timeout_s=20)))
                state = reply["structuredContent"]["state"]
            server.stdin.close()
            server.wait(timeout=20)
        finally:
            timer.cancel()
            if server.poll() is None:
                server.kill()
    report, = project.glob("runs/*/limit-search.json")
    return project, json.loads(report.read_bytes())


def rows_of(result):
    return sorted(result["probes"], key=lambda r: float(r.get("value", r.get("bond"))))


def check_volume(project, result):
    assert result["state"] == "done" and result["qualified"], (result["state"], result["reason"])
    assert result["parameter"] == "gas_volume" and result["units"]["value"] == "L0^3"
    bracket = result["bracket"]
    lower, upper = float(bracket["lower"]), float(bracket["upper"])
    assert 0 < upper - lower <= WIDTH and bracket["lower_run"] != bracket["upper_run"]
    for row in result["probes"]:
        wanted, solved = float(row["value"]), float(row["gas_volume"])
        mapping = json.loads((project / "runs" / row["run_id"] / "mapping.json").read_bytes())
        assert float(mapping["gas_volume"]) == wanted and row["converged"]
        assert math.isclose(float(mapping["radius"]), (3 * wanted / 4 / math.pi) ** (1 / 3), rel_tol=1e-15)
        assert math.isclose(float(mapping["generated_target"]), wanted, rel_tol=1e-14)
        assert math.isclose(solved, wanted, rel_tol=1.1e-8)
    # Separate process: reload the recorded source and commands of both runs.
    for value, run in ((lower, bracket["lower_run"]), (upper, bracket["upper_run"])):
        folder = project / "runs" / run
        row, = (r for r in result["probes"] if r["run_id"] == run)
        assert float(row["value"]) == value
        text = (folder / "run.cmd").read_text() + (
            'printf "CHECK %21.17g %21.17g\\n", body[1].target, body[1].volume;\n'
            'foreach body[1].facet ff do foreach ff.vertex vv do printf "Z %21.17g\\n", vv.z;\nq\nq\n')
        done = subprocess.run([cli, "-x", "model.fe"], cwd=folder, input=text, capture_output=True, text=True, timeout=400)
        target, volume = map(float, re.search(r"CHECK\s+(\S+)\s+(\S+)", done.stdout).groups())
        z = [float(x) for x in re.findall(r"^Z\s+(\S+)", done.stdout, re.M)]
        assert math.isclose(target, value, rel_tol=1e-14) and math.isclose(volume, value, rel_tol=1.1e-8)
        print("  replay", run, "target", target, "volume", volume, "z", min(z), max(z), flush=True)
        yield run, min(z), max(z)


_, pilot = search("pilot")
assert pilot["state"] == "not_bracketed", pilot["state"]


def coordinate(row, name):
    return float(row["extent"][name]["z"])


ends = [[coordinate(r, k) for r in rows_of(pilot)] for k in ("max", "min")]
print("endpoint max z", ends[0], "min z", ends[1], flush=True)
assert ends[0][0] < ends[0][1] and ends[1][0] > ends[1][1]
with ThreadPoolExecutor(3) as pool:
    jobs = dict(
        rising=pool.submit(search, "rising", plane=sum(ends[0]) / 2),
        falling=pool.submit(search, "falling", plane=sum(ends[1]) / 2, extreme="min", sense="falling"),
        bond=pool.submit(search, "bond", parameter="signed_bond", bracket=[-1, 1], plane=sum(ends[0]) / 2, width=0.5))
    done = {k: f.result() for k, f in jobs.items()}
    replays = {k: pool.submit(lambda k=k: list(check_volume(*done[k]))) for k in ("rising", "falling")}
for name in ("rising", "falling"):
    project, result = done[name]
    print(name, result["state"], result["reason"], json.dumps(result.get("bracket")), len(result["probes"]), "probes", flush=True)
    for run, zmin, zmax in replays[name].result():
        row, = (r for r in result["probes"] if r["run_id"] == run)
        assert coordinate(row, "max") == zmax and coordinate(row, "min") == zmin, (row, zmin, zmax)
    print("PASS", name, "bracket, applied volumes and CLI replay")
_, bond = done["bond"]
print("bond", bond["state"], bond["reason"], json.dumps(bond.get("bracket")))
assert bond["parameter"] == "signed_bond" and all("bond" in r and "value" not in r for r in bond["probes"])
assert bond["state"] in ("done", "not_bracketed", "wrong_sense")
print("PASS signed Bo rows unchanged")
