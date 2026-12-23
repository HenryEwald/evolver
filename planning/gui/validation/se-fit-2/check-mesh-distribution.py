"""SE-FIT C5: mesh_distribution on the real engine, compared with engine selections.

Run from a disposable directory that holds a copied fe/ folder:
  py check-mesh-distribution.py HOST ENGINE CLI
Takes a few seconds. Every bin and outlier is counted again by the engine with
sum(... where-condition ...): in the same session, and in a separate CLI that
repeats the evolution from the datafile.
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
out = Path(tempfile.mkdtemp(prefix="dist-", dir=Path.cwd()))
(out / "fe").mkdir()
for name in ("mound.fe", "cube.fe"):
    (out / "fe" / name).write_bytes(Path("fe", name).read_bytes())
process = subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", out, "--toolsets", "core,design,jobs"],
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
timer = threading.Timer(120, process.kill)
timer.start()
index = passed = 0
WALL = "fixed == 0 and not on_constraint 1"
KINDS = ("free_edge_length", "free_facet_area")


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


def selections(kind, edges, wall):
    """Engine expressions for below, each bin, above and the whole selection."""
    if kind == "free_edge_length":
        def total(test): return f"sum(edge ee, sum(ee.facet, {wall}) > 0 and {test})"
        value = "ee.length"
    else:
        def total(test): return f"sum(facet ff, ff.{wall.replace(' and not ', ' and not ff.')} and {test})"
        value = "ff.area"
    n = len(edges) - 1
    tests = [f"{value} < {edges[0]!r}"]
    tests += [f"{value} >= {edges[i]!r} and {value} {'<=' if i == n - 1 else '<'} {edges[i + 1]!r}" for i in range(n)]
    tests += [f"{value} > {edges[-1]!r}", "1"]
    return [f'printf "IND %d\\n", {total(t)}' for t in tests]


def mine(d):
    return [d["outliers"]["below"], *d["bins"]["counts"], d["outliers"]["above"], d["total"]]


def in_session(session, d, wall=WALL):
    path = (out / "ind.txt").as_posix()
    Path(path).unlink(missing_ok=True)
    good("engine_command", session=session, command="{ " + "; ".join(selections(d["quantity"], d["bins"]["edges"], wall)) + f' }} >>> "{path}"')
    return [int(x) for x in re.findall(r"IND (\d+)", Path(path).read_text())]


def in_cli(d, setup, wall=WALL):
    script = "\n".join([setup, *selections(d["quantity"], d["bins"]["edges"], wall), "q", "q", ""])
    text = subprocess.run([cli, out / "fe/mound.fe"], input=script, capture_output=True, text=True, timeout=60,
                          env=dict(os.environ, EVOLVERPATH=str(out / "fe"))).stdout
    return [int(x) for x in re.findall(r"IND (\d+)", text)]


try:
    request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="c5", version="1")))
    send(dict(method="notifications/initialized", params={}))
    session = good("session_open", model=str(out / "fe" / "mound.fe"))["session"]

    def measure(kind, **arguments):
        return good("mesh_distribution", session=session, quantity=kind, **arguments)

    good("engine_command", session=session, command="r; g 5")
    first = {k: measure(k, stage="after r") for k in KINDS}
    for k, d in first.items():
        check(mine(d) == in_session(session, d) == in_cli(d, "r; g 5") and d["total"] == d["selected"] > 0,
              f"{k}: every bin and the total equal the engine's selections, in the session and in the CLI", mine(d))
        check(d["outliers"]["total"] == 0 and d["stage"] == "after r" and d["units"] == ("model_length" if k == KINDS[0] else "model_length^2"), f"{k}: default bins hold every value; stage and units recorded")
        # Bins cut inside the data: outliers on both sides are counted, not dropped.
        s = d["statistics"]
        low, high = s["min"] + 0.3 * (s["max"] - s["min"]), s["min"] + 0.7 * (s["max"] - s["min"])
        cut = measure(k, bin_edges=[low, (low + high) / 2, high])
        check(mine(cut) == in_session(session, cut) == in_cli(cut, "r; g 5") and cut["outliers"]["below"] > 0 and cut["outliers"]["above"] > 0 and cut["total"] == d["total"],
              f"{k}: totals with outliers equal the engine's selections", mine(cut))
        # Exact boundaries, on values that the mesh really has.
        exact = measure(k, bin_edges=[s["min"], s["max"]])
        check(exact["bins"]["counts"] == [d["total"]] and exact["outliers"]["total"] == 0, f"{k}: smallest and largest value equal to the bin edges are inside")
        inside = measure(k, bin_edges=[math.nextafter(s["min"], 9), math.nextafter(s["max"], 0)])
        check(inside["outliers"]["below"] >= 1 and inside["outliers"]["above"] >= 1 and mine(inside) == in_session(session, inside), f"{k}: one ulp inside makes them outliers", mine(inside))
        edge = measure(k, bin_edges=[0, s["max"], 2 * s["max"]])
        check(edge["bins"]["counts"][1] >= 1 and mine(edge) == in_session(session, edge), f"{k}: a value on an inner edge is in the upper bin", mine(edge))

    # A later mesh edit: the same bins, another revision, no moved edges.
    before = first[KINDS[0]]
    good("engine_command", session=session, command="r")
    for k in KINDS:
        after = measure(k, bin_edges=first[k]["bins"]["edges"], stage="after a second r")
        check(after["bins"]["edges"] == first[k]["bins"]["edges"] and mine(after) != mine(first[k]) and mine(after) == in_session(session, after), f"{k}: a refined mesh is counted on the same bins", mine(after))
        check(int(after["state_revision"]) > int(first[k]["state_revision"]) and after["model_generation"] == first[k]["model_generation"], f"{k}: the earlier result names an older revision")
    # A vertex move keeps every element count but not the lengths.
    a = measure(KINDS[0], bin_edges=before["bins"]["edges"])
    good("engine_command", session=session, command='set vertex x x*1.5 where not fixed')
    b = measure(KINDS[0], bin_edges=before["bins"]["edges"])
    check(a["selected"] == b["selected"] and mine(a) != mine(b) and mine(b) == in_session(session, b), "a vertex move is seen without a relaxation step", mine(b))

    good("engine_command", session=session, command="set facet fixed")
    for k in KINDS:
        empty = measure(k, bin_edges=first[k]["bins"]["edges"])
        check(empty["empty"] and empty["total"] == empty["selected"] == 0 and set(empty["bins"]["counts"]) == {0} and empty["statistics"]["mean"] is None and mine(empty) == in_session(session, empty), f"{k}: an empty selection is empty, with no mean")
    check(measure(KINDS[0])["bins"]["edges"] == [], "an empty selection invents no bins")
    for bad in ([1], [0, 0], [1, 0], [0, "x"], list(range(300))):
        assert call("mesh_distribution", session=session, quantity=KINDS[0], bin_edges=bad).get("isError"), bad
    assert call("mesh_distribution", session=session, quantity="free").get("isError")
    check(True, "wrong bins and quantities are refused")
    print(f"{passed} checks passed; {out}")
finally:
    timer.cancel()
    process.kill()
