"""SE-FIT A4: predicted family windows against identical cold inputs, real workers.

Run from a disposable directory that holds a copied fe/ folder:
  py -I check-predict.py HOST ENGINE TEMPLATE
TEMPLATE is a generated model.fe of fixture G (domed tank, gas sphere). The gas
radius becomes 0.7 because the tilted 0.4 bubble does not meet the convergence
schedule; the mesh is not refined, so this tests the prediction, not resolution.
All families run at once, each jump direction in its own family. A predicted
trace must run in order, so the longest family (gap, both directions) sets the
time, about five minutes. Then run check-family-csv.py on the printed folder.
"""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading

host, engine, template = (Path(p).resolve(strict=True) for p in sys.argv[1:4])
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
text = template.read_text(encoding="utf-8")
design = json.JSONDecoder().raw_decode(text.split("/* evolver-design 1")[-1].lstrip())[0]
design["study"].update(refinements=0, conjugate_gradient=True, tolerance="1e-6")
for feature in design["features"]:
    if feature["name"] == "Gas":
        feature["dims"]["radius"] = "0.7"
SPEC = dict(design=design, gas="Gas", axis="z", plane=0.8, tolerance=1e-4, bracket=[1, 9], width=0.5,
            geometry="tank", max_widenings=1, attempt_s=200, silence_s=150)
out = Path(tempfile.mkdtemp(prefix="predict-", dir=Path.cwd()))
print(out, flush=True)


def family(name, angles, **more):
    project = out / name
    project.mkdir()
    with subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", project,
                           "--toolsets", "core,design,jobs"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, text=True, encoding="utf-8") as server:
        timer = threading.Timer(540, server.kill)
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
                assert not index, name + ": server ended"

            request(1, "initialize", dict(protocolVersion="2025-11-25", capabilities={},
                                          clientInfo=dict(name="predict-test", version="1")))
            request(None, "notifications/initialized", {})
            started = request(2, "tools/call", dict(name="limit_family_find", arguments=dict(SPEC, angles=angles, **more)))
            job = started.get("structuredContent", {}).get("id")
            assert job, started
            state, index = "running", 2
            while state in ("queued", "running"):
                index += 1
                state = request(index, "tools/call", dict(name="job_wait", arguments=dict(id=job, timeout_s=20)))["structuredContent"]["state"]
            server.stdin.close()
            server.wait(timeout=20)
        finally:
            timer.cancel()
            if server.poll() is None:
                server.kill()
    report, = project.glob("runs/*/family.json")
    result = json.loads(report.read_bytes())
    searches = {}
    for path in project.glob("runs/*/limit-search.json"):
        search = json.loads(path.read_bytes())
        searches[search["search_id"]] = search
    for row in result["rows"]:
        audit(project, row, searches)
        print(f"{name}: {row['trace']} {row['angle']} {row['status']} {row['branch']} [{row['lower']}, {row['upper']}]"
              f" {row['probes']} probes: " + " -> ".join(d["step"] for d in row["decisions"]), flush=True)
    return project, result["rows"], searches


def windows(row):
    return [d for d in row["decisions"] if d["step"] not in ("accepted", "unresolved")]


def own(row, searches):
    """The row's searches in launch order, from its attempt references."""
    return [searches[i] for i in dict.fromkeys(a.split("/")[0] for a in row["attempts"])]


def audit(project, row, searches):
    """Every window is recorded, starts with both endpoints and never loads a dump."""
    mine, steps = own(row, searches), windows(row)
    assert len(mine) == len(steps) == row["searches"], row
    assert row["probes"] == len(row["attempts"]) == sum(len(s["attempts"]) for s in mine)
    branch = None
    for search, step in zip(mine, steps):
        spec = search["spec"]
        assert spec["family"]["case"] == row["case"] and spec["start"] == "cold"
        ends = [step["lower"], step["upper"]]
        assert [spec["parameter"]["lower"], spec["parameter"]["upper"]] == ends and step["reason"]
        # Only a fallback may change the branch inside one case.
        assert branch is None or (spec["branch"] != branch) == (step["step"] == "fallback")
        branch = spec["branch"]
        assert {p["bond"] for p in search["probes"][:2]} == set(ends) and len(search["probes"]) >= 2
        for probe in search["probes"]:
            folder = project / "runs" / probe["run_id"]
            model, commands = ((folder / f).read_text(encoding="utf-8") for f in ("model.fe", "run.cmd"))
            assert ".dmp" not in model + commands and "load" not in commands
            assert float(re.search(r"^\s*parameter\s+bond_\w+\s*=\s*(\S+)", model, re.M).group(1)) in (float(probe["bond"]), -float(probe["bond"]))
            assert (folder / "solved.dmp").is_file()
    assert branch == row["branch"]


