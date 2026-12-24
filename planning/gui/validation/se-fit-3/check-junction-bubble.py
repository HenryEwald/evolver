"""SE-FIT D4: critical volume of a bubble in a channel junction, against S6 fig. 10.

  py -I check-junction-bubble.py EVOLVER FIXTURE OUTDIR [quick|trend|refine|whole]
FIXTURE is planning/gui/fixtures/se-fit/junction-bubble.fe; OUTDIR is an ignored folder.
For each ledge depth del1 and gravity angle phi the volume grows from 0.1 in steps. Every
step starts from the last retained surface. A probe is
  retained   its mean centroid over ten blocks of 40 iterations differs by less than DRIFT
             from the ten blocks before, and the step size of g is healthy (not frozen);
  escaped    its centroid rose above the ledge, z > eta (the measured event);
  open       neither within the iteration limit. It bounds nothing and is only listed.
The mesh is tidied before every block. The largest retained surface must then stay
for HOLD more blocks. If it escapes, it becomes the upper bound and the next smaller one is tried.
The result is the interval [largest retained, smallest escaped] volume. It is written in the
limit-family CSV format of SE-FIT A5, so check-family-csv.py can rebuild it.
A solid edge of radius rc makes the ledge shallower, so "trend" gives each case at rc = 0.05 and
0.025. "refine" changes the mesh at rc = 0.05, "whole" drops the mirror plane, and "quick" is
four cases at rc = 0.1. Cases run at once, at most WORKERS engines: about 20 minutes for
"trend", 6 for "refine" and "whole".
"""
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from pathlib import Path
import re
import subprocess
import sys
import time

WORKERS, DRIFT, BLOCKS, HOLD, VMAX = 14, 1e-3, 200, 60, 10
# Read by eye from S6 fig. 10, Bo = 2; reading error about 0.1.
S6 = {1.0: {0: 1.1, 10: 2.0, 20: 2.65, 35: 3.5, 50: 4.8, 60: 6.55, 65: 7.9},
      0.5: {0: 0.4, 10: 0.55, 20: 0.72, 35: 1.03, 50: 1.8, 65: 3.4, 80: 8.55}}
FIELDS = ("geometry,angle,angle_unit,trace,branch,event,parameter,parameter_unit,"
          "lower,upper,lower_run,upper_run,status,reason,attempts").split(",")
EVENT = "ledge escape: volume centroid rises above z = eta"


def whole(text):
    """The fixture without its mirror plane: the seed spans -seed < y < seed."""
    def swap(old, new):
        nonlocal text
        assert old in text, old
        text = text.replace(old, new)
    swap("constraint 3              // mirror plane, open edges only\nformula: y\n",
         "constraint 3 nonnegative\nformula: dep/2+y\n")
    text = re.sub(r"^([1256]  \S+ +)0 ", r"\1-seed ", text, flags=re.M)
    swap("faces\n", "faces\n1 1 10 -5 -9 WALLS\n")
    text = text.replace("WALLS\n", "MIRROR\n").replace("#define WALLS constraints 1 2 4 5 6", "")
    swap("1 2 3 4 5 6 volume vol/2", "1 1 2 3 4 5 6 volume vol")
    return text


