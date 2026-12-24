"""SE-FIT C2: mesh_cleanup on the real engine, compared with the CLI.

Run from a disposable directory that holds a copied fe/ folder:
  py check-mesh-cleanup.py HOST ENGINE CLI
Takes under a minute. Every session has its own host, and the cases run in
parallel. Fixtures are cube.fe (closed body) and mound.fe (constraint-1 table),
made irregular by dividing some edges and relaxing.
"""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading
import time
from urllib.parse import unquote, urlparse

host, engine, cli = (Path(p).resolve(strict=True) for p in sys.argv[1:4])
if (Path.cwd() / ".git").exists() or not Path("fe/mound.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
out = Path(tempfile.mkdtemp(prefix="cleanup-", dir=Path.cwd()))
lock = threading.Lock()
passed = 0
IRREGULAR = "r; r; g 5; refine edge ee where ee.id % 11 == 0 and ee.valence == 2 and not ee.on_constraint 1; g 5"
CUBE = IRREGULAR.replace(" and not ee.on_constraint 1", "")


def check(ok, text, detail=""):
    global passed
    with lock:
        print(("PASS " if ok else "FAIL ") + text, detail, flush=True)
        assert ok, detail
        passed += 1


def local(uri):
    return Path(unquote(urlparse(uri).path).lstrip("/"))


class Session:
    def __init__(self, name, model, setup, *options):
        self.dir = out / name
        (self.dir / "fe").mkdir(parents=True)
        for sample in Path("fe").glob("*.fe"):
            (self.dir / "fe" / sample.name).write_bytes(sample.read_bytes())
        self.index = 0
        self.process = subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", self.dir, "--toolsets", "core,design,jobs", *options],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
        self.timer = threading.Timer(150, self.process.kill)
        self.timer.start()
        self.request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="c2", version="1")))
        self.send(dict(method="notifications/initialized", params={}))
        self.id = self.good("session_open", model=str(self.dir / "fe" / model))["session"]
        if setup:
            self.command(setup)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.timer.cancel()
        self.process.kill()

    def send(self, packet):
        print(json.dumps(dict(jsonrpc="2.0", **packet)), file=self.process.stdin, flush=True)

    def reply(self, number):
        for line in self.process.stdout:
            answer = json.loads(line)
            if answer.get("id") == number:
                assert "result" in answer, answer
                return answer["result"]
        raise RuntimeError("Host exited before reply")

    def request(self, method, params):
        self.index += 1
        self.send(dict(id=self.index, method=method, params=params))
        return self.reply(self.index)

    def call(self, tool, **arguments):
        return self.request("tools/call", dict(name=tool, arguments=arguments))

    def good(self, tool, **arguments):
        answer = self.call(tool, **arguments)
        assert not answer.get("isError"), answer
        return answer["structuredContent"]

    def command(self, text):
        return self.good("engine_command", session=self.id, command=text, timeout_s=60)

    def clean(self, **arguments):
        answer = self.call("mesh_cleanup", session=self.id, **arguments)
        if "structuredContent" in answer:
            return answer["structuredContent"]
        for item in answer["content"]:
            if item.get("text", "").startswith("{"):
                return json.loads(item["text"])
        raise AssertionError(answer)

    def dump(self, name):
        path = self.dir / name
        self.command(f'recalc; dump "{path.as_posix()}"')
        return path


def surface(path):
    """Element lines of a dump, comments and original numbers dropped, each
    element numbered by its position. A reload closes gaps in the numbering."""
    text = re.sub(r"/\*.*?\*/", "", path.read_text(errors="replace"), flags=re.S)
    body = re.sub(r" original \d+", "", text[text.index("\nvertices"):].split("\nread")[0])
    order, kind, rows = {}, "", []
    for line in body.splitlines():
        words = line.split()
        if words and words[0] in ("vertices", "edges", "faces", "bodies"):
            kind = words[0]
        elif words and words[0].isdigit():
            order[kind, words[0]] = len(rows) + 1
            below = dict(edges=("vertices", 2), faces=("edges", 3), bodies=("faces", len(words) - 1)).get(kind, ("", 0))
            for i in range(1, 1 + below[1]):
                number = words[i].lstrip("-")
                if (below[0], number) not in order:
                    break       # the volume and other attributes of a body
                words[i] = ("-" if words[i][0] == "-" else "") + f"n{order[below[0], number]}"
            rows.append([kind] + words[1:])
    return rows


