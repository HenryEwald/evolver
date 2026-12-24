"""The three contact topology changes. Each works on a copy and is checked before it is kept."""
from math import acos, degrees

import numpy as np

from prism import NORMAL, OFFSET, Refused, verify


def transact(s, change, volume_tol, turn_tol, loops, euler):
    """Return (new state, report). On any refusal the original is returned, hash checked."""
    before, trial = s.digest(), s.copy()
    start = s.measured()
    old = {frozenset(t): s.normal(t) for t in s.tris}
    report = dict(accepted=False)
    try:
        report.update(change(trial) or {})
        kept = report.pop("kept")            # new triangle -> triangle it came from
        turn = 0.0
        for new, source in kept.items():
            a, b = trial.normal(new), old[frozenset(source)]
            turn = max(turn, degrees(acos(np.clip(a @ b / np.linalg.norm(a) / np.linalg.norm(b), -1, 1))))
        jump = trial.measured() / start - 1
        report.update(volume_jump=jump, turn=turn)
        if abs(jump) > volume_tol:
            raise Refused(f"volume changes by {jump:.3g}")
        if turn > turn_tol:
            raise Refused(f"a kept triangle turns by {turn:.0f} degrees")
        report.update(verify(trial, loops, euler), accepted=True)
    except Refused as why:
        report["reason"] = str(why)
    if s.digest() != before:
        raise AssertionError("the saved state was changed")
    return (trial if report["accepted"] else s), report


def dry_patch(s):
    """Stage 1: remove the triangles round the lowest vertex and put their rim on the base."""
    free = {v: p[2] for v, p in s.xyz.items() if not s.walls[v]}
    v = min(free, key=free.get)
    star = [t for t in s.tris if v in t]
    patch = {u for t in star for u in t}
    if any(s.walls[u] for u in patch):
        raise Refused("the patch touches a wall")
    if any(z < free[v] + 1e-6 and u not in patch for u, z in free.items()):
        raise Refused("more than one lowest point")
    s.tris = [t for t in s.tris if v not in t]
    for t in star:
        i = t.index(v)
        a, b = t[(i + 1) % 3], t[(i + 2) % 3]     # the hole lies left of a to b, as seen from above
        s.contact[a, b] = 0
        s.xyz[a][2], s.walls[a] = 0.0, frozenset([0])
    del s.xyz[v], s.walls[v]
    loop = next(l for l in s.loops() if l[0][2] == 0)
    area = s.area_on_base(loop)
    if area >= 0:
        raise Refused(f"signed patch area {area}")
    return dict(kept={t: t for t in s.tris}, patch_area=area)
