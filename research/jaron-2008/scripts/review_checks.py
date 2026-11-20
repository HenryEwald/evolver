"""Advisory checks behind reports/capillary-channels-review.md (2026-11-17).

Read-only. Nothing here is a research result: no target status, table or
manifest is written. Run from anywhere:

    py -3 research/jaron-2008/scripts/review_checks.py [branches|limits|filament|regime|fig13|reach|rim] [MAP]

MAP is a frozen map folder under the project (default data/results/ellipse-map-3).

branches  per (AR, family, theta): points, negative-mode counts, the largest
          energy-continuity residual |dE - 0.5 (P1 + P2) dV| and where it is.
limits    each boundary with the probe record of its first failed point.
filament  2-D liquid filament in the major-axis end of the ellipse: P*(fill)
          and energy per volume e/A (the slope dE*/dV* of a long end drop).
regime    which (AR, theta) have a filament optimum, against the plug slope.
fig13     paper Fig. 13 annulus traces against the axisymmetric annulus in a
          circular tube (first integral of the gui/fluid/meniscus.cpp ODE).
reach     volume at which the AR 1.1 end drop's contact line first passes
          x = -L_F, where the second end cap of Jaron's stadium begins.
rim       largest azimuthal gap between contact vertices on each archived plug.
"""
import collections
import csv
import json
import math
import pathlib
import re
import sys

import numpy as np
from scipy.integrate import quad
from scipy.optimize import brentq
from scipy.special import ellipe

ROOT = pathlib.Path(__file__).resolve().parent.parent
FAMILY = {"2536": "end", "8b59": "plug", "2d62": "side", "1ac1": "sleeve"}


def ellipse(ar):
    """Semi-axes and L_ref of the ellipse with perimeter 2 pi."""
    b = 2 * math.pi / (4 * ar * ellipe(1 - 1 / ar**2))
    return ar * b, b, math.sqrt(ar * b * b)


def table(folder, name):
    with open(ROOT / folder / f"{name}.csv", encoding="utf-8") as f:
        rows = csv.reader(f)
        head = [c.split(" [")[0] for c in next(rows)]
        return [dict(zip(head, row)) for row in rows]


def groups(points):
    out = collections.defaultdict(list)
    for p in points:
        out[(p["geometry"], p["family"][:4], p["theta"])].append(p)
    return out


def ordered(keys):
    return sorted(keys, key=lambda k: (k[1], float(k[0]), float(k[2])))


def branches(folder):
    print("AR family theta | points V_low V_high | points with negative modes, largest count | "
          "largest |dE - trapezoid(P) dV| in E* at V*")
    for key, rows in ((k, v) for k, v in sorted(groups(table(folder, "points")).items(),
                                                key=lambda kv: (kv[0][1], float(kv[0][0]), float(kv[0][2])))):
        L = ellipse(float(key[0]))[2]
        rows = sorted(rows, key=lambda p: float(p["v"]))
        negative = [int(float(p["negative"])) for p in rows]
        worst = (0.0, 0.0)
        for a, b in zip(rows, rows[1:]):
            dv = (float(b["v"]) - float(a["v"])) * L**3
            if dv <= 0:
                continue
            residual = float(b["energy"]) - float(a["energy"]) - 0.5 * (float(a["pressure"]) + float(b["pressure"])) * dv
            worst = max(worst, (abs(residual) / L**2, float(b["v"])))
        print(key[0], FAMILY.get(key[1], key[1]), key[2], "|", len(rows), f"{float(rows[0]['v']):.3f}",
              f"{float(rows[-1]['v']):.3f}", "|", sum(n > 0 for n in negative), max(negative),
              "| %.4f at %.3f" % worst)


