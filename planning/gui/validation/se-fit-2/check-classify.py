"""SE-FIT C4: point_classify and saddle_escape_start on the real engine.

Run from a disposable directory that holds a copied fe/ folder with cube.fe,
catbody.fe and cat.fe:
  py check-classify.py HOST ENGINE CLI [CASE...]
"""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import math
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
if (Path.cwd() / ".git").exists() or not Path("fe/cat.fe").is_file():
    raise RuntimeError("Run in a disposable build directory with copied fe/")
out = Path(tempfile.mkdtemp(prefix="classify-", dir=Path.cwd()))
lock = threading.Lock()
passed = 0
MINIMUM = ["u", "body[1].target := 4", "g 5", "r", "g 5", "V", "V", "r", "g 10", "hessian", "hessian", "g 200"]
SADDLE = ["rmax := 1.7", "recalc", "r", "r", "r",
          "foreach vertex gui_vv where not fixed do { gui_rr := 0.57*cosh(gui_vv.z/0.57); gui_th := atan2(gui_vv.y,gui_vv.x); gui_vv.x := gui_rr*cos(gui_th); gui_vv.y := gui_rr*sin(gui_th) }",
          "recalc", "u", "V", "V", "u", "hessian_normal on", "hessian_seek"] + ["hessian"] * 6


def check(ok, text, detail=""):
    global passed
    with lock:
        print(("PASS " if ok else "FAIL ") + text, detail, flush=True)
        assert ok, detail
        passed += 1


def local(url):
    path = unquote(urlparse(url).path)
    return Path(path[1:] if re.match(r"/[A-Za-z]:", path) else path)


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def content(path):
    # The engine writes the dump's own file name on the first line.
    return hashlib.sha256(Path(path).read_bytes().split(b"\n", 1)[1]).hexdigest()


class Session:
    def __init__(self, name, model, setup=()):
        self.dir = out / name
        self.dir.mkdir(parents=True)
        (self.dir / "model.fe").write_text(model)
        self.index = 0
        self.process = subprocess.Popen([host, "--mode", "headless", "--engine", engine, "--project", self.dir, "--toolsets", "core,design,jobs"],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, encoding="utf-8")
        self.timer = threading.Timer(150, self.process.kill)
        self.timer.start()
        self.request("initialize", dict(protocolVersion="2025-11-25", capabilities={}, clientInfo=dict(name="c4", version="1")))
        self.send(dict(method="notifications/initialized", params={}))
        self.id = self.good("session_open", model=str(self.dir / "model.fe"))["session"]
        for text in setup:
            self.command(text)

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

    def command(self, text, session=None):
        return self.good("engine_command", session=session or self.id, command=text, timeout_s=60)

    def dump(self, name, session=None):
        path = self.dir / name
        self.command(f'dump "{path.as_posix()}"', session)
        return path

    def sessions(self):
        return [s.get("session") or s.get("id") for s in self.good("session_list")["sessions"]]

    def files(self):
        return {p.name: digest(p) for p in self.dir.rglob("*") if p.is_file() and p.name in ("before.dmp", "limit.json", "model.fe")}


def run_cli(model, script):
    text = subprocess.run([cli, model], input=script + "\nq\nq\n", capture_output=True, text=True, timeout=90).stdout
    return text


def brief(r):
    c = r.get("classification") or {}
    return r.get("outcome"), r.get("cause"), r.get("reason", r.get("error")), c.get("inertia"), c.get("mode_count"), c.get("lowest_modes"), r.get("energy")


def classified(name, model, setup, kind, index, tolerance):
    with Session(name, Path(model).read_text(), setup) as s:
        # A stand-in for a saved geometric event: the tool must not touch it.
        (s.dir / "limit.json").write_text('{"side": "crossed", "status": "bracketed"}')
        before = s.dump("before.dmp")
        kept = s.files()
        r = s.call("point_classify", session=s.id, tolerance=tolerance)
        c = r.get("classification") or {}
        check(r["outcome"] == "classified" and c["type"] == kind and c["index"] == index, f"{name}: classified as {kind}", brief(r))
        check(content(s.dump("after.dmp")) == content(before), f"{name}: the session dumps byte for byte the same state")
        check(r["source"]["unchanged"] and s.sessions() == [s.id] and s.files() == kept and r["crossing"] == "not_evaluated" and r["escape"] == "not_run" and not list(s.dir.glob("runs/saddle-escape-*")),
              f"{name}: no escape, no other session, and the event file is unchanged")
        record = json.loads(local(r["record"]).read_text())
        check(record["classification"] == c and "energy" not in c and record["energy"]["value"] and sum(c["inertia"].values()) == c["mode_count"] and len(c["lowest_modes"]) >= 5, f"{name}: the record keeps inertia and modes apart from the energy")
        # Independent: the CLI counts the same inertia and lowest mode on the original dump.
        text = run_cli(before, "g 0\nautopop off\nlinear_metric on\nhessian_normal on\nhessian\neigenprobe 0\nritz(%s,1)" % (float(c["lowest_modes"][0]) - 1e-3))
        counts = re.search(r"Eigencounts:\s*(\d+)\s*<,\s*(\d+)\s*==,\s*(\d+)", text)
        ritz = re.findall(r"^\s*1[.:]?\s+(-?\d\S*)", text, re.M)
        check(counts and int(counts[1]) == index and int(counts[2]) + int(counts[3]) + index == c["mode_count"] and ritz and math.isclose(float(ritz[-1]), float(c["lowest_modes"][0]), rel_tol=1e-4), f"{name}: the CLI finds the same inertia and lowest mode", (counts and counts[0], ritz[-1:]))
        return s_escape(s, r, before) if kind == "saddle" else None