def probe(exe, src, dst, setup, vol, part, hold=0, warm=False):
    script = f"""quiet on;
{setup}
vol := {vol!r}; body[1].target := vol*{part};
{"" if not setup else "g 20; tidy(); g 20; tidy(); g 20;" if warm else "r; g 20; r; g 30; tidy(); g 30;"}
blocks := 0; state := 0; frozen := 0; xa := 0; za := 0; xb := 100; zb := 100;
while (blocks < {hold or BLOCKS} and state == 0) do {{
  tidy(); g 40; blocks += 1;
  if scale < 1e-3 then frozen += 1;
  xn := xmom.value/body[1].volume; zn := zmom.value/body[1].volume; xa += xn/10; za += zn/10;
  if zn > eta then state := 2;
  if blocks imod 10 == 0 then {{
    if state == 0 and frozen == 0 and abs(xa-xb) < {DRIFT} and abs(za-zb) < {DRIFT} and blocks >= {hold} then state := 1;
    xb := xa; zb := za; xa := 0; za := 0; frozen := 0; }}; }};
m 0; g 3; optimize 1;
printf "R %.17g %.12g %.8g %.8g %.8g %.8g %.8g %d %d %d\\n",body[1].volume/{part},total_energy/{part},
  body[1].pressure,xn,zn,max(vertex,z),max(vertex,y),facet_count,blocks,state;
dump "{dst.name}";
"""
    command = dst.with_suffix(".cmd")
    command.write_text(script)
    try:
        run = subprocess.run([exe, "-x", "-f" + command.name, src.name], cwd=dst.parent, input="q\nq\n",
                             capture_output=True, text=True, timeout=400)
    except subprocess.TimeoutExpired:
        return dict(volume=vol, state="failed", why="no result in 400 s")
    found = re.search(r"^R (.*)$", run.stdout, re.M)
    if not found or not dst.is_file():
        return dict(volume=vol, state="failed", why=(run.stderr or run.stdout)[-200:].strip())
    keys = "solved energy pressure xc zc ztop yhalf facets blocks code".split()
    out = dict(zip(keys, map(float, found[1].split())))
    assert abs(out["solved"] / vol - 1) < 1e-3, (dst, out)
    state = ("open", "retained", "escaped")[int(out["code"])]
    return dict(volume=vol, state=state, **out)


def limit(exe, out, model, name, del1, phi, extra="", part=0.5, width=0.02, start=None):
    """Bracket the critical volume; start = (dump, volume) continues a retained surface."""
    began, setup = time.time(), extra + " recalc;"
    if not start:
        setup = f"del1 := {del1}; phi := {phi}; gx := sin(phi*pi/180); gz := cos(phi*pi/180); " + setup
    src, vol = start or (model, 0.1)
    good, bad, step, rows = None, None, 0.05 * vol, []
    while True:
        dst = out / f"{name}_{len(rows)}.dmp"
        row = dict(probe(exe, src, dst, setup if good is None else "", vol, part, warm=bool(start)), run=dst.stem)
        rows.append(row)
        if row["state"] == "retained":
            good, src = row, dst
            step = (0.05 if start else 0.2) * vol if all(r["state"] == "retained" for r in rows) else step
        else:
            if good is None:
                break
            if row["state"] == "escaped":
                bad = row
            step /= 2
        if good["volume"] >= VMAX or step < width / 2 * good["volume"]:
            break
        vol = good["volume"] + step
        if bad and vol >= bad["volume"] * (1 - 1e-9):
            step = (bad["volume"] - good["volume"]) / 2
            if step < width / 2 * good["volume"]:
                break
            vol = good["volume"] + step
    for good in sorted((r for r in rows if r["state"] == "retained"), key=lambda r: -r["volume"]):
        held = probe(exe, out / (good["run"] + ".dmp"), out / (good["run"] + "h.dmp"), "", good["volume"], part, HOLD)
        good["held"] = held["state"]
        if held["state"] in ("retained", "open"):
            break
        bad, good = dict(good, state="escaped later"), None
    done = bool(good and bad)
    reason = "" if done else "no retained start" if not good else f"retained to {good['volume']:.4g}, no escape recorded"
    print(f"{name}: " + (f"[{good['volume']:.4f}, {bad['volume']:.4f}]" if done else reason)
          + f" {len(rows)} probes, {rows[-1].get('facets', 0):.0f} facets, {time.time()-began:.0f} s", flush=True)
    return dict(name=name, del1=del1, phi=phi, good=good, bad=bad, status="done" if done else "unresolved", reason=reason, rows=rows)