def interval(row):
    assert row["status"] == "done", row
    return float(row["lower"]), float(row["upper"])


def overlap(a, b):
    (a, b), (c, d) = interval(a), interval(b)
    return max(a, c) <= min(b, d)


def samples(run, angle):
    return {p["bond"]: (p["extreme"], p["energy"]) for s in run[2].values()
            if s["spec"]["family"]["angle"] == angle for p in s["probes"]}


SMOOTH = [0, 20, 30]
with ThreadPoolExecutor(8) as pool:
    colds = {a: pool.submit(family, f"cold-{a}", [a], predict=False) for a in [*SMOOTH, 65]}
    smooth = pool.submit(family, "smooth", SMOOTH)
    jumps = [pool.submit(family, "jump-" + t, [0, 65], traces=t) for t in ("forward", "reverse")]
    gap = pool.submit(family, "gap", [0, 90, 350], traces="both")
    colds = {a: f.result() for a, f in colds.items()}
    smooth, jumps, gap = smooth.result(), [f.result() for f in jumps], gap.result()
cold = {a: run[1][0] for a, run in colds.items()}

# Smooth family: every later case is accepted from its predicted window.
rows = smooth[1]
for previous, row in zip(rows, rows[1:]):
    assert [d["step"] for d in row["decisions"]] == ["predicted", "accepted"], row
    assert row["decisions"][0]["source_case"] == previous["case"] and row["branch"] == "cold-0"
assert all(overlap(row, cold[a]) for a, row in zip(SMOOTH, rows))
predicted, independent = sum(r["probes"] for r in rows), sum(cold[a]["probes"] for a in SMOOTH)
assert predicted < independent, (predicted, independent)
print(f"PASS smooth family: {predicted} probes predicted, {independent} cold, all intervals overlap")
# A probe at the same angle and Bo gives the same digits in both families, so
# nothing from the previous angle reached the predicted worker.
shared = 0
for a, run in list(colds.items())[1:]:
    for other in (smooth, *jumps):
        mine, theirs = samples(run, str(a)), samples(other, str(a))
        for bond in mine.keys() & theirs.keys():
            assert mine[bond] == theirs[bond], (a, bond, mine[bond], theirs[bond])
            shared += 1
assert shared
print(f"PASS {shared} shared probes reproduce the cold values exactly")

# Jump: each direction falls back visibly and keeps both branch histories.
for jump, trace, last in zip(jumps, ("forward", "reverse"), ("65", "0")):
    start, row = jump[1]
    assert start["trace"] == row["trace"] == trace and row["angle"] == last
    assert [d["step"] for d in start["decisions"]] == ["cold", "accepted"] and start["branch"] == "cold-0"
    assert [d["step"] for d in row["decisions"]] == ["predicted", "widened", "fallback", "accepted"], row
    fallback = row["decisions"][2]
    assert [float(fallback["lower"]), float(fallback["upper"])] == SPEC["bracket"] and "limit" in fallback["reason"]
    assert row["branch"] == "cold-1" and interval(row) == interval(cold[int(last)])
    history = own(row, jump[2])
    assert [s["spec"]["branch"] for s in history] == ["cold-0", "cold-0", "cold-1"]
    assert [s["state"] for s in history] == ["not_bracketed", "not_bracketed", "done"]
    print(f"PASS jump {trace}: '{fallback['reason']}', cold-0 and cold-1 histories kept")

# Gap: no event at 90 degrees. The next case on each trace inherits nothing from it.
assert [(r["trace"], r["angle"]) for r in gap[1]] == [("forward", a) for a in ("0", "90", "350")] + [("reverse", a) for a in ("350", "90", "0")]
for first, missing, after in (gap[1][:3], gap[1][3:]):
    interval(first)
    assert missing["status"] == "unresolved" and missing["lower"] is None and missing["upper"] is None and missing["reason"]
    assert [d["step"] for d in missing["decisions"]] == ["predicted", "widened", "fallback", "unresolved"], missing
    assert [d["step"] for d in after["decisions"]] == ["cold", "accepted"] and after["branch"] == "cold-1"
    assert "source_case" not in after["decisions"][0]
    assert [float(after["decisions"][0][k]) for k in ("lower", "upper")] == SPEC["bracket"]
    interval(after)
    print(f"PASS gap {missing['trace']}: '{missing['reason']}'; next case cold: '{after['decisions'][0]['reason']}'")
