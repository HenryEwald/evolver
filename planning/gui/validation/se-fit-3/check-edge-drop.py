"""SE-FIT D4: Bond number at which a drop held at an edge reaches the Gibbs limit.

  py -I check-edge-drop.py EVOLVER FIXTURE OUTDIR
FIXTURE is planning/gui/fixtures/se-fit/edge-drop.fe; OUTDIR is an ignored folder.
For each gravity angle phi and edge mesh hc, Bo grows from the last accepted surface until the
largest edge angle psi reaches theta + 90. A probe is accepted when psi and the energy have
settled; otherwise it is open and bounds nothing. Checks that do not use psi's limit:
  cap      far from the edge at Bo = 0 the energy is that of the spherical cap;
  balance  along x the edge carries the weight: integral of (cos theta - cos psi) dy = Bo sin(phi).
Each facet angle is taken half a facet away from the edge, so psi and the balance have an error
of first order in hc; three meshes show it. Intervals go to family.csv in the A5 format.
"""
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from math import cos, pi, sin
from pathlib import Path
import re
import subprocess
import sys
import time

THETA, WIDTH, PHIS, MESHES = 60, 0.02, (45, 90, 135), (0.05, 0.025, 0.0125)
FIELDS = ("geometry,angle,angle_unit,trace,branch,event,parameter,parameter_unit,"
          "lower,upper,lower_run,upper_run,status,reason,attempts").split(",")


def probe(exe, src, dst, first, bond, stages=60):
    script = f"""quiet on;
{first}
bond := {bond!r}; weight.modulus := -bond; recalc;
{"r; g 10; r; g 10;" if first else ""}
stage := 0; still := 0; pold := 0; eold := 0;
while (stage < {stages} and still < 3) do {{
  tidy(); g 30; stage += 1; angles(); pnew := max(edge,psi);
  if abs(pnew-pold) < 0.3 and abs(total_energy-eold) < 2e-5 then still += 1 else still := 0;
  pold := pnew; eold := total_energy; }};
printf "R %.12g %.8g %.8g %.8g %.8g %.10g %d %d %d\\n",2*total_energy,max(edge,psi),
  2*sum(edge where held,length),2*sum(edge where held,length*(cos(theta*pi/180)-cos(psi*pi/180))),
  max(vertex,z),2*body[1].volume,facet_count,stage,still;
dump "{dst.name}";
"""
    command = dst.with_suffix(".cmd")
    command.write_text(script)
    run = subprocess.run([exe, "-x", "-f" + command.name, src.name], cwd=dst.parent, input="q\nq\n",
                         capture_output=True, text=True, timeout=300)
    found = re.search(r"^R (.*)$", run.stdout, re.M)
    if not found or not dst.is_file():
        return dict(bond=bond, run=dst.stem, state="failed", why=(run.stderr or run.stdout)[-200:].strip())
    out = dict(zip("energy psi held force top volume facets stages still".split(), map(float, found[1].split())))
    assert abs(out["volume"] - 1) < 2e-3, (dst, out)
    state = "open" if out["still"] < 3 else "below" if out["psi"] < THETA + 90 else "reached"
    return dict(bond=bond, run=dst.stem, state=state, **out)


def limit(exe, out, model, phi, hc):
    began, name = time.time(), f"phi{phi}-hc{hc:g}"
    first = f"phi := {phi}; gx := sin(phi*pi/180); gz := cos(phi*pi/180); hc := {hc};"
    src, good, bad, step, rows, bond = model, None, None, 0.4, [], 0.4
    while step >= WIDTH / 2 * 0.999 and len(rows) < 40:
        dst = out / f"{name}_{len(rows)}.dmp"
        row = probe(exe, src, dst, "" if good else first, bond)
        rows.append(row)
        if row["state"] == "below":
            good, src = row, dst
        else:
            bad = row if row["state"] == "reached" else bad
            if not good:
                break
            step /= 2
        if bad and good["bond"] + step >= bad["bond"] - 1e-9:
            step = (bad["bond"] - good["bond"]) / 2
        bond = good["bond"] + step
    done = bool(good and bad)
    print(name, f"{len(rows)} probes, {rows[-1].get('facets', 0):.0f} facets, {time.time()-began:.0f} s", flush=True)
    return dict(phi=phi, hc=hc, good=good, bad=bad, rows=rows, status="done" if done else "unresolved",
                reason="" if done else "no accepted probe on both sides of the limit")


def cap(exe, out, model):
    """Bo = 0 and the drop moved off the edge: compare with the exact cap."""
    t = THETA * pi / 180
    radius = (3 / (pi * (2 + cos(t)) * (1 - cos(t)) ** 2)) ** (1 / 3)
    exact = 2 * pi * radius**2 * (1 - cos(t)) - cos(t) * pi * (radius * sin(t)) ** 2
    errors = []
    for h in (0.15, 0.075):
        first = f"phi := 0; gx := 0; gz := 1; hc := {h}; hmax := {h}; set vertex x x-1;"
        errors.append(probe(exe, model, out / f"cap{h:g}.dmp", first, 0.0)["energy"] / exact - 1)
    return errors


def main():
    exe, fixture, out = (Path(p).resolve() for p in sys.argv[1:4])
    out.mkdir(parents=True)
    model = out / "edge-drop.fe"
    model.write_text(fixture.read_text(encoding="utf-8"))
    with ThreadPoolExecutor(10) as pool:
        flat = pool.submit(cap, exe, out, model)
        jobs = [pool.submit(limit, exe, out, model, phi, hc) for hc in MESHES[::-1] for phi in PHIS]
        results = sorted((j.result() for j in jobs), key=lambda r: (r["phi"], -r["hc"]))
        flat = flat.result()
    with open(out / "family.csv", "w", newline="", encoding="utf-8") as file:
        table = csv.writer(file)
        table.writerow(FIELDS)
        for hc in MESHES:
            for r in (r for r in results if r["hc"] == hc):
                ends = [repr(r["good"]["bond"]), repr(r["bad"]["bond"]), r["good"]["run"], r["bad"]["run"]] if r["status"] == "done" else [""] * 4
                table.writerow([f"edge-drop-hc{hc:g}", r["phi"], "deg", "forward", "cold-0", "Gibbs limit: largest edge angle reaches theta + 90",
                                "bond", "1", *ends, r["status"], r["reason"], ";".join(p["run"] for p in r["rows"])])
    (out / "probes.json").write_text(json.dumps(results, indent=1))
    print(f"cap energy error {flat[0]:.2%}, {flat[1]:.2%} at h 0.15, 0.075")
    ok = 0 < flat[1] < flat[0] / 2 < 0.01
    print("phi    hc      Bo below  Bo reached  Bo sin(phi)  balance  held length")
    balances = {}
    for r in results:
        if r["status"] != "done":
            print(r["phi"], r["hc"], "unresolved:", r["reason"])
            ok = False
            continue
        load = r["good"]["bond"] * sin(r["phi"] * pi / 180)
        balances.setdefault(r["phi"], []).append(r["good"]["force"] / load)
        print(f"{r['phi']:3d} {r['hc']:7g} {r['good']['bond']:10.4f} {r['bad']['bond']:10.4f} {load:11.3f} {balances[r['phi']][-1]:9.3f} {r['good']['held']:10.3f}")
    for phi, b in balances.items():      # the error shrinks with hc and is small on the last mesh
        ok = ok and len(b) == 3 and abs(b[2] - 1) < abs(b[0] - 1) and abs(b[2] - 1) < 0.05
    print("RESULT", "PASS" if ok else "FAIL")
    sys.exit(not ok)


if __name__ == "__main__":
    main()