def same_surface(a, b):
    a, b = surface(a), surface(b)
    def near(x, y):
        try:
            return abs(float(x) - float(y)) <= 1e-12
        except ValueError:
            return x == y
    return len(a) == len(b) and all(len(p) == len(q) and all(map(near, p, q)) for p, q in zip(a, b))


def cli_metric(dump, short, angle, free):
    """The metric recomputed by the CLI from a checkpoint file."""
    script = f"""printf "IND %d %d %.17g %d %d %d %.17g\\n", sum(edge ee where sum(ee.facet, {free}) > 0, ee.length < {short}),
 sum(facet ff where {free}, 2*ff.area*min(ff.edge, length)/(ff.edge[1].length*ff.edge[2].length*ff.edge[3].length) < sin({angle}*pi/180)),
 abs(body[1].volume - 1), vertex_count - edge_count + facet_count, sum(edge, valence != 2), facet_count,
 min(facet ff where {free}, 2*ff.area*min(ff.edge, length)/(ff.edge[1].length*ff.edge[2].length*ff.edge[3].length))
q
q
"""
    text = subprocess.run([cli, dump], input=script, capture_output=True, text=True, timeout=60, env=dict(os.environ, EVOLVERPATH=str(Path("fe").resolve()))).stdout
    found = re.search(r"IND (\d+) (\d+) (\S+) (-?\d+) (\d+) (\d+)", text)
    assert found, text[-1500:]
    return int(found[1]), int(found[2]), float(found[3]), int(found[4]), int(found[5]), int(found[6])


def original(result):
    return local(result["original_checkpoint"]["file"])


def improves(name, model, setup, free, short, angle):
    with Session(name, model, setup) as s:
        r = s.clean(short_edge=short, poor_angle_deg=angle, max_trials=60)
        a, b = r.get("before"), r.get("after")
        check(r["outcome"] == "improved" and b["short_edges"] + b["poor_triangles"] < a["short_edges"] + a["poor_triangles"]
              and b["short_edges"] <= a["short_edges"] and b["poor_triangles"] <= a["poor_triangles"], f"{name}: the declared metric improves",
              f"{a and (a['short_edges'], a['poor_triangles'], a['facets'])} -> {b and (b['short_edges'], b['poor_triangles'], b['facets'])}; {r['trials_run']} trials, {r['restores_verified']} restores, {r['cause']} {r['reason']}")
        check(float(b["volume_error"]) <= 1e-3 and float(b["constraint_error"]) <= 1e-8 and float(b["smallest_free_angle_deg"]) >= float(a["smallest_free_angle_deg"]),
              f"{name}: volume, constraints and smallest angle hold", (b["volume_error"], b["constraint_error"], a["smallest_free_angle_deg"], b["smallest_free_angle_deg"]))
        old, new = original(r), local(r["current_checkpoint"]["file"])
        for row in (r["original_checkpoint"], r["current_checkpoint"]):
            assert hashlib.sha256(local(row["file"]).read_bytes()).hexdigest() == row["sha256"]
        p, q = cli_metric(old, short, angle, free), cli_metric(new, short, angle, free)
        check(p[:2] == (a["short_edges"], a["poor_triangles"]) and q[:2] == (b["short_edges"], b["poor_triangles"]) and p[5] == a["facets"] and q[5] == b["facets"],
              f"{name}: the CLI counts the same defects in both checkpoints", (p, q))
        check(p[3:5] == q[3:5] and abs(q[2] - float(b["volume_error"])) < 1e-7, f"{name}: topology and open edges are unchanged and the volume error agrees")
        check(same_surface(s.dump("final.dmp"), new), f"{name}: the live mesh is the current checkpoint")
        return r


