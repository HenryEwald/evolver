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


def fan(s, v):
    """Triangles round a contact vertex, from the edge that arrives at it to the one that leaves."""
    step = {}
    for t in s.tris:
        if v in t:
            i = t.index(v)
            step[t[(i + 1) % 3]] = (t[(i + 2) % 3], t)
    first = [u for u in step if u not in {b for b, _ in step.values()}]
    if len(first) != 1:
        raise Refused(f"the surface round vertex {v} is not a single fan")
    ring, tris = first, []
    while ring[-1] in step:
        u, t = step[ring[-1]]
        ring.append(u)
        tris.append(t)
    return ring, tris


def split_vertex(s, v, first, last):
    """Replace v by `first` on the leading part of its fan and by `last` on the rest.

    The new triangle that joins them goes where the smallest angle of the changed ones is largest.
    Returns {new triangle: old one}.
    """
    ring, tris = fan(s, v)

    def quality(t):
        p = [s.xyz[u] for u in t]
        best = 180.0
        for i in range(3):
            a, b = p[(i + 1) % 3] - p[i], p[(i + 2) % 3] - p[i]
            best = min(best, degrees(acos(np.clip(a @ b / np.linalg.norm(a) / np.linalg.norm(b), -1, 1))))
        return best

    def build(k):
        kept = {tuple(first if u == v else u for u in t): t for t in tris[:k]}
        kept.update({tuple(last if u == v else u for u in t): t for t in tris[k:]})
        return kept, (first, ring[k], last)
    kept, new = max((build(k) for k in range(len(ring))), key=lambda b: min(map(quality, [*b[0], b[1]])))
    s.tris = [t for t in s.tris if v not in t] + [*kept, new]
    return kept


def move_contact(s, old, new, wall):
    """The contact edges of `wall` at vertex old now end at new."""
    for (a, b), w in list(s.contact.items()):
        if old in (a, b) and w == wall:
            del s.contact[a, b]
            s.contact[new if a == old else a, new if b == old else b] = w


def split_corner(s, pair, size):
    """Stage 2: the contact point on the vertical edge of walls `pair` passes the three-wall corner."""
    ends = {v for e in s.contact for v in e}
    top = [v for v in ends if s.walls[v] == set(pair)]
    foot = [v for v, w in s.walls.items() if w == {0, *pair}]
    if len(top) != 1 or len(foot) != 1:
        raise Refused(f"{len(top)} contact points on the edge of walls {pair}")
    v, k = top[0], foot[0]
    corner = s.xyz[k]
    point = {w: s.new(corner - size * NORMAL[o], (0, w)) for w, o in (pair, pair[::-1])}
    leaving = next(w for (a, b), w in s.contact.items() if a == v)
    arriving = next(w for (a, b), w in s.contact.items() if b == v)
    # The surface runs against the contact line: its fan starts at the edge that leaves v.
    a, b = point[leaving], point[arriving]
    old = {frozenset(t): t for t in s.tris}
    ring, _ = fan(s, v)
    if (ring[0], v) in s.contact or (v, ring[-1]) in s.contact:
        a, b = b, a
    kept = split_vertex(s, v, a, b)
    for w in pair:
        move_contact(s, v, point[w], w)
    s.contact[point[arriving], point[leaving]] = 0
    wet = []
    for p, q, w, o in s.wet:
        if {p, q} == {v, k}:
            continue
        side = w or o
        wet.append((point[side] if p == k else p, point[side] if q == k else q, w, o))
    s.wet = wet
    del s.xyz[v], s.walls[v], s.xyz[k], s.walls[k]
    assert all(frozenset(t) in old for t in kept.values())
    return dict(kept={**{t: t for t in s.tris if frozenset(t) in old}, **kept})


def wetted_edge(s, wall):
    """The one wetted part of the base edge of a side wall, with its length."""
    parts = [(p, q, w, o) for p, q, w, o in s.wet if {w, o} == {0, wall}]
    if len(parts) != 1:
        raise Refused(f"{len(parts)} wetted parts on the base edge of wall {wall}")
    p, q = parts[0][:2]
    return parts[0], float(np.linalg.norm(s.xyz[p] - s.xyz[q]))


def merge_edge(s, wall, longest):
    """Stage 3: the dry parts of a base edge join; the contact lines on base and wall separate."""
    part, length = wetted_edge(s, wall)
    if length > longest:
        raise Refused(f"the wetted part is {length:.3g} long, over {longest:.3g}")
    ends = {v for e in s.contact for v in e}
    if any(v not in ends or s.walls[v] != {0, wall} for v in part[:2]):
        raise Refused("the wetted part does not end at two contact points")
    old = {frozenset(t) for t in s.tris}
    lift = length / 2
    low, high, kept = {}, {}, {}
    for v in part[:2]:
        low[v] = s.new(s.xyz[v] - lift * NORMAL[wall], (0,))
        high[v] = s.new(s.xyz[v] + [0, 0, lift], (wall,))
    for v in part[:2]:
        ring, _ = fan(s, v)
        # The surface edge (v, ring[0]) or (ring[-1], v) is a contact edge; see which wall it is on.
        first = s.contact.get((ring[0], v), s.contact.get((v, ring[0])))
        a, b = (low[v], high[v]) if first == 0 else (high[v], low[v])
        done = split_vertex(s, v, a, b)
        kept = {t: src for t, src in kept.items() if t in s.tris}
        for t, src in done.items():
            kept[t] = kept_source(src, low, high, part)
        move_contact(s, v, low[v], 0)
        move_contact(s, v, high[v], wall)
        del s.xyz[v], s.walls[v]
    s.wet.remove(part)
    p, q, w, _ = part                    # p to q runs along the boundary of w, q to p along the other
    if w == 0:
        s.contact[low[p], low[q]], s.contact[high[q], high[p]] = 0, wall
        s.tris += [(low[q], low[p], high[p]), (low[q], high[p], high[q])]
    else:
        s.contact[high[p], high[q]], s.contact[low[q], low[p]] = wall, 0
        s.tris += [(low[p], low[q], high[q]), (low[p], high[q], high[p])]
    return dict(kept={**{t: t for t in s.tris if frozenset(t) in old}, **kept}, edge_length=length)


def kept_source(tri, low, high, part):
    """The original triangle behind one that may already carry a split vertex."""
    back = {new: v for table in (low, high) for v, new in table.items()}
    return tuple(back.get(u, u) for u in tri)
