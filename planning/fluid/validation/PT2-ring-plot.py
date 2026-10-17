# Phase A V25 / HW3 plots and results table from the runner's rows.csv.
# Usage: python planning/fluid/validation/PT2-ring-plot.py rows.csv selection.json outdir
# Expected state: the selected valid post-push state of lowest energy.
# Range: min..max over the valid states that survived a push at that Bond
# number and fill: post-push sweep rows and vent/outflow rows. Fills without a valid state are
# listed as unresolved and are not drawn.
import csv
import json
import math
import os
import sys
import textwrap

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

SURFACE = "#fcfcfb"
INK = "#0b0b0b"
INK2 = "#52514e"
GRID = "#e4e3df"
SERIES = {0.0: "#2a78d6", 0.3: "#eb6834"}
SHAPE = {"W1": "one window", "W2": "two windows", "W3": "C (three windows)", "W4": "ring"}


def load(rows_csv, sel_json):
    rows = []
    with open(rows_csv, newline="") as f:
        for r in csv.DictReader(f):
            if r["valid"] != "true":
                continue
            for k in ("bond", "fill", "energy", "xl", "yl", "zl", "xg", "yg", "zg", "area"):
                r[k] = float(r[k])
            r["fill"] = round(r["fill"], 2)
            rows.append(r)
    sel = json.load(open(sel_json))
    return rows, sel


def summarize(rows, sel):
    out = []
    for s in sel:
        b, f = s["bond"], round(s["fill"], 2)
        # Range members survived a push: post-push rows and vent/outflow rows.
        states = [r for r in rows if r["bond"] == b and r["fill"] == f and
                  r["label"].endswith(("-shake", "-vent", "-outflow"))]
        best = s["best"]
        rec = {"bond": b, "fill": f, "states": len(states)}
        if best is None:
            rec["seed"] = ""
            out.append(rec)
            continue
        rec.update(seed=best["seed"], energy=best["energy"], xl=best["xl"], yl=best["yl"],
                   zl=best["zl"], rho=math.hypot(best["xl"], best["yl"]))
        for k in ("xl", "yl", "zl"):
            vals = [r[k] for r in states]
            rec[k + "_min"], rec[k + "_max"] = min(vals), max(vals)
        rhos = [math.hypot(r["xl"], r["yl"]) for r in states]
        rec["rho_min"], rec["rho_max"] = min(rhos), max(rhos)
        rec["seeds"] = "+".join(sorted({r["seed"] for r in states}))
        out.append(rec)
    return out


def style(ax):
    ax.set_facecolor(SURFACE)
    ax.grid(True, color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(INK2)
    ax.tick_params(colors=INK2, labelsize=9)
    ax.xaxis.label.set_color(INK)
    ax.yaxis.label.set_color(INK)
    ax.set_xlim(0.17, 0.83)
    ax.set_xticks([0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8])


def series(ax, recs, key, color, label=None):
    # One entry per fill; NaN breaks the line where no valid state exists.
    recs = sorted(recs, key=lambda r: r["fill"])
    nan = float("nan")
    xs = [r["fill"] for r in recs]
    ys = [r[key] if r.get("seed") else nan for r in recs]
    lo = [r[key] - r[key + "_min"] if r.get("seed") else nan for r in recs]
    hi = [r[key + "_max"] - r[key] if r.get("seed") else nan for r in recs]
    ax.errorbar(xs, ys, yerr=[lo, hi], color=color, linewidth=2, marker="o", markersize=6,
                markeredgecolor=SURFACE, markeredgewidth=1.5, capsize=3, elinewidth=1.2, label=label)
    # Label the shape once where it starts, never every point.
    prev = None
    for r in recs:
        if r.get("seed") and r["seed"] != prev:
            right = r["fill"] > 0.7
            ax.annotate(SHAPE[r["seed"]], (r["fill"], r[key]), textcoords="offset points",
                        xytext=(-6 if right else 6, 8), ha="right" if right else "left",
                        fontsize=8, color=INK2)
        prev = r.get("seed") or None


def part(recs, bond, outdir, name, title):
    rs = [r for r in recs if r["bond"] == bond]
    fig, axes = plt.subplots(1, 2, figsize=(11, 4.4), facecolor=SURFACE)
    lateral = "rho" if bond == 0 else "yl"
    for ax, key, ylab in ((axes[0], "zl", "Liquid centroid z (tank axis, RD)"),
                          (axes[1], lateral, "Liquid centroid distance from axis (RD)"
                           if bond == 0 else "Liquid centroid y (RD)")):
        style(ax)
        series(ax, rs, key, SERIES[bond])
        ax.set_xlabel("Liquid fill fraction")
        ax.set_ylabel(ylab)
    missing = [f'{r["fill"]:.2f}' for r in rs if not r.get("seed")]
    note = "Dots: lowest-energy valid state. Bars: range over all valid states (seed shapes and vent/outflow pushes)."
    if missing:
        note += " No valid state at fill " + ", ".join(missing) + "."
    fig.suptitle(title, color=INK, fontsize=12)
    fig.text(0.5, 0.01, "\n".join(textwrap.wrap(note, 150)), ha="center", va="bottom",
             color=INK2, fontsize=8.5)
    fig.subplots_adjust(left=0.08, right=0.98, top=0.88, bottom=0.2, wspace=0.25)
    fig.savefig(os.path.join(outdir, name), dpi=150, facecolor=SURFACE)
    plt.close(fig)


def combined(recs, outdir):
    fig, ax = plt.subplots(figsize=(6.4, 4.4), facecolor=SURFACE)
    style(ax)
    for bond in (0.0, 0.3):
        rs = sorted([r for r in recs if r["bond"] == bond], key=lambda r: r["fill"])
        ax.plot([r["fill"] for r in rs], [r["zl"] if r.get("seed") else float("nan") for r in rs],
                color=SERIES[bond], linewidth=2,
                marker="o", markersize=6, markeredgecolor=SURFACE, markeredgewidth=1.5,
                label=f"Bo = {bond:g}")
    ax.set_xlabel("Liquid fill fraction")
    ax.set_ylabel("Liquid centroid z (tank axis, RD)")
    ax.legend(frameon=False, labelcolor=INK, fontsize=9)
    fig.suptitle("Expected liquid centroid height, Bo = 0 and Bo = 0.3 (+y)", color=INK, fontsize=11)
    fig.subplots_adjust(left=0.14, right=0.97, top=0.9, bottom=0.13)
    fig.savefig(os.path.join(outdir, "hw3-centroid-z-both.png"), dpi=150, facecolor=SURFACE)
    plt.close(fig)


def main():
    rows_csv, sel_json, outdir = sys.argv[1:4]
    os.makedirs(outdir, exist_ok=True)
    rows, sel = load(rows_csv, sel_json)
    recs = summarize(rows, sel)
    cols = ["bond", "fill", "seed", "states", "seeds", "energy", "xl", "yl", "zl", "rho",
            "xl_min", "xl_max", "yl_min", "yl_max", "zl_min", "zl_max", "rho_min", "rho_max"]
    with open(os.path.join(outdir, "hw3-liquid-centroid.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(cols)
        for r in recs:
            w.writerow([("%.10g" % r[c]) if isinstance(r.get(c), float) else r.get(c, "") for c in cols])
    part(recs, 0.0, outdir, "hw3-part-B-bo0.png", "Part B: liquid centroid, Bo = 0")
    part(recs, 0.3, outdir, "hw3-part-C-bo0.3.png", "Part C: liquid centroid, Bo = 0.3 along +y (gas toward +y)")
    combined(recs, outdir)


if __name__ == "__main__":
    main()
