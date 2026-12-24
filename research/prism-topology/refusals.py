"""Ambiguous or damaged states must be refused and leave the saved state unchanged.

py refusals.py   (after study.py stages 1 and 2 on h = 0.1; no engine needed)
"""
from pathlib import Path

from prism import CORNERS, Refused, State, verify
from surgery import dry_patch, merge_edge, split_corner, transact

RUNS = Path(__file__).resolve().parent / "runs"
pool, corner, split = (State.load((RUNS / f).read_text()) for f in (
    "s1-h0.1-film0.005/before.json", "s2-h0.1-film0.005/before.json", "s2-h0.1-film0.005/split.json"))
passed = True


def refused(name, state, change, *limits):
    global passed
    before = state.digest()
    kept, r = transact(state, change, *limits)
    ok = not r["accepted"] and kept is state and state.digest() == before
    passed &= ok
    print("ok  " if ok else "FAIL", name, "-", r.get("reason", "accepted"))


def damaged(name, state, damage):
    global passed
    s = state.copy()
    damage(s)
    try:
        verify(s, 1, 2, 1e-6)
        ok, why = False, "accepted"
    except Refused as error:
        ok, why = True, error
    passed &= ok
    print("ok  " if ok else "FAIL", name, "-", why)


free = sorted((v for v in pool.xyz if not pool.walls[v]), key=lambda v: pool.xyz[v][2])
star = {u for t in pool.tris if free[0] in t for u in t}
twin = pool.copy()
twin.xyz[next(v for v in free if v not in star)][2] = pool.xyz[free[0]][2]
rim = pool.copy()
rim.xyz[next(u for t in rim.tris for u in t if not rim.walls[u] and any(rim.walls[w] for w in t))][2] = 1e-4
refused("two lowest points", twin, dry_patch, 0.005, 45, 2, 0)
refused("lowest point next to a wall", rim, dry_patch, 0.005, 45, 2, 0)
refused("volume limit", pool, dry_patch, 1e-9, 45, 2, 0)
refused("turning limit", pool, dry_patch, 0.005, 0.1, 2, 0)
refused("wrong expected loops", pool, dry_patch, 0.005, 45, 1, 0)
pair = next(iter(CORNERS))
refused("corner already split", split, lambda s: split_corner(s, pair, 0.02), 0.005, 45, 1, 2)
refused("merge on a pool with wet corners", corner, lambda s: merge_edge(s, 1, 9), 0.005, 45, 2, 2)
refused("long wetted part", split, lambda s: merge_edge(s, 1, 0.05), 0.005, 45, 2, 2)


def flip(s):
    a, b, c = s.tris[0]
    s.tris[0] = (a, c, b)


def flip_all(s):
    s.tris = [(a, c, b) for a, b, c in s.tris]
    s.contact = {(b, a): w for (a, b), w in s.contact.items()}
    s.wet = [(b, a, w, o) for a, b, w, o in s.wet]


damaged("one triangle reversed", split, flip)
damaged("whole body reversed", split, flip_all)
damaged("one triangle missing", split, lambda s: s.tris.pop())
damaged("wrong target volume", split, lambda s: setattr(s, "volume", s.volume * 1.0001))
damaged("vertex under the base", pool, lambda s: s.xyz[free[0]].__setitem__(2, -0.001))
print("RESULT", "PASS" if passed else "FAIL")