def table(path):
    """Positions of the constraint-1 vertices."""
    return sorted(tuple(map(float, line.split()[1:4])) for line in path.read_text(errors="replace").splitlines() if re.match(r"\s*\d+\s+\S+\s+\S+\s+\S+.*constraints? 1\b", line) and "." in line)


def cube():
    improves("cube", "cube.fe", CUBE, "fixed == 0", 0.12, 25)


def mound():
    r = improves("mound", "mound.fe", IRREGULAR, "fixed == 0 and not on_constraint 1", 0.12, 25)
    a, b = table(original(r)), table(local(r["current_checkpoint"]["file"]))
    check(len(a) > 8 and a == b, "mound: every table and contact-line vertex is unmoved", len(a))


def wall():
    # The volume is a fixed quantity here, and the bubble rests on a one-sided floor.
    r = improves("wall", "wall.fe", "set vertex constraint 1; set edge constraint 1; set facet constraint 1; " + CUBE + "; g 20", "fixed == 0", 0.12, 25)
    touching = [sorted(tuple(w[1:4]) for w in surface(original(r) if k == 0 else local(r["current_checkpoint"]["file"])) if w[0] == "vertices" and abs(float(w[3]) + 0.05) < 1e-12) for k in (0, 1)]
    check(len(touching[0]) > 3 and touching[0] == touching[1], "wall: vertices resting on the one-sided floor are unmoved", len(touching[0]))


def regression():
    # Far too long a short edge: collapses cannot keep the smallest angle.
    with Session("regression", "cube.fe", "r; r; g 10") as s:
        before = s.dump("before.dmp")
        r = s.clean(short_edge=0.2, operations=["collapse"], max_trials=3, volume_tolerance=1e-6)
        check(r["outcome"] == "unchanged" and r["cause"] == "trial_limit" and r["restores_verified"] == 3, "regression: every worse trial is restored",
              [(t["cause"], t["edges"]) for t in r["trials"]])
        check(same_surface(s.dump("after.dmp"), before), "regression: the live mesh equals a dump taken before cleanup")


def inverted():
    with Session("inverted", "sheet.fe", "") as s:
        r = s.clean(short_edge=0.43, operations=["collapse"], max_trials=5)
        check(r["outcome"] == "unchanged" and r["restores_verified"] >= 1 and r["trials"][0]["cause"] == "orientation", "inverted: the engine's collapse inverts a facet and is restored", r["trials"])
        check(same_surface(s.dump("after.dmp"), original(r)), "inverted: the live mesh equals the checkpoint")


def recoverable():
    # A quantity that fails to evaluate once facets are gone.
    with Session("error", "guard.fe", CUBE + "; guard_count := facet_count - 1") as s:
        r = s.clean(short_edge=0.12, operations=["collapse"])
        check(r["outcome"] == "error" and r["cause"] == "engine_error" and r["restores_verified"] == 1, "recoverable error: the case stops after a verified restore", r["reason"])
        check(same_surface(s.dump("after.dmp"), original(r)), "recoverable error: the live mesh equals the checkpoint")


def halted():
    # The same quantity, only evaluated on load: the checkpoint of an accepted
    # trial cannot be loaded again, so the next rejected trial must halt.
    with Session("halt", "lazy.fe", CUBE + "; guard_count := facet_count - 1") as s:
        r = s.clean(short_edge=0.12, operations=["collapse"])
        check(r["outcome"] == "halted" and r["cause"] == "restore_failed" and r["trials"][-1]["result"] == "restore_failed" and r["after"] is None and original(r).is_file(),
              "failed restore: the case halts and keeps the original checkpoint", r["reason"])
        transcript = next(s.dir.glob("runs/mcp-*/transcript.txt")).read_text(errors="replace")
        check(transcript.count("delete edge[") and "delete edge[" not in transcript.split("ERROR 1263")[-1], "failed restore: no operation follows it")


