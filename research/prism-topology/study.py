"""Run the review: py study.py EVOLVER STAGE [h ...]; STAGE is 1, 2 or 3.

Raw files go to runs/ (ignored), the table to reports/stage<N>.csv.
"""
from concurrent.futures import ThreadPoolExecutor
import csv
from pathlib import Path
import sys
import time

import prism
from prism import Refused, neck, pool, relax, settle, verify
from surgery import dry_patch, transact

HERE = Path(__file__).resolve().parent
FILM = 0.005


def lowest(s):
    return min(p[2] for v, p in s.xyz.items() if len(s.walls[v]) < 3)


def start(exe, folder, h, theta, film):
    """Relaxed pool whose lowest point is `film` above the base, and the event volume it implies."""
    s = settle(exe, pool(h, theta, 1.0), folder, "pool", h)
    drop = float(lowest(s) - film)
    s.volume -= 4 * drop                       # without gravity the surface moves down unchanged
    for v, p in s.xyz.items():
        if len(s.walls[v]) < 3:
            p[2] -= drop
    s = settle(exe, s, folder, "film", h)
    verify(s, 1, 2, 1e-6)
    return s, s.volume - 4 * lowest(s)


def dry_area(s):
    return -sum(s.area_on_base(l) for l in s.loops() if all(w == 0 for _, _, w in l))


def follow(exe, s, folder, h, loops, euler, stop, steps=5, blocks=120):
    """Relax in blocks and verify each one. `stop` names the event that ends the run.

    Newton steps are added while the energy falls by less than 1e-3 per block.
    """
    log, newton = [], False
    for n in range(blocks):
        try:
            nxt = relax(exe, s, folder, f"b{n:03d}", h, steps, newton)
            r = verify(nxt, loops, euler, 1e-6)
        except (Refused, RuntimeError) as why:
            return s, log, f"refused: {why}"
        log.append(r)
        s = nxt
        why = stop(s)
        if why:
            return s, log, why
        change = abs(log[-2]["energy"] - r["energy"]) if n else 1
        newton = change < 1e-3
        if n > 5 and max(x["energy"] for x in log[-5:]) - min(x["energy"] for x in log[-5:]) < 1e-5:
            return s, log, "settled" if not r["touching"] else f"settled, {r['touching']} vertices touch a wall"
    return s, log, "open"


def stage1(exe, h, film):
    began, folder = time.time(), HERE / "runs" / f"s1-h{h:g}-film{film:g}"
    s, event = start(exe, folder, h, 60, film)
    (folder / "before.json").write_text(s.text())
    exact = prism.exact(60)
    row = dict(h=h, film=film, event=event, exact=exact, event_error=event / exact - 1)
    opened, r = transact(s, dry_patch, *((0.005, 45) if film == FILM else (0.1, 90)), 2, 0)
    row.update({k: r.get(k) for k in ("volume_jump", "turn", "loops", "euler", "reason")})
    row["surgery"] = "accepted" if r["accepted"] else "rolled back"
    if r["accepted"]:
        first = dry_area(opened)

        def stop(x):
            if dry_area(x) < first / 2:
                return "patch closes"
            return "contact lines meet" if neck(x) < h / 2 else ""
        end, log, why = follow(exe, opened, folder, h, 2, 0, stop)
        (folder / "after.json").write_text(end.text())
        row.update(outcome=why, blocks=len(log), most_touching=max((x["touching"] for x in log), default=0),
                   touching=log[-1]["touching"] if log else None, area_first=first, area_last=dry_area(end), neck=neck(end),
                   energy_before=s.energy(), energy_after=end.energy(),
                   volume_error=max(abs(x["volume"] / s.volume - 1) for x in log) if log else None,
                   kept="yes" if dry_area(end) > 2 * first else "rolled back")
        if why == "settled":
            row["modes"] = prism.modes(exe, end, folder)
        if row["kept"] != "yes":
            back = prism.State.load((folder / "before.json").read_text())
            assert back.digest() == s.digest()
    row["seconds"] = round(time.time() - began)
    return row


def table(name, rows):
    fields = list(dict.fromkeys(k for r in rows for k in r))
    (HERE / "reports").mkdir(exist_ok=True)
    with open(HERE / "reports" / name, "w", newline="") as f:
        out = csv.DictWriter(f, fields, lineterminator="\n")
        out.writeheader()
        out.writerows({k: f"{v:.8g}" if isinstance(v, float) else v for k, v in r.items()} for r in rows)
    for r in rows:
        print({k: (float(f"{v:.5g}") if isinstance(v, float) else v) for k, v in r.items()})


if __name__ == "__main__":
    exe, stage = str(Path(sys.argv[1]).resolve()), sys.argv[2]
    meshes = [float(a) for a in sys.argv[3:]] or [0.2, 0.1, 0.05]
    with ThreadPoolExecutor(6) as jobs:
        if stage == "1":
            table("stage1.csv", list(jobs.map(lambda c: stage1(exe, *c), [(h, f) for f in (FILM, 0.3) for h in meshes])))