def limits(folder):
    points = table(folder, "points")
    searches = collections.defaultdict(set)
    for p in points:
        found = re.search(r"runs/([^/]+)/", p["dump"])
        if found:
            searches[(p["geometry"], p["family"][:4], p["theta"])].add(found.group(1))
    cache = {}
    for b in sorted(table(folder, "boundaries"),
                    key=lambda b: (b["family"][:4], float(b["geometry"]), float(b["theta"]), float(b["v_ok"]))):
        key = (b["geometry"], b["family"][:4], b["theta"])
        ok, fail = float(b["v_ok"]), float(b["v_fail"])
        print(FAMILY.get(key[1], key[1]), key[0], key[2], f"ok {ok:.4f} fail {fail:.4f}", b["cause"])
        if ok == fail:
            continue
        for run in sorted(searches[key]):
            if run not in cache:
                path = ROOT / "runs" / run / "existence.json"
                cache[run] = json.loads(path.read_text(encoding="utf-8"))["rows"] if path.exists() else []
            for row in cache[run]:
                try:
                    v = float(row.get("v_star", row["v"]))
                except (KeyError, TypeError, ValueError):
                    continue
                if abs(v - fail) < 2e-4:
                    print("    first failed:", run, "negative", row.get("negative"), "lambda_min",
                          str(row.get("lambda_min"))[:11], "events", row.get("events"), "signature",
                          row.get("signature"))


def filament(_folder):
    """Circular-arc meniscus symmetric about the major axis, meeting both walls at theta.

    Contact at (x, +-y). alpha is the wall's half-opening toward the tip, so the
    half chord is y = r cos(theta + alpha). Liquid lies between the tip and the arc.
    """
    for ar, theta in ((1.5, 10), (1.5, 20), (1.5, 40), (3.0, 40), (3.0, 60), (1.1, 10)):
        a, b, L = ellipse(ar)
        t = math.radians(theta)
        rows = []
        for x in np.linspace(0.9 * a, -0.6 * a, 151):
            y = b * math.sqrt(1 - x * x / a / a)
            alpha = math.atan2(b * b / a / a * x, y)
            c = math.cos(t + alpha)
            if c <= 1e-6:
                continue
            r = y / c
            half = math.asin(min(1.0, y / r))
            area = 2 * quad(lambda s: b * math.sqrt(max(1 - s * s / a / a, 0)), x, a)[0] \
                - r * r * (half - math.sin(half) * math.cos(half))
            phi = math.acos(max(-1.0, min(1.0, x / a)))
            wetted = 2 * quad(lambda u: math.hypot(a * math.sin(u), b * math.cos(u)), 0, phi)[0]
            if area > 0:
                rows.append((x / a, -L / r, area / L**2, (2 * r * half - math.cos(t) * wetted) / area * L))
        print(f"AR {ar} theta {theta}: x/a, P*, filled area/L_ref^2, e/A (= dE*/dV* of a long filament)")
        print("   " + "  ".join("%.2f %.3f %.2f %.3f" % row for row in rows[::15]))
        # e/A always falls to the plug value -cos(theta) 2/L_ref at full filling. A filament
        # regime needs an interior local minimum before that (there P* = e/A).
        dips = [i for i in range(1, len(rows) - 1) if rows[i][3] < rows[i - 1][3] and rows[i][3] < rows[i + 1][3]]
        if dips:
            i = dips[0]
            barrier = max(row[3] for row in rows[i:]) - rows[i][3]
            print("   interior minimum of e/A %.4f at x/a %.2f (P* %.4f, filled area %.2f); barrier to the plug side %.4f"
                  % (rows[i][3], rows[i][0], rows[i][1], rows[i][2], barrier))
        else:
            print("   no interior minimum: e/A falls monotonically toward the plug value %.4f" % (-math.cos(t) * 2 / L))