def loop_halted():
    # The same failure inside mesh_loop: its reply must name the accepted state.
    with Session("loophalt", "lazy.fe", CUBE + "; guard_count := facet_count - 1") as s:
        r = s.call("mesh_loop", session=s.id, max_free_edge=0.5, facet_cap=5000, tolerance=0.01, max_cleanups=1, short_edge=0.12)
        r = next(json.loads(item["text"]) for item in r["content"] if item.get("text", "").startswith("{"))   # an error reply
        pass_ = r["cleanups"][0]
        check(r["cause"] == "cleanup_halted" and pass_["accepted"] >= 1, "loop: a failed restore after an accepted trial ends the run", r["reason"])
        kept = r["current_checkpoint"]
        check(hashlib.sha256(local(kept["file"]).read_bytes()).hexdigest() == kept["sha256"] and kept == pass_["current_checkpoint"] and local(kept["file"]).name == f"checkpoint-{pass_['accepted']}.dmp",
              "loop: the reply holds the last accepted checkpoint and its digest", kept["file"])


def allowance():
    # 72 s for the project: less than the 120 s a restore may otherwise take.
    with Session("allowance", "sheet.fe", "", "--job-hours", "0.02") as s:
        r = s.clean(short_edge=0.43, operations=["collapse"], max_trials=5, timeout_s=20)
        check(r["outcome"] == "unchanged" and r["restores_verified"] >= 1, "allowance: a short project allowance still verifies the restore", r["reason"])


def unrecorded():
    # A folder takes the record's name while the trials run.
    with Session("unrecorded", "cube.fe", CUBE) as s:   # 60 trials, three of them accepted
        s.index += 1
        s.send(dict(id=s.index, method="tools/call", params=dict(name="mesh_cleanup", arguments=dict(session=s.id, short_edge=0.2, poor_angle_deg=40, volume_tolerance=1e-5, max_trials=60))))
        end = time.time() + 60
        while time.time() < end and not list(s.dir.glob("runs/mesh-cleanup-*/checkpoint-0.dmp")):
            time.sleep(0.01)
        folder = next(s.dir.glob("runs/mesh-cleanup-*"))
        (folder / "cleanup.json").mkdir()
        answer = s.reply(s.index)
        r = answer["structuredContent"]
        check(r["record"] is None and r["record_error"] and "record" in answer["content"][0]["text"], "unrecorded: the lost record is reported", r["record_error"])
        check(r["trials_run"] > 40 and [t["trial"] for t in r["trials"]] == list(range(1, r["trials_run"] + 1)), "unrecorded: every trial is in the reply", (r["trials_run"], len(r["trials"])))
        check(r["outcome"] in ("unchanged", "improved") and local(r["current_checkpoint"]["file"]).is_file() and not [p for p in folder.iterdir() if p.suffix != ".dmp" and p.name != "cleanup.json"], "unrecorded: the outcome and checkpoint are kept, with no partial file", r["outcome"])


def cancelled():
    with Session("cancel", "cube.fe", "r; r; r; g 5; refine edge ee where ee.id % 11 == 0; g 3") as s:
        s.index += 1
        number = s.index
        s.send(dict(id=number, method="tools/call", params=dict(name="mesh_cleanup", arguments=dict(session=s.id, short_edge=0.06, poor_angle_deg=30, max_trials=200))))
        end = time.time() + 60
        while time.time() < end and not list(s.dir.glob("runs/mesh-cleanup-*/checkpoint-0.dmp")):
            time.sleep(0.002)
        while time.time() < end and not list(s.dir.glob("runs/mesh-cleanup-*/listing.txt")):
            time.sleep(0.001)   # the first trial is being measured
        s.send(dict(method="notifications/cancelled", params=dict(requestId=number, reason="test")))
        while time.time() < end and not list(s.dir.glob("runs/mesh-cleanup-*/cleanup.json")):
            time.sleep(0.05)
        time.sleep(0.3)
        r = json.loads(next(s.dir.glob("runs/mesh-cleanup-*/cleanup.json")).read_text())
        check(r["outcome"] == "cancelled" and r["cause"] == "stopped" and r["trials_run"] >= 1 and r["restores_verified"] >= 1, "cancel: Stop during a trial restores and ends as cancelled", (r["trials_run"], r["accepted"], r["restores_verified"]))
        check(same_surface(s.dump("after.dmp"), local(r["current_checkpoint"]["file"])), "cancel: the live mesh equals the last accepted checkpoint")