def two_radii(exe, out, half, name, del1, phi):
    """The case at rc = 0.05, then at rc = 0.025 from its retained surface near 85% of the limit."""
    first = limit(exe, out, half, f"{name}-rc0.05", del1, phi, edge(0.05))
    if not first["good"]:
        return [first]
    under = [r for r in first["rows"] if r["state"] == "retained" and r["volume"] <= 0.87 * first["good"]["volume"]]
    under = max(under, key=lambda r: r["volume"], default=first["rows"][0])
    second = limit(exe, out, half, f"{name}-rc0.025", del1, phi, edge(0.025), start=(out / (under["run"] + ".dmp"), under["volume"]))
    return [first, second]


def edge(rc, per=3, hmax=0.2):
    return f"rc := {rc}; hc := rc/{per}; hmax := {hmax};"


def write(out, results):
    results = sorted(results, key=lambda r: (re.sub(r"-phi[^-]*", "", r["name"]), r["phi"]))
    with open(out / "family.csv", "w", newline="", encoding="utf-8") as file:
        table = csv.writer(file)
        table.writerow(FIELDS)
        for r in results:
            ends = [repr(r["good"]["volume"]), repr(r["bad"]["volume"]), r["good"]["run"], r["bad"]["run"]] if r["status"] == "done" else [""] * 4
            table.writerow([re.sub(r"-phi[^-]*", "", r["name"]), r["phi"], "deg", "forward", "cold-0", EVENT, "volume", "L^3", *ends,
                            r["status"], r["reason"], ";".join(p["run"] for p in r["rows"])])
    (out / "probes.json").write_text(json.dumps(results, indent=1))


def main():
    exe, fixture, out = (Path(p).resolve() for p in sys.argv[1:4])
    mode = sys.argv[4] if len(sys.argv) > 4 else "quick"
    out = out / mode
    out.mkdir(parents=True)          # never mixes two runs
    half, full = out / "half.fe", out / "whole.fe"
    text = fixture.read_text(encoding="utf-8")
    half.write_text(text)
    full.write_text(whole(text))
    cases = {"quick": [(1, 20), (0.5, 20), (1, 50), (0.5, 50)], "whole": [(1, 0), (1, 35), (0.5, 0), (0.5, 35)],
             "refine": [(1, 35), (0.5, 35)], "trend": [(d, p) for d in S6 for p in S6[d]]}[mode]
    jobs = [(limit, half, f"del{d:g}-phi{p}", d, p, edge(0.1)) for d, p in cases]
    if mode == "whole":
        jobs = [(limit, full, f"del{d:g}-phi{p}-whole", d, p, edge(0.05), 1) for d, p in cases]
    elif mode == "trend":
        jobs = [(two_radii, half, f"del{d:g}-phi{p}", d, p) for d, p in cases[::-1]]
    elif mode == "refine":           # mesh at one corner radius
        jobs = [(limit, half, f"del{d:g}-phi{p}-{tag}", d, p, extra) for d, p in cases
                for tag, extra in (("coarse", edge(0.05, 2, 0.28)), ("base", edge(0.05)), ("fine", edge(0.05, 4, 0.14)))]
    with ThreadPoolExecutor(WORKERS) as pool:
        results = list(pool.map(lambda j: j[0](exe, out, *j[1:]), jobs))
    results = [r for item in results for r in (item if isinstance(item, list) else [item])]
    write(out, results)
    print("del1  phi   retained  escaped   S6 fig.10  difference")
    for r in results:
        paper = S6[r["del1"]].get(r["phi"])
        if r["status"] == "done":
            low, high = r["good"]["volume"], r["bad"]["volume"]
            print(f"{r['del1']:4g} {r['phi']:4g}   {low:8.4f} {high:8.4f}   {paper:8.2f}   {((low+high)/2/paper-1)*100:+6.1f}%  {r['name']}")


if __name__ == "__main__":
    main()