def regime(_folder):
    """Where a filament optimum exists, and whether it undercuts the plug per unit volume."""
    print("AR: theta -> interior minimum of e/A | plug slope -cos(theta) 2/L_ref   (* filament lower per volume)")
    for ar in (1.1, 1.5, 2.0, 3.0, 5.0):
        a, b, L = ellipse(ar)
        out = []
        for theta in (5, 10, 15, 20, 25, 30, 40):
            t = math.radians(theta)
            values = []
            for x in np.linspace(0.998 * a, -0.6 * a, 1200):
                y = b * math.sqrt(1 - x * x / a / a)
                c = math.cos(t + math.atan2(b * b / a / a * x, y))
                if c <= 1e-6:
                    continue
                r = y / c
                half = math.asin(min(1.0, y / r))
                area = 2 * quad(lambda s: b * math.sqrt(max(1 - s * s / a / a, 0)), x, a)[0] \
                    - r * r * (half - math.sin(half) * math.cos(half))
                phi = math.acos(max(-1.0, min(1.0, x / a)))
                wetted = 2 * quad(lambda u: math.hypot(a * math.sin(u), b * math.cos(u)), 0, phi)[0]
                if area > 1e-6:
                    values.append((2 * r * half - math.cos(t) * wetted) / area * L)
            dips = [v for i, v in enumerate(values[1:-1], 1) if v < values[i - 1] and v < values[i + 1]]
            plug = -math.cos(t) * 2 / L
            out.append("%d: %s | %.3f" % (theta, ("%.3f%s" % (dips[0], " *" if dips[0] < plug else "")) if dips else "none", plug))
        print(f"  AR {ar}: " + ";  ".join(out))


def annulus(volume, theta, radius=1.0):
    """Energy of the axisymmetric annulus in a circular tube: thick and thin branch."""
    t = math.radians(theta)

    def state(r0):
        k = 2 * (radius * math.cos(t) - r0) / (radius**2 - r0 * r0)
        c = r0 - k * r0 * r0 / 2
        cosphi = lambda r: (k * r * r / 2 + c) / r
        if np.any(np.abs(cosphi(np.linspace(r0, radius, 400)[1:])) > 1):
            return None

        def part(s, which):
            r = r0 + (radius - r0) * s * s
            dr = 2 * (radius - r0) * s
            cp = cosphi(r)
            sp = math.sqrt(max(1 - cp * cp, 1e-300))
            dz, ds = cp / sp * dr, dr / sp
            return {"z": dz, "V": 2 * math.pi * (radius**2 - r * r) * dz, "A": 4 * math.pi * r * ds}[which]

        z, v, area = (quad(part, 0, 1, args=(w,), limit=200)[0] for w in "zVA")
        return v, area - math.cos(t) * 2 * math.pi * radius * 2 * z

    grid = np.linspace(0.01, 0.999, 500)
    states = [state(r) for r in grid]
    found = []
    for (ra, sa), (rb, sb) in zip(zip(grid, states), zip(grid[1:], states[1:])):
        if sa and sb and (sa[0] - volume) * (sb[0] - volume) <= 0:
            root = brentq(lambda r: state(r)[0] - volume, ra, rb, xtol=1e-13)
            found.append((root, state(root)[1]))
    return [energy for _, energy in sorted(found, reverse=True)]


def trace(name):
    with open(ROOT / "figures" / name / "trace.csv", encoding="utf-8") as f:
        rows = csv.reader(f)
        next(rows)
        return [(float(a), float(b)) for a, b in rows]


def fig13(_folder):
    print("paper Fig. 13, AR 1.01: trace E* against the circular annulus (thick branch); difference")
    for theta in (10, 15, 20, 25, 30, 35, 40, 45):
        curve = trace(f"paper-fig13-AR1.01-theta{theta}")
        out = []
        for volume in (2.0, 2.5, 3.0, 3.5, 4.0, 4.5, 5.0):
            near = [y for x, y in curve if abs(x - volume) < 0.03]
            exact = annulus(volume, theta)
            if near and exact:
                value = sum(near) / len(near)
                out.append("V %.1f: %.2f vs %.2f (%+.2f)" % (volume, value, exact[0], value - exact[0]))
        print(f"  theta {theta}: " + "; ".join(out))


