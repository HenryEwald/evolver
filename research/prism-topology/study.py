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
from surgery import dry_patch, merge_edge, split_corner, transact, wetted_edge

HERE = Path(__file__).resolve().parent
FILM = 0.005


def lowest(s):
    return min(p[2] for v, p in s.xyz.items() if len(s.walls[v]) < 3)


def start(exe, folder, h, theta, film, height=None):
    """Relaxed pool whose `height` (the lowest point) is `film` above the base, and the event volume it implies."""
    height = height or lowest
    s = settle(exe, pool(h, theta, 1.0), folder, "pool", h)
    drop = float(height(s) - film)
    s.volume -= 4 * drop                       # without gravity the surface moves down unchanged
    for v, p in s.xyz.items():
        if len(s.walls[v]) < 3:
            p[2] -= drop
    s = settle(exe, s, folder, "film", h)
    verify(s, 1, 2, 1e-6)
    return s, s.volume - 4 * height(s)


def dry_area(s):
    return -sum(s.area_on_base(l) for l in s.loops() if all(w == 0 for _, _, w in l))


def follow(exe, s, folder, h, loops, euler, stop, steps=None, blocks=120, seek=True, far=None):
    """Relax in blocks and verify each one. `stop` names the event that ends the run.

    While the energy changes by less than 1e-3 per block, Newton steps are added. They lead to the
    nearest equilibrium, stable or not; modes() then tells which. With `far`, a block that fails or
    that far(old, new) calls too long is repeated from the saved state, first without
    cleaning the mesh and then with a quarter of the steps.
    """
    if stop(s):
        return s, [], stop(s)
    log, newton, wait, steps = [], False, 0, steps or round(1 / h)
    full, calm, clean = steps, 0, True
    for n in range(blocks):
        try:
            nxt = relax(exe, s, folder, f"b{n:03d}", h, steps, newton, clean=clean and calm < 10)
            r = verify(nxt, loops, euler, 1e-6)
            if newton and abs(r["energy"] - s.energy()) > 0.02:
                raise Refused("a Newton step went far")
            if far and steps > 0 and far(s, nxt):
                raise Refused("the block went too far")
        except (Refused, RuntimeError) as why:
            if far and steps > 0:
                newton, steps, clean = False, steps if clean else steps // 4, False
                continue
            if not newton:
                return s, log, f"refused: {str(why).splitlines()[0]}"
            newton, wait = False, 5            # too far from an equilibrium: repeat the block without
            continue
        log.append(r)
        calm += newton       # after ten Newton blocks the mesh is left alone
        steps, clean = min(full, 2 * steps + 1), True
        s = nxt
        why = stop(s)
        if why:
            return s, log, why
        change = abs(log[-2]["energy"] - r["energy"]) if len(log) > 1 else 1
        newton, wait = seek and change < 1e-3 and wait == 0, max(0, wait - 1)
        if n > 5 and seek and max(x["energy"] for x in log[-5:]) - min(x["energy"] for x in log[-5:]) < 5e-5:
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
        end, log, why = follow(exe, opened, folder, h, 2, 0, stop, min(10, round(1 / h)) if film == FILM else 1, seek=film == FILM)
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


def corners(s):
    """Mean height of the contact points on the vertical edges."""
    z = [s.xyz[v][2] for v, w in s.walls.items() if w in map(set, prism.CORNERS)]
    return sum(z) / len(z)


def dry_corners(s):
    return 4 - s.wetted()[0]


def shortest(s):
    return min(wetted_edge(s, w)[1] for w in (1, 2, 3, 4))


def stage2(exe, h, film):
    """Split the four corners one after the other, then relax. Returns the row and the last state."""
    began, folder = time.time(), HERE / "runs" / f"s2-h{h:g}-film{film:g}"
    s, event = start(exe, folder, h, 120, film, corners)
    (folder / "before.json").write_text(s.text())
    exact = prism.exact(120)
    row = dict(h=h, film=film, event=event, exact=exact, event_error=event / exact - 1, splits=0)
    trial, limits = s, (0.005, 45) if film == FILM else (0.1, 90)
    for pair in prism.CORNERS:
        trial, r = transact(trial, lambda x: split_corner(x, pair, h / 4 if film == FILM else 0.05), *limits, 1, 2)
        arcs = sum(1 for l in trial.loops() for a, b in zip(l, l[1:] + l[:1]) if a[2] != 0 and b[2] == 0)
        row["volume_jump"] = max(row.get("volume_jump", 0), abs(r.get("volume_jump", 0)))
        row["turn"] = max(row.get("turn", 0), r.get("turn", 0))
        if not r["accepted"] or arcs != row["splits"] + 1:
            row.update(surgery="rolled back", reason=r.get("reason", f"{arcs} contact arcs on the base"))
            return row, s
        row["splits"] += 1
    first = dry_corners(trial)
    (folder / "split.json").write_text(trial.text())

    def stop(x):
        if dry_corners(x) < first * 0.8:
            return "corners refill"
        return "wetted base edge is short" if shortest(x) < h / 2 else ""
    end, log, why = follow(exe, trial, folder, h, 1, 2, stop, None if film == FILM else 1, seek=film == FILM)
    (folder / "after.json").write_text(end.text())
    row.update(surgery="accepted", outcome=why, blocks=len(log), dry_first=first, dry_last=dry_corners(end),
               edge_first=shortest(trial), edge_last=shortest(end),
               most_touching=max((x["touching"] for x in log), default=0),
               energy_before=s.energy(), energy_after=end.energy(),
               volume_error=max((abs(x["volume"] / s.volume - 1) for x in log), default=None),
               kept="yes" if dry_corners(end) > 2 * first else "rolled back")
    if why == "settled":
        row["modes"] = prism.modes(exe, end, folder)
    if row["kept"] != "yes":
        end = prism.State.load((folder / "before.json").read_text())
        assert end.digest() == s.digest()
    row["seconds"] = round(time.time() - began)
    return row, end


