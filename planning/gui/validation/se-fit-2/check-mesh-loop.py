"""SE-FIT C3: mesh_loop on the real engine, compared with the CLI.

Run from a disposable directory that holds a copied fe/ folder:
  py check-mesh-loop.py HOST ENGINE CLI DESIGN [CASE...]
DESIGN is gui/fluid/templates/01-sessile-drop.fe. Every case has its own host.
"""
from concurrent.futures import ThreadPoolExecutor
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

host, engine, cli, template = (Path(p).resolve(strict=True) for p in sys.argv[1:5])
if (Path.cwd() / ".git").exists() or not Path("fe/cube.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
out = Path(tempfile.mkdtemp(prefix="loop-", dir=Path.cwd()))
lock = threading.Lock()
passed = 0
IRREGULAR = "r; r; g 5; refine edge ee where ee.id % 11 == 0 and ee.valence == 2; g 5"


def check(ok, text, detail=""):
    global passed
    with lock:
        print(("PASS " if ok else "FAIL ") + text, detail, flush=True)
        assert ok, detail
        passed += 1


class Session:
    def __init__(self, name, setup="", design=""):
        self.dir = out / name
        (self.dir / "fe").mkdir(parents=True)
        for sample in (Path("fe/cube.fe"), template):
            (self.dir / "fe" / sample.name).write_bytes(sample.read_bytes())
        self.index = 0
        self.process = subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", self.dir, "--toolsets", "core,design,jobs"],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
        self.timer = threading.Timer(150, self.process.kill)
        self.timer.start()
        self.request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="c3", version="1")))
        self.send(dict(method="notifications/initialized", params={}))
        self.id = self.good("session_open", **{"design" if design else "model": str(self.dir / "fe" / (design or "cube.fe"))})["session"]
        if setup:
            self.command(setup)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.timer.cancel()
        self.process.kill()

    def send(self, packet):
        print(json.dumps(dict(jsonrpc="2.0", **packet)), file=self.process.stdin, flush=True)

    def request(self, method, params):
        self.index += 1
        self.send(dict(id=self.index, method=method, params=params))
        for line in self.process.stdout:
            answer = json.loads(line)
            if answer.get("id") == self.index:
                assert "result" in answer, answer
                return answer["result"]
        raise RuntimeError("Host exited before reply")

    def call(self, tool, **arguments):
        answer = self.request("tools/call", dict(name=tool, arguments=arguments))
        if "structuredContent" in answer:
            return answer["structuredContent"]
        return next((json.loads(i["text"]) for i in answer["content"] if i.get("text", "").startswith("{")), answer)

    def good(self, tool, **arguments):
        answer = self.call(tool, **arguments)
        assert "error" not in answer and not answer.get("isError"), answer
        return answer

    def command(self, text):
        return self.good("engine_command", session=self.id, command=text, timeout_s=60)

    def loop(self, **arguments):
        return self.call("mesh_loop", session=self.id, **arguments)

    def revision(self):
        return self.good("state_get", session=self.id, fields=["revision"])["revision"]

    def dump(self, name):
        path = self.dir / name
        self.command(f'dump "{path.as_posix()}"')
        return path


def run_cli(model, script):
    text = subprocess.run([cli, model], input=script + "\nq\nq\n", capture_output=True, text=True, timeout=90, env=dict(os.environ, EVOLVERPATH=str(Path("fe").resolve()))).stdout
    found = re.search(r"IND (.*)", text)
    assert found, text[-1500:]
    return [float(x) for x in found[1].split()]


MEASURE = 'printf "IND %d %d %.17g %.17g\\n", facet_count, vertex_count, max(edge, length), total_energy'


def tests(r):
    f = r["final"]
    return f["energy"]["result"], f["resolution"]["result"], f["facet_cap"]["result"]


def brief(r):
    return r["outcome"], r["cause"], r.get("used"), [(c["facet_cap"]["facets"], c["action"], c["energy"]["steps"]) for c in r.get("cycles", [])]


