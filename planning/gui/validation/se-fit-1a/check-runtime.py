"""SE-FIT A2.2: runtime parameter limit search with real private workers.

Run from a disposable directory that holds a copied fe/ folder:
  py -I check-runtime.py HOST ENGINE CLI TEMPLATE
TEMPLATE is a generated model.fe of fixture G (domed tank, gas sphere). The
mesh is not refined, so the check takes about a minute; it tests the adapter,
not mesh resolution.
load_bo is the design's Bond expression, so its search over a signed range must
reproduce the signed Bo search exactly. bubble_r is the sphere radius, so its
probes regenerate geometry; a separate CLI replays both of its bracket runs.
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
text = template.read_text(encoding="utf-8")
base = json.JSONDecoder().raw_decode(text.split("/* evolver-design 1")[-1].lstrip())[0]
base["study"]["refinements"] = 0
out = Path(tempfile.mkdtemp(prefix="runtime-", dir=Path.cwd()))
print(out, flush=True)


def design(name, value, **gravity):
    copy = json.loads(json.dumps(base))
    copy["parameters"] = [dict(id="p1", name=name, expression=value, runtime=True)]
    copy["gravity"].update(gravity)
    return copy


loaded = design("load_bo", "0.25", bond="load_bo")
sized = design("bubble_r", "0.4", bond="0")
for feature in sized["features"]:
    if feature["name"] == "Gas":
        feature["dims"]["radius"] = "bubble_r"
LOAD = dict(design=loaded, parameter="runtime_parameter", bracket=[-1, 1], width=1,
            runtime=dict(name="load_bo", unit="1", domain=[-2, 2]))
BOND = dict(design=loaded, bracket=[-1, 1], width=1)
SIZE = dict(design=sized, parameter="runtime_parameter", bracket=[0.36, 0.44], width=0.04,
            runtime=dict(name="bubble_r", unit="L0", domain=[0.1, 0.6]))


def search(name, spec, plane):
    project = out / name
    project.mkdir()
    spec = dict(gas="Gas", axis="z", plane=plane, attempt_s=200, silence_s=150, **spec)
    with subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", project,
                           "--toolsets", "core,design,jobs"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as server:
        timer = threading.Timer(300, server.kill)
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
                                          clientInfo=dict(name="runtime-test", version="1")))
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


def middle(result):
    assert result["state"] == "not_bracketed", (result["state"], result["reason"])
    ends = [float(r["extreme"]) for r in rows_of(result)]
    print("  endpoint max z", ends, flush=True)
    assert ends[0] != ends[1]
    return sum(ends) / 2, "rising" if ends[0] < ends[1] else "falling"


def check(project, result, spec):
    assert result["state"] == "done" and result["qualified"], (result["state"], result["reason"])
    declared, frozen = spec["runtime"], result["spec"]["parameter"]
    assert result["parameter"] == "runtime_parameter" and result["units"]["value"] == declared["unit"]
    assert (frozen["runtime_parameter"], frozen["unit"]) == (declared["name"], declared["unit"])
    assert [float(frozen["legal_lower"]), float(frozen["legal_upper"])] == declared["domain"]
    lower, upper = float(result["bracket"]["lower"]), float(result["bracket"]["upper"])
    assert 0 < upper - lower <= spec["width"] and result["bracket"]["lower_run"] != result["bracket"]["upper_run"]
    for row in result["probes"]:
        folder = project / "runs" / row["run_id"]
        mapping = json.loads((folder / "mapping.json").read_bytes())
        assert mapping["runtime_parameter"] == declared["name"] and mapping["value"] == row["value"] and row["converged"]
        found = re.search(rf"^\s*parameter\s+{declared['name']}\s*=\s*(\S+)", (folder / "model.fe").read_text(encoding="utf-8"), re.M | re.I)
        assert float(found.group(1)) == float(row["value"])


def replay(project, result, end):
    folder = project / "runs" / result["bracket"][end + "_run"]
    row, = (r for r in result["probes"] if r["run_id"] == folder.name)
    commands = (folder / "run.cmd").read_text() + (
        'printf "CHECK %21.17g %21.17g\\n", bubble_r, body[1].volume;\n'
        'foreach body[1].facet ff do foreach ff.vertex vv do printf "Z %21.17g\\n", vv.z;\nq\nq\n')
    done = subprocess.run([cli, "-x", "model.fe"], cwd=folder, input=commands, capture_output=True, text=True, timeout=200)
    radius, volume = map(float, re.search(r"CHECK\s+(\S+)\s+(\S+)", done.stdout).groups())
    top = max(float(z) for z in re.findall(r"^Z\s+(\S+)", done.stdout, re.M))
    assert radius == float(row["value"]) == float(result["bracket"][end])
    assert math.isclose(volume, 4 * math.pi * radius ** 3 / 3, rel_tol=1.1e-8) and top == float(row["extreme"])
    return f"{end} {folder.name}: bubble_r {radius}, volume {volume}, max z {top}"


with ThreadPoolExecutor(3) as pool:
    pilots = [pool.submit(search, "pilot-" + n, s, 5) for n, s in (("load", LOAD), ("size", SIZE))]
    (load_plane, load_sense), (size_plane, size_sense) = (middle(f.result()[1]) for f in pilots)
    load, bond, size = [pool.submit(search, n, dict(s, sense=sense), plane) for n, s, plane, sense in (
        ("load", LOAD, load_plane, load_sense), ("bond", BOND, load_plane, load_sense), ("size", SIZE, size_plane, size_sense))]
    load, bond, size = load.result(), bond.result(), size.result()
    for name, (project, result), spec in (("load_bo", load, LOAD), ("bubble_r", size, SIZE)):
        check(project, result, spec)
        print("PASS", name, json.dumps(result["bracket"]), len(result["probes"]), "probes", flush=True)
    pairs = [[(r.get("value", r.get("bond")), r["extreme"], r["energy"]) for r in rows_of(x)] for x in (load[1], bond[1])]
    assert pairs[0] == pairs[1] and all("bond" in r and "value" not in r for r in bond[1]["probes"]), pairs
    print("PASS load_bo reproduces the signed Bo search exactly")
    for line in pool.map(lambda end: replay(*size, end), ("lower", "upper")):
        print("PASS CLI replay", line)