def lean(s):
    """Stage 3's bias: thin the liquid by 10% along y, so it retreats from the walls y = 1 and y = -1."""
    s = s.copy()
    for v, p in s.xyz.items():
        if s.walls[v] <= {0}:
            p[1] *= 0.9
        elif s.walls[v] == {0, 1} or s.walls[v] == {0, 3}:
            p[1] *= 1.1                       # the wetted parts at x = 1 and x = -1 grow
        elif s.walls[v] in ({0, 2}, {0, 4}):
            p[0] *= 0.9
    return s


def patches(s):
    """Contact loops that lie on side walls only."""
    return [l for l in s.loops() if all(w != 0 for _, _, w in l)]


def stage3(exe, h):
    """Continue from stage 2: lean, relax, merge each base edge whose wetted part gets short."""
    began, folder = time.time(), HERE / "runs" / f"s3-h{h:g}"
    source = HERE / "runs" / f"s2-h{h:g}-film{FILM:g}"
    row = dict(h=h, merges=0, walls="")
    early = prism.State.load((source / "split.json").read_text())
    _, r = transact(early, lambda x: merge_edge(x, 2, h / 2), 0.005, 45, 2, 2)
    row["control"] = "accepted" if r["accepted"] else "refused: " + r["reason"]
    s = prism.State.load((source / "after.json").read_text())
    row["energy_start"] = s.energy()
    s = lean(s)

    def left(x):
        """Side walls whose base edge is still wetted."""
        return [w for w in (1, 2, 3, 4) if any({a, b} == {0, w} for _, _, a, b in x.wet)]

    def stop(x):
        if any(wetted_edge(x, w)[1] < h / 2 for w in left(x)):
            return "wetted base edge is short"
        if any(x.wetted().get(w, 0) < h * h for w in {l[0][2] for l in patches(x)}):
            return "wall patch vanishes"
        return ""

    def far(x, y):
        """The block ran past the event: a merge is due at h/2."""
        return any(wetted_edge(y, w)[1] < h / 4 for w in left(x))
    errors, blocks, why = [], 0, ""
    for part in range(6):
        s, log, why = follow(exe, s, folder / f"part{part}", h, 1 + row["merges"], 2, stop, round(2 / h), 90,
                             row["merges"] > 0, far)       # Newton steps would lead back to the saddle
        errors += [abs(x["volume"] / s.volume - 1) for x in log]
        blocks += len(log)
        if why != "wetted base edge is short":
            break
        for wall in left(s):
            if wetted_edge(s, wall)[1] >= h / 2:
                continue
            (folder / f"before-{wall}.json").write_text(s.text())
            s, r = transact(s, lambda x: merge_edge(x, wall, h / 2), 0.005, 45, 2 + row["merges"], 2)
            row["volume_jump"] = max(row.get("volume_jump", 0), abs(r.get("volume_jump", 0)))
            row["turn"] = max(row.get("turn", 0), r.get("turn", 0))
            if not r["accepted"]:
                row.update(surgery="rolled back", reason=r["reason"])
                return row
            row["merges"] += 1
            row["patch_at_merge"], row["loops_at_merge"], row["euler_at_merge"] = (
                s.wetted()[wall], r["loops"], r["euler"])
            (folder / f"merged-{wall}.json").write_text(s.text())
            row["walls"] += str(wall)
    (folder / "after.json").write_text(s.text())
    row.update(surgery="accepted" if row["merges"] else "none", outcome=why, blocks=blocks,
               loops=len(s.loops()), energy_end=s.energy(), volume_error=max(errors, default=None),
               **{f"wet{w}": a for w, a in sorted(s.wetted().items())})
    if why == "settled":
        row["modes"] = prism.modes(exe, s, folder)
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
        if stage == "2":
            rows = jobs.map(lambda c: stage2(exe, *c)[0], [(h, f) for f in (FILM, 0.3) for h in meshes])
            table("stage2.csv", list(rows))
        if stage == "3":
            table("stage3.csv", list(jobs.map(lambda h: stage3(exe, h), meshes)))