def refined():
    with Session("refined", "fluid_relax_converged := 1") as s:
        r = s.loop(max_free_edge=0.3, facet_cap=5000, tolerance=1e-8)
        check(r["outcome"] == "complete" and tests(r) == ("pass",) * 3 and len(r["cycles"]) > 1, "refined: complete after refinements", brief(r))
        check([c["current"] for c in r["cycles"]] == [False] * (len(r["cycles"]) - 1) + [True] and all(c["resolution"]["result"] == "fail" and c["energy"]["result"] == "pass" for c in r["cycles"][:-1]),
              "refined: every earlier flat-energy result was coarse and is withdrawn")
        check(r["final"]["state_revision"] == s.revision() == r["cycles"][-1]["state_revision"], "refined: both tests are on the live revision")
        flag = s.good("state_get", session=s.id, fields=["variables"])["variables"]["fluid_relax_converged"]
        check(float(flag) == 0, "refined: the engine's earlier convergence flag is withdrawn", flag)
        final = s.dump("final.dmp")
        facets, vertices, longest, energy = run_cli(final, "recalc\n" + MEASURE)
        check(facets == r["final"]["facet_cap"]["facets"] and abs(longest - float(r["final"]["resolution"]["actual"])) < 1e-9 and longest <= 0.3 and abs(energy - float(r["final"]["energy_value"])) < 1e-9,
              "refined: the CLI measures the same final mesh", (facets, longest, energy))
        step = run_cli(final, 'before := total_energy\ng\nprintf "IND %.17g\\n", abs(before - total_energy)')[0]
        check(step <= 1e-8, "refined: one more CLI step stays within the tolerance", step)
        script = "\n".join(line for c in r["cycles"] for line in [f"g {c['energy']['steps']}"] + ["r"] * (c["action"] == "refine")) + "\n" + MEASURE
        again = run_cli(Path("fe/cube.fe"), script)
        check(again[0] == facets and abs(again[3] - energy) < 1e-7, "refined: the CLI repeats the run", again)
        finer = run_cli(final, "r\ng 200\n" + MEASURE)[3]
        sphere = 36 ** (1 / 3) * 3.141592653589793 ** (1 / 3)
        check(sphere < finer < energy and energy - finer < 0.05, "refined: a finer mesh is closer to the sphere", (sphere, finer, energy))



def redefined():
    # FIX-252: a model's own g and r do not change the steps, the cap test or the result.
    runs = []
    for name, letters in (("letters-standard", ""), ("letters-redefined", 'g :::= { printf "own g\\n" }; r :::= { \'r\'; \'r\' }')):
        with Session(name, letters) as s:
            r = s.loop(max_free_edge=0.3, facet_cap=5000, tolerance=1e-8)
            runs.append((brief(r), tests(r), r["final"]["energy_value"]))
    check(runs[0] == runs[1] and runs[0][0][0] == "complete", "redefined: the same cycles, steps, facets and energy as with the standard letters", runs)


def coarse():
    with Session("coarse", "r") as s:
        r = s.loop(max_free_edge=0.3, facet_cap=383, tolerance=1e-7)
        check(r["outcome"] == "incomplete" and r["cause"] == "facet_cap" and tests(r) == ("pass", "fail", "pass") and r["final"]["facet_cap"]["facets"] == 96, "coarse: flat energy at the cap is incomplete", brief(r))
        r = s.loop(max_free_edge=0.3, facet_cap=5000, max_cycles=1)
        check(r["outcome"] == "incomplete" and r["cause"] == "cycle_budget" and tests(r)[:2] == ("pass", "fail"), "coarse: flat energy at the cycle limit is incomplete", brief(r))


def unconverged():
    with Session("unconverged", "r; r") as s:
        r = s.loop(max_free_edge=1, facet_cap=5000, max_steps=3)
        check(r["outcome"] == "incomplete" and r["cause"] == "iteration_budget" and tests(r)[:2] == ("fail", "pass") and r["used"]["steps"] == 3, "unconverged: good resolution at the step limit is incomplete", brief(r))


def oscillating():
    # With this fixed scale the cube switches between two energies for ever.
    with Session("oscillating", "r; r; g 5; m 0.5") as s:
        r = s.loop(max_free_edge=1, facet_cap=5000, tolerance=1e-7)
        check(r["outcome"] == "incomplete" and r["cause"] == "oscillation" and r["oscillation"] == dict(level="energy", kind="two_cycle", period=2) and tests(r)[:2] == ("fail", "pass"), "oscillating: a two-cycle of the energy is named", brief(r))


def cleaned():
    with Session("cleaned", IRREGULAR) as s:
        r = s.loop(max_free_edge=0.25, facet_cap=8000, tolerance=1e-7, max_cleanups=3, cleanup_trials=15, short_edge=0.12, poor_angle_deg=25, max_cycles=8)
        q = r["final"] and r["final"]["mesh_quality"]
        check(r["outcome"] == "complete" and tests(r) == ("pass",) * 3 and len(r["cleanups"]) >= 1 and any(c["accepted"] for c in r["cleanups"]), "cleaned: repeated cleanup passes end complete", (brief(r), q))
        check(r["used"]["cleanups"] <= 3 and all(c["trials_run"] <= 15 for c in r["cleanups"]) and max(c["facet_cap"]["facets"] for c in r["cycles"]) <= 8000, "cleaned: cleanups, trials and facets stay within their limits", [(c["cycle"], c["outcome"], c["trials_run"], c["accepted"]) for c in r["cleanups"]])
        check(r["final"]["state_revision"] == s.revision(), "cleaned: both tests are on the live revision")
        final = s.dump("final.dmp")
        facets, vertices, longest, energy = run_cli(final, "recalc\n" + MEASURE)
        volume, euler, defects = run_cli(final, 'printf "IND %.17g %d %d\\n",\nabs(body[1].volume - 1), vertex_count - edge_count + facet_count,\nsum(edge ee where ee.fixed == 0, ee.length < 0.12) +\nsum(facet ff where ff.fixed == 0,\n2*ff.area*min(ff.edge, length)/(ff.edge[1].length*ff.edge[2].length*ff.edge[3].length) < sin(25*pi/180))')
        check(longest <= 0.25 and abs(energy - float(r["final"]["energy_value"])) < 1e-9 and volume < 1e-6 and euler == 2 and defects == q["short_edges"] + q["poor_triangles"], "cleaned: the CLI finds the same mesh, volume and defects", (longest, energy, volume, euler, defects))