def s_escape(s, r, before):
    record = local(r["record"])
    kept = digest(record), digest(record.parent / "state.dmp")
    e = s.call("saddle_escape_start", classification=str(record), direction="plus", max_steps=200)
    check(e.get("outcome") == "branched" and e["session"] not in (None, s.id) and set(s.sessions()) == {s.id, e["session"]} and float(e["relaxation"]["energy_change"]) < 0,
          "escape: on request, a lower state in a new session", (e.get("outcome"), e.get("reason", e.get("error")), e.get("relaxation")))
    check((digest(record), digest(record.parent / "state.dmp")) == kept and content(s.dump("later.dmp")) == content(before), "escape: the saddle, its record and its session are unchanged")
    energy = re.search(r"IND (\S+)", run_cli(local(e["state"]), 'recalc\nprintf "IND %.17g\\n", total_energy'))
    check(abs(float(energy[1]) - float(e["relaxation"]["energy"])) < 1e-8 and float(energy[1]) < float(r["energy"]["value"]), "escape: the CLI reads the branch's lower energy", energy[1])


def minimum():
    classified("minimum", "fe/catbody.fe", MINIMUM, "minimum", 0, 1e-6)


def saddle():
    classified("saddle", "fe/cat.fe", SADDLE, "saddle", 1, 1e-5)


def ineligible():
    with Session("ineligible", Path("fe/cube.fe").read_text(), ["r", "g 1"]) as s:
        before = s.dump("before.dmp")
        r = s.call("point_classify", session=s.id)
        check(r["outcome"] == "not_eligible" and r["cause"] == "not_converged" and r["classification"] is None, "ineligible: an unconverged state gets no label", brief(r))
        check(content(s.dump("after.dmp")) == content(before), "ineligible: the session is unchanged")


def unavailable():
    with Session("fresh", Path("fe/cube.fe").read_text()) as s:
        r = s.call("point_classify", session=s.id)
        check(r["outcome"] == "unavailable" and r["cause"] == "unsupported" and r["classification"] is None, "unavailable: no pressures yet", brief(r))
    square = Path("fe/cube.fe").read_text().replace("vertices", "quantity squares energy modulus 0.01 method area_square global\n\nvertices", 1)
    with Session("square", square, ["r", "g 300"]) as s:
        before = s.dump("before.dmp")
        r = s.call("point_classify", session=s.id, tolerance=1e-4)
        check(r["outcome"] == "unavailable" and r["cause"] == "engine_refused" and r["classification"] is None, "unavailable: a method without a Hessian", brief(r))
        check(content(s.dump("after.dmp")) == content(before) and s.sessions() == [s.id], "unavailable: the session is unchanged")


def stopped():
    # A fine mesh, so that Stop arrives while the copy is being checked.
    with Session("stopped", Path("fe/catbody.fe").read_text(), MINIMUM + ["r", "r", "g 5"]) as s:
        before = s.dump("before.dmp")
        s.index += 1
        number = s.index
        s.send(dict(id=number, method="tools/call", params=dict(name="point_classify", arguments=dict(session=s.id, tolerance=1))))
        end = time.time() + 60
        # The copy writes output.txt twice: for the trial step, then for Classify.
        for there in (True, False, True):
            while time.time() < end and bool(list(s.dir.glob("runs/classify-*/output.txt"))) != there:
                time.sleep(0.001)
        s.send(dict(method="notifications/cancelled", params=dict(requestId=number, reason="test")))
        while time.time() < end and not list(s.dir.glob("runs/classify-*/classification.json")):
            time.sleep(0.02)
        time.sleep(0.2)
        r = json.loads(next(s.dir.glob("runs/classify-*/classification.json")).read_text())
        check(r["outcome"] == "cancelled" and r["classification"] is None and r["source"]["unchanged"] and r["energy"]["result"] == "pass", "stopped: Stop during Classify gives no label", brief(r))
        check(content(s.dump("after.dmp")) == content(before) == content(next(s.dir.glob("runs/classify-*/state.dmp"))) and s.sessions() == [s.id], "stopped: the session holds the saved state byte for byte, and the copy is closed")


failures = []
with ThreadPoolExecutor(4) as pool:
    for case, future in [(f, pool.submit(f)) for f in (minimum, saddle, ineligible, unavailable, stopped) if f.__name__ in (sys.argv[4:] or [f.__name__])]:
        try:
            future.result()
        except Exception as error:
            failures.append(f"{case.__name__}: {type(error).__name__} {str(error)[:1500]}")
print(*failures, f"{passed} checks passed; {out}", sep="\n")
sys.exit(bool(failures))