def reach(folder):
    a = ellipse(1.1)[0]
    lf = (1.1 - 1) * math.pi / (2 * (1.1 - 1) + math.pi)   # stadium L_F at AR 1.1, Eqs. 5-8
    print(f"AR 1.1 end drop: lowest x on the contact line (a = {a:.3f}; second stadium cap begins at x = -{lf:.3f})")
    for theta, rows in ((k[2], v) for k, v in sorted(groups(table(folder, "points")).items(),
                                                     key=lambda kv: float(kv[0][2]))
                        if k[0] == "1.1" and k[1] == "2536"):
        last = None
        for p in sorted(rows, key=lambda p: float(p["v"])):
            dump = ROOT / p["dump"].split("jaron-2008/")[-1]
            if not dump.exists():
                continue
            lowest, inside = None, False
            with open(dump, encoding="utf-8", errors="replace") as f:
                for line in f:
                    if line.startswith("vertices"):
                        inside = True
                    elif line.startswith("edges"):
                        break
                    elif inside:
                        found = re.match(r"\s*\d+\s+(\S+)\s+\S+\s+\S+.*constraints?\s+([\d\s]+)", line)
                        if found and "1" in found.group(2).split():
                            x = float(found.group(1))
                            lowest = x if lowest is None else min(lowest, x)
            if lowest is None:
                continue
            if lowest < -lf:
                print(f"  theta {theta}: between V* {last[0]:.2f} (x {last[1]:+.3f}) and "
                      f"{float(p['v']):.2f} (x {lowest:+.3f})" if last else f"  theta {theta}: at the first point")
                break
            last = (float(p["v"]), lowest)


def rim(folder):
    """Boundary edges occur once on the two open menisci in interface.txt."""
    print("AR theta | dumps | smallest and largest per-dump maximum rim interval (deg) | worst run")
    for (ar, family, theta), rows in sorted(groups(table(folder, "points")).items()):
        if FAMILY.get(family) != "plug":
            continue
        a, b, _ = ellipse(float(ar))
        maxima = []
        for row in rows:
            source = ROOT/"runs"/row["run_id"]/"interface.txt"
            incidence = collections.Counter()
            xy = {}
            for line in source.read_text(encoding="utf-8").splitlines():
                fields = line.split()
                if fields[:1] == ["v"]:
                    xy[int(fields[1])] = (float(fields[2])/a, float(fields[3])/b)
                elif fields[:1] == ["f"]:
                    i, j, k = map(int, fields[1:4])
                    incidence.update((min(u, v), max(u, v)) for u, v in ((i, j), (j, k), (k, i)))
            angles = []
            for (i, j), n in incidence.items():
                if n != 1:
                    continue
                x1, y1 = xy[i]
                x2, y2 = xy[j]
                if max(abs(math.hypot(x1, y1)-1), abs(math.hypot(x2, y2)-1)) > 1e-6:
                    raise ValueError(f"Open edge off the ellipse in {source}")
                angles.append(math.degrees(abs(math.atan2(x1*y2-x2*y1, x1*x2+y1*y2))))
            maxima.append((max(angles), row["run_id"]))
        largest, run = max(maxima)
        print(ar, theta, "|", len(maxima), "| %.2f %.2f |" % (min(maxima)[0], largest), run)


if __name__ == "__main__":
    names = [a for a in sys.argv[1:] if not a.startswith("data") and "/" not in a]
    folder = next((a for a in sys.argv[1:] if a not in names), "data/results/ellipse-map-3")
    for name in names or ["branches", "limits", "filament", "regime", "fig13", "reach"]:
        print(f"\n== {name} ==")
        {"branches": branches, "limits": limits, "filament": filament, "regime": regime, "fig13": fig13, "reach": reach,
         "rim": rim}[name](folder)
