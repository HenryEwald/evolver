"""SE-FIT C1: mesh_target_check on the real engine, compared with the CLI.

Run from a disposable directory that holds a copied fe/ folder:
  py check-mesh-target.py HOST ENGINE CLI
Takes a few seconds. fe/mound.fe is the coarse fixture: its table facets carry
constraint 1 and are not part of the free surface.
"""
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading

host, engine, cli = (Path(p).resolve(strict=True) for p in sys.argv[1:4])
if (Path.cwd() / ".git").exists() or not Path("fe/mound.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
out = Path(tempfile.mkdtemp(prefix="mesh-", dir=Path.cwd()))
(out / "fe").mkdir()
for name in ("mound.fe", "cube.fe"):
    (out / "fe" / name).write_bytes(Path("fe", name).read_bytes())
process = subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", out, "--toolsets", "core,design,jobs"],
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
timer = threading.Timer(120, process.kill)
timer.start()
index = passed = 0


def send(packet):
    print(json.dumps(dict(jsonrpc="2.0", **packet)), file=process.stdin, flush=True)


def request(method, params):
    global index
    index += 1
    send(dict(id=index, method=method, params=params))
    for line in process.stdout:
        reply = json.loads(line)
        if reply.get("id") == index:
            assert "result" in reply, reply
            return reply["result"]
    raise RuntimeError("Host exited before reply")


def call(tool, **arguments):
    return request("tools/call", dict(name=tool, arguments=arguments))


def good(tool, **arguments):
    reply = call(tool, **arguments)
    assert not reply.get("isError"), reply
    return reply["structuredContent"]


def check(ok, text, detail=""):
    global passed
    print(("PASS " if ok else "FAIL ") + text, detail, flush=True)
    assert ok, detail
    passed += 1


def cli_measure(file, setup, wall):
    """Same relaxation typed by hand in the CLI, then the engine's own aggregates."""
    script = f"""{setup}
previous := 0; steps := 0;
do {{ previous := total_energy; g; steps := steps + 1 }} while (steps < 2000 and abs(previous - total_energy) > 1e-6);
printf "IND %d %d %d %.17g %d\\n", facet_count, sum(facet, {wall}),
 sum(edge ee, sum(ee.facet, {wall}) > 0), max(edge ee where sum(ee.facet, {wall}) > 0, ee.length),
 sum(vertex vv, sum(vv.facet, {wall}) > 0);
q
q
"""
    text = subprocess.run([cli, out / "fe" / file], input=script, capture_output=True, text=True, timeout=60,
                          env=dict(os.environ, EVOLVERPATH=str(out / "fe"))).stdout
    found = re.search(r"IND (\d+) (\d+) (\d+) (\S+) (\d+)", text)
    assert found, text[-1500:]
    return int(found[1]), int(found[2]), int(found[3]), float(found[4]), int(found[5])


try:
    request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="c1", version="1")))
    send(dict(method="notifications/initialized", params={}))
    session = good("session_open", model=str(out / "fe" / "mound.fe"))
    session = session["session"]

    def target(**arguments):
        return good("mesh_target_check", session=session, tolerance=1e-6, **arguments)

    WALL = "fixed == 0 and not on_constraint 1"
    coarse = target(max_free_edge=0.1, facet_cap=100000)
    s, r = coarse["selection"], coarse["resolution"]
    independent = cli_measure("mound.fe", "", WALL)
    mine = (coarse["facet_cap"]["facets"], s["free_facets"], s["free_edges"], float(r["actual"]), s["free_vertices"])
    check(mine == independent, "mound: counts and longest free edge equal the CLI exactly", f"{mine} {independent}")
    check(coarse["energy"]["result"] == "pass" and coarse["outcome"] == "incomplete" and coarse["cause"] == "resolution",
          "coarse mesh with converged energy is incomplete", coarse["reason"])
    check(s["free_facets"] < coarse["facet_cap"]["facets"], "the table facets are outside the free selection")

    # Repeated checks must see one shape for the exact boundaries. With zero
    # motion scale the relaxation step leaves the surface unchanged.
    good("engine_command", session=session, command="m 0")
    still = target(max_free_edge=0.1, facet_cap=100000)
    actual = float(still["resolution"]["actual"])
    check(target(max_free_edge=actual, facet_cap=100000)["outcome"] == "complete", "longest edge exactly equal to the target passes", actual)
    check(target(max_free_edge=math.nextafter(actual, 0), facet_cap=100000)["outcome"] == "incomplete", "one ulp below the longest edge fails")
    count = still["selection"]["free_vertices"]
    check(target(min_free_vertices=count, facet_cap=100000)["outcome"] == "complete", "vertex count equal to the minimum passes", count)
    check(target(min_free_vertices=count + 1, facet_cap=100000)["cause"] == "resolution", "one vertex short fails")
    facets = still["facet_cap"]["facets"]
    check(target(max_free_edge=actual, facet_cap=facets)["outcome"] == "complete", "facet count equal to the cap passes", facets)
    capped = target(max_free_edge=0.1, facet_cap=4 * facets - 1)
    check(capped["energy"]["result"] == "pass" and capped["outcome"] == "incomplete" and capped["cause"] == "facet_cap" and capped["facet_cap"]["blocks_refinement"],
          "hard cap is incomplete although the energy passes", capped["reason"])
    over = target(max_free_edge=actual, facet_cap=facets - 1)
    check(over["resolution"]["result"] == "pass" and over["outcome"] == "incomplete" and over["cause"] == "facet_cap", "a mesh over the cap is incomplete although its target passes")
    good("engine_command", session=session, command="set facet fixed")
    empty = target(max_free_edge=0.1, facet_cap=100000)
    check(empty["outcome"] == "unknown" and empty["cause"] == "empty_selection" and empty["resolution"]["actual"] is None, "an empty selection is unknown")

    # The coarse fixture reaches each target by itself after refinement.
    for rule, value in (("max_free_edge", 0.25), ("min_free_vertices", 100)):
        opened = good("session_open", model=str(out / "fe" / "mound.fe"))
        session = opened["session"]
        outcomes = []
        for _ in range(5):
            result = target(**{rule: value}, facet_cap=100000)
            outcomes.append(result["outcome"])
            if result["outcome"] == "complete":
                break
            assert result["cause"] == "resolution", result
            good("engine_command", session=session, command="r")
        check(outcomes[0] == "incomplete" and outcomes[-1] == "complete", f"coarse mound reaches {rule} {value} after refinement",
              f"{len(outcomes) - 1} refinements, actual {result['resolution']['actual']}")
        good("session_close", session=session)
    for bad in (dict(facet_cap=10), dict(max_free_edge=1, min_free_vertices=1, facet_cap=10), dict(max_free_edge=0, facet_cap=10), dict(max_free_edge=1, facet_cap=0)):
        opened = good("session_open", model=str(out / "fe" / "cube.fe"))
        session = opened["session"]
        assert call("mesh_target_check", session=session, **bad).get("isError"), bad
        good("session_close", session=session)
    check(True, "missing, double, zero and capless targets are refused")
    print(f"{passed} checks passed; {out}")
finally:
    timer.cancel()
    process.kill()