def both():
    with Session("both", IRREGULAR) as s:
        r = s.loop(max_free_edge=0.15, facet_cap=8000, tolerance=1e-6, max_cleanups=2, cleanup_trials=8, short_edge=0.04, poor_angle_deg=30, max_steps=3000)
        actions = [c["action"] for c in r["cycles"]]
        check(r["outcome"] == "complete" and tests(r) == ("pass",) * 3 and actions[:2] == ["cleanup", "refine"], "both: a coarse mesh is cleaned, relaxed, refined and relaxed", (brief(r), [(c["cycle"], c["outcome"], c["trials_run"], c["accepted"]) for c in r["cleanups"]]))
        check(r["final"]["state_revision"] == s.revision() and sum(c["current"] for c in r["cycles"]) == 1, "both: only the last measurement is current")


def budgets():
    with Session("time", "r; r; r; r") as s:
        r = s.loop(max_free_edge=1, facet_cap=50000, tolerance=1e-14, max_steps=1000000, timeout_s=1)
        check(r["outcome"] == "incomplete" and r["cause"] == "time_budget" and r["final"] is None, "time: the time limit is named and leaves no result", brief(r))


def cancelled():
    with Session("cancel", "r; r; r; r") as s:
        def stop():
            end = time.time() + 30
            while time.time() < end and not list(s.dir.glob("runs/mesh-loop-*/start.dmp")):
                time.sleep(0.01)
            time.sleep(0.5)
            s.send(dict(method="notifications/cancelled", params=dict(requestId=number, reason="test")))
        s.index += 1
        number = s.index
        s.send(dict(id=number, method="tools/call", params=dict(name="mesh_loop", arguments=dict(session=s.id, max_free_edge=1, facet_cap=50000, tolerance=1e-14, max_steps=1000000))))
        stop()
        end = time.time() + 30
        while time.time() < end and not list(s.dir.glob("runs/mesh-loop-*/loop.json")):
            time.sleep(0.05)
        time.sleep(0.2)
        r = json.loads(next(s.dir.glob("runs/mesh-loop-*/loop.json")).read_text())
        check(r["outcome"] == "cancelled" and r["cause"] == "stopped" and r["final"] is None, "cancel: Stop is not a budget and leaves no result", r["reason"])


def refused():
    with Session("refused") as s:
        for bad in (dict(facet_cap=100), dict(facet_cap=100, max_free_edge=1, min_free_vertices=3), dict(facet_cap=100, max_free_edge=1, short_edge=0.1), dict(facet_cap=100, max_free_edge=1, max_cleanups=1),
                    dict(facet_cap=100, max_free_edge=0.1, max_cleanups=1, short_edge=0.1), dict(facet_cap=100, max_free_edge=1, max_cycles=0), dict(facet_cap=0, max_free_edge=1)):
            assert "outcome" not in s.loop(**bad), bad
        check(not list(s.dir.glob("runs/mesh-loop-*")), "refused: invalid requests start nothing")


def design():
    with Session("design", design=template.name) as s:
        s.good("design_apply", session=s.id)
        r = s.loop(max_free_edge=0.2, facet_cap=20000, max_cleanups=1, short_edge=0.01)
        check("outcome" not in r and "applied design" in r["error"], "design: cleanup is refused on an applied design", r.get("error"))
        r = s.loop(max_free_edge=0.3, facet_cap=20000, max_cycles=4, max_steps=3000)
        check(r["outcome"] in ("complete", "incomplete") and r["final"]["energy"]["result"] in ("pass", "fail"), "design: relax and refine run on an applied design", (brief(r), r["reason"]))


failures = []
with ThreadPoolExecutor(4) as pool:
    for case, future in [(f, pool.submit(f)) for f in (refined, redefined, coarse, unconverged, oscillating, cleaned, both, budgets, cancelled, refused, design) if f.__name__ in (sys.argv[5:] or [f.__name__])]:
        try:
            future.result()
        except Exception as error:
            failures.append(f"{case.__name__}: {type(error).__name__} {str(error)[:1500]}")
print(*failures, f"{passed} checks passed; {out}", sep="\n")
sys.exit(bool(failures))