def acceptance(name, model, setup, look, short=0.2):
    # FIX-254 to 257 and 327: every trial is rejected, and the restore check must
    # still recognize the engine's own reload.
    with Session(name, model, setup) as s:
        before = s.dump("before.dmp")
        r = s.clean(short_edge=short, operations=["collapse"], max_trials=3)
        check(r["restores_verified"] >= 1 and r["outcome"] in ("unchanged", "improved"), f"{name}: rejected trials are restored and verified",
              (r["outcome"], r["cause"], r["reason"], [(t["result"], t["cause"], t["reason"]) for t in r["trials"]]))
        check(float(r["after"]["volume_error"]) <= 1e-3, f"{name}: the volumes keep their own baseline", r["after"]["volume_error"])
        text = before.read_text(errors="replace")
        check(re.search(look, text), f"{name}: the fixture has what it tests", look)
        if not r["accepted"]:
            check(same_surface(s.dump("after.dmp"), before), f"{name}: the live mesh equals a dump taken before cleanup")


def far():
    acceptance("far", "cube.fe", "r; r; g 10; set vertex x x+1000; set vertex y y+1000; set vertex z z+1000", r"\n\s*1\s+1000\.|\n\s*1\s+999\.")


def offset():
    acceptance("offset", "cube.fe", "r; r; body[1].volconst := 0.25; g 30", r"volconst\s+0?\.25")


def floor_hits():
    acceptance("floor", "wall.fe", "set vertex constraint 1; set edge constraint 1; set facet constraint 1; r; r; g 20", r"constraints?\s+1")


def boundary():
    acceptance("boundary", "cat.fe", "r; r; g 5", r"boundary\s+1", 0.5)


def renumbered():
    acceptance("renumbered", "three.fe", "dissolve body[1]; r; r", r"(?s)bodies.*\n\s*2\s.*\n\s*3\s", 0.4)


def omitted():
    # More quantities than one snapshot holds; the last one is fixed.
    with Session("omitted", "many.fe", "r; g 2") as s:
        r = s.clean(short_edge=0.12)
        check("outcome" not in r and "incomplete" in r["error"] and not list(s.dir.glob("runs/mesh-cleanup-*")), "omitted: a fixed quantity outside the snapshot refuses the cleanup", r)


def refused():
    with Session("refused", "cube.fe", "") as s:
        for bad in (dict(), dict(short_edge=0), dict(poor_angle_deg=60), dict(short_edge=1, operations=["pop"]), dict(short_edge=1, operations=["swap"]), dict(short_edge=1, max_trials=0)):
            assert "outcome" not in s.clean(**bad), bad
        s.command("quadratic")
        assert "linear" in s.clean(short_edge=1)["error"]
        check(not list(s.dir.glob("runs/mesh-cleanup-*")), "invalid rules and a quadratic model are refused before a checkpoint")


# A valid 4 by 4 flat sheet with a fixed rim. Edge 12-13 is the only short one, and
# moving both ends to its middle turns a neighbouring triangle over.
points = {5 * j + i + 1: [float(i), float(j)] for j in range(5) for i in range(5)}
points.update({7: [1.4, 1.8], 8: [1.4, 1.0], 12: [1.8, 2.1], 13: [1.9, 1.7], 17: [0.4, 2.8], 18: [2.3, 2.8]})
triangles = [t for j in range(4) for i in range(4) for a in [5 * j + i + 1] for t in ((a, a + 1, a + 6), (a, a + 6, a + 5))]
edges = {}
lines = []
for t in triangles:
    loop = []
    for p, q in zip(t, t[1:] + t[:1]):
        if (q, p) in edges:
            loop.append(-edges[q, p])
        else:
            loop.append(edges.setdefault((p, q), len(edges) + 1))
    lines.append(loop)
