"""Capture real engine pages and independent CLI extrema for card A1.

  python check-extent.py ENGINE CLI WORKDIR [--write]

Loads an asymmetric two-body linear mesh in evolver-engine, translates it by a
known vector and turns the camera. Extrema come from a separate evolver CLI
process. --write refreshes gui/tests/data/bodyextent-engine.json, which the
bodyExtent unit suite feeds to the production reader (gui/fluid/bodyextent.cpp).
"""
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "gui/protocol"))
from client_fixture import Decoder, SESSION, frame, message  # noqa: E402

# Dyadic coordinates: the translation and one refinement are exact in binary64.
# Body 2 reaches past body 1 on x, y and z, so whole-model bounds are wrong.
MODEL = """vertices
1  0.25 -0.5  1.125
2  1.5   0.75 1.25
3 -0.75  2.0  0.5
4  0.5   0.25 3.0
5  4.0   4.0 -2.0
6  5.5   4.0 -2.0
7  4.0   6.25 -2.0
8  4.0   4.0  7.5
edges
1 1 2
2 2 3
3 3 1
4 1 4
5 2 4
6 3 4
7 5 6
8 6 7
9 7 5
10 5 8
11 6 8
12 7 8
faces
1 -3 -2 -1
2 1 5 -4
3 2 6 -5
4 3 4 -6
5 -9 -8 -7
6 7 11 -10
7 8 12 -11
8 9 10 -12
bodies
1 1 2 3 4
2 5 6 7 8
"""
SHIFT = ("0.5", "-2", "0.125")
MOVE = "set vertex x x+(0.5); set vertex y y+(-2); set vertex z z+(0.125)"


class Engine:
    def __init__(self, exe, model, env):
        listener = socket.socket()
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        listener.settimeout(10)
        self.p = subprocess.Popen([exe, "--bridge", str(listener.getsockname()[1]), SESSION, "-p1", str(model)],
                                  env=env, cwd=model.parent, stdin=subprocess.DEVNULL,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.c, _ = listener.accept()
        self.c.settimeout(10)
        listener.close()
        self.d, self.events = Decoder(), []
        self.seq = self.request = self.generation = 0
        self.send("hello", {"role": "client", "versions": [1]})
        self.until("command_finished")

    def send(self, kind, payload, **fields):
        self.seq += 1
        self.c.sendall(frame(message(kind, self.seq, payload=payload, **fields)))

    def until(self, kind):
        while True:
            while not self.events:
                data = self.c.recv(65536)
                assert data, "engine closed"
                self.events.extend(self.d.feed(data))
            e = self.events.pop(0)
            self.generation = int(e.get("model_generation", self.generation))
            assert e["message_type"] != "protocol_error", e
            if e["message_type"] == kind:
                return e

    def ask(self, kind, payload, until):
        self.request += 1
        self.send(kind, payload, request_id=str(self.request), model_generation=str(self.generation))
        return self.until(until)

    def run(self, text):
        e = self.ask("submit_input", {"input_context": "main", "text": text, "chunk_index": "0", "final": True},
                     "command_finished")
        assert e["payload"]["outcome"] == "ok", (text, e)

    def capture(self):
        e = self.ask("query_state", {}, "state_snapshot")
        values = e["payload"]["values"]
        out = {"generation": e["model_generation"], "revision": e["state_revision"],
               "values": {k: values[k] for k in ("representation", "model_type", "space_dimension")},
               "capabilities": {k: values["capabilities"][k] for k in ("torus", "symmetry_group")}}
        for kind, keys in (("facet", ("id", "type", "valid", "corners", "front_body", "back_body")),
                           ("vertex", ("id", "type", "valid", "coordinates"))):
            out[kind], offset = [], "0"
            while True:  # A page holds what fits in one message, often under 200.
                s = self.ask("query_state", {"elements": {"type": kind, "offset": offset, "limit": "200"}}, "state_snapshot")
                assert s["state_revision"] == e["state_revision"]
                page = s["payload"]["values"]["element_page"]
                out[kind].append({"type": page["type"], "elements": [{k: x[k] for k in keys} for x in page["elements"]]})
                if not page["more"]:
                    break
                assert int(page["next_offset"]) > int(offset)
                offset = page["next_offset"]
        return out, values["display"]["view_matrix"]


def cli(exe, model, env, commands):
    script = commands + "\n"
    for b in (1, 2):
        for op in ("min", "max"):
            for a in "xyz":
                script += f'printf "EXTENT {b} {op} {a} %.17g\\n",{op}(body[{b}].facet ff,{op}(ff.vertex,{a}))\n'
    r = subprocess.run([exe, "-x", str(model)], input=(script + "q\nq\n").encode(), cwd=model.parent, env=env,
                       timeout=60, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    r.check_returncode()
    out = {"1": {"min": {}, "max": {}}, "2": {"min": {}, "max": {}}}
    rows = re.findall(r"EXTENT (\d) (min|max) ([xyz]) (\S+)", r.stdout.decode())
    assert len(rows) == 12, r.stdout.decode()
    for b, op, a, value in rows:
        out[b][op][a] = value
    return out


def main():
    engine, exe, work = (str(Path(a).resolve()) for a in sys.argv[1:4])
    work = Path(work)
    work.mkdir(parents=True, exist_ok=True)
    model = work / "two-bodies.fe"
    model.write_text(MODEL, newline="\n")
    env = dict(os.environ, EVOLVERPATH=os.pathsep.join(str(ROOT / d) for d in ("fe", "doc")))
    e = Engine(engine, model, env)
    try:
        e.run("r")
        base, view = e.capture()
        e.run('show_trans "rrru"')
        camera, turned = e.capture()
        assert view != turned, "camera did not move"
        for kind in ("facet", "vertex"):
            assert base[kind] == camera[kind], "camera changed " + kind
        print("PASS engine pages identical after a camera rotation")
        e.run(MOVE)
        moved, _ = e.capture()
        e.run("quadratic")
        quadratic, _ = e.capture()
        assert quadratic["values"]["model_type"] == "quadratic", quadratic["values"]
        print("PASS engine reports the curved model as quadratic")
    finally:
        e.p.kill()
        e.p.wait()
        e.c.close()
    fixture = {"source": "planning/gui/validation/se-fit-1a/check-extent.py", "shift": SHIFT,
               "base": base, "camera": camera, "moved": moved, "quadratic": quadratic,
               "cli": {"base": cli(exe, model, env, "r"), "moved": cli(exe, model, env, "r\n" + MOVE)}}
    c = fixture["cli"]
    for b in "12":
        for op in ("min", "max"):
            for a, d in zip("xyz", SHIFT):
                assert float(c["moved"][b][op][a]) - float(c["base"][b][op][a]) == float(d), (b, op, a)
    print("PASS CLI extrema shift by the translation", json.dumps(c["base"]))
    text = json.dumps(fixture, separators=(",", ":")).replace('{"id"', '\n{"id"') + "\n"
    target = ROOT / "gui/tests/data/bodyextent-engine.json" if "--write" in sys.argv else work / "bodyextent-engine.json"
    target.write_text(text, newline="\n")
    print("wrote", target, len(text))


main()