rim = {k for k in points if k <= 5 or k > 20 or k % 5 in (0, 1)}
Path("fe/sheet.fe").write_text("vertices\n" + "".join(f"{k} {x} {y} 0{' fixed' if k in rim else ''}\n" for k, (x, y) in points.items())
                               + "edges\n" + "".join(f"{n} {p} {q}{' fixed' if p in rim and q in rim else ''}\n" for (p, q), n in edges.items())
                               + "faces\n" + "".join(f"{n} {' '.join(map(str, f))}\n" for n, f in enumerate(lines, 1)))
source = Path("fe/cube.fe").read_text()
for name, kind in (("guard", "energy modulus 1e-9"), ("lazy", "info_only")):
    guard = f"parameter guard_count = -1000000\nquantity guard {kind} global_method facet_scalar_integral\nscalar_integrand: sqrt(facet_count - guard_count)\n"
    Path(f"fe/{name}.fe").write_text(re.sub(r"(?mi)^vertices", lambda m: guard + m[0], source, count=1))
floor = "constraint 1 nonnegative\nformula: z + 0.05\nquantity filled fixed = 1 global_method facet_vector_integral\nvector_integrand:\nq1: 0\nq2: 0\nq3: z\n"
floor = re.sub(r"(?mi)^vertices", lambda m: floor + m[0], source, count=1)
Path("fe/wall.fe").write_text(re.sub(r"(?mi)^(1\s+1 2 3 4 5 6)\s+volume\s+1", r"\1", floor))
many = "".join(f"quantity extra{n} info_only method facet_area global\n" for n in range(90)) + "quantity held fixed = 1 global_method facet_vector_integral\nvector_integrand:\nq1: 0\nq2: 0\nq3: z\n"
Path("fe/many.fe").write_text(re.sub(r"(?mi)^vertices", lambda m: many + m[0], source, count=1))
# Three separate cubes of sides 3, 1 and 2 with free volumes.
parts = dict(vertices=[], edges=[], faces=[], bodies=[])
for n, side in enumerate((3, 1, 2)):
    parts["vertices"] += [f"{8*n+k} {10*n+side*x} {side*y} {side*z}" for k, (x, y, z) in enumerate(((0,0,0), (1,0,0), (1,1,0), (0,1,0), (0,0,1), (1,0,1), (1,1,1), (0,1,1)), 1)]
    parts["edges"] += [f"{12*n+k} {8*n+p} {8*n+q}" for k, (p, q) in enumerate(((1,2), (2,3), (3,4), (4,1), (5,6), (6,7), (7,8), (8,5), (1,5), (2,6), (3,7), (4,8)), 1)]
    parts["faces"] += [f"{6*n+k} " + " ".join(str(e + 12*n if e > 0 else e - 12*n) for e in f) for k, f in enumerate(((1,10,-5,-9), (2,11,-6,-10), (3,12,-7,-11), (4,9,-8,-12), (5,6,7,8), (-4,-3,-2,-1)), 1)]
    parts["bodies"] += [f"{n+1} " + " ".join(str(6*n+k) for k in range(1, 7))]
Path("fe/three.fe").write_text("".join(f"{k}\n" + "\n".join(v) + "\n" for k, v in parts.items()))
failures = []
with ThreadPoolExecutor(4) as pool:
    for case, future in [(f, pool.submit(f)) for f in (cube, mound, wall, regression, inverted, recoverable, halted, cancelled, refused, far, offset, floor_hits, boundary, renumbered, omitted, loop_halted, allowance, unrecorded)]:
        try:
            future.result()
        except Exception as error:
            failures.append(f"{case.__name__}: {type(error).__name__} {str(error)[:1500]}")
print(*failures, f"{passed} checks passed; {out}", sep="\n")
sys.exit(bool(failures))
