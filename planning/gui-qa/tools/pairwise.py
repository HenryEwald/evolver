"""Deterministic all-pairs generator for the GUI quality campaign.

Writes planning/gui-qa/pairwise.tsv: for each control family, a set of cases
that covers every pair of values across the charter's test dimensions
(GOAL.md, "Test dimensions"). Values a family cannot use (for example an input
path that does not reach it) are removed per family before generation.

Usage: py -3 planning/gui-qa/tools/pairwise.py [out.tsv]
The output is stable: the same inputs give the same rows in the same order.
"""
import itertools
import sys
from pathlib import Path

SIZES = ["1024x640", "1280x720", "1366x768", "1600x960", "1920x1080", "2560x1440"]
SCALES = ["1", "1.25", "1.5", "2"]
THEMES = ["System", "Dark", "Light"]
PRESENTATIONS = ["Studio", "Legacy"]
WORKSPACES = ["Explore / Evolve", "Editor", "Design"]
INPUTS = ["toolbar", "menu", "shortcut", "search", "context", "console", "keyboard"]
MODELS = ["none", "string", "film", "quadratic", "simplex", "torus", "large", "fluid"]
STATES = ["idle", "busy", "after-error", "after-reload", "engine-exited"]

# Family: (summary, dimension overrides). A dimension absent from the overrides
# uses every value. Restrictions follow the inventory (inventory/*.tsv).
FAMILIES = {
    "file": ("Open, recent, save snapshot, export, workspace save/load, run command file",
             {"inputs": ["toolbar", "menu", "shortcut", "search", "console", "keyboard"]}),
    "evolve": ("Step, run N, stop, force stop, solver settings",
               {"inputs": ["toolbar", "menu", "shortcut", "search", "console", "keyboard"],
                "workspaces": ["Explore / Evolve", "Design"]}),
    "mesh": ("Refine, equiangulate, delete, pop, average, mesh settings",
             {"inputs": ["menu", "search", "console", "keyboard", "context"],
              "workspaces": ["Explore / Evolve", "Design"]}),
    "view": ("Camera drag, view cube, zoom, fit, presets, presentation, display styles",
             {"inputs": ["toolbar", "menu", "shortcut", "search", "context", "console", "keyboard"],
              "workspaces": ["Explore / Evolve", "Design"]}),
    "selection": ("Pick, box select, selection dock, selection-scoped forms",
                  {"inputs": ["context", "menu", "search", "keyboard"],
                   "workspaces": ["Explore / Evolve"],
                   "models": ["string", "film", "quadratic", "simplex", "torus", "large"]}),
    "console": ("Command terminal, history, completion, transcript",
                {"inputs": ["console", "keyboard", "shortcut"],
                 "workspaces": ["Explore / Evolve", "Editor"]}),
    "editor": ("Editor workspace: open, edit, diagnostics, apply, run script, find",
               {"inputs": ["toolbar", "menu", "shortcut", "context", "keyboard"],
                "workspaces": ["Editor"]}),
    "design": ("Design workspace: ribbon, sketch, properties, generate, run, results",
               {"inputs": ["toolbar", "menu", "shortcut", "context", "keyboard"],
                "workspaces": ["Design"],
                "models": ["none", "fluid"]}),
    "docks": ("Dock show/hide/float/tab, reset layout, workspace switch",
              {"inputs": ["menu", "context", "keyboard", "shortcut"]}),
    "preferences": ("Theme, presentation, startup workspace, automation preferences",
                    {"inputs": ["menu", "keyboard", "search"]}),
    "dialogs": ("Action forms, action search, startup options, save review, sweep, templates",
                {"inputs": ["menu", "search", "keyboard", "shortcut"]}),
    "analysis": ("Inspector, model tree, analysis, checkpoints, history, files",
                 {"inputs": ["menu", "context", "keyboard", "search"],
                  "workspaces": ["Explore / Evolve"]}),
}

DIMS = [("size", SIZES), ("scale", SCALES), ("theme", THEMES), ("presentation", PRESENTATIONS),
        ("workspace", WORKSPACES), ("input", INPUTS), ("model", MODELS), ("state", STATES)]
KEY = {"size": "sizes", "scale": "scales", "theme": "themes", "presentation": "presentations",
       "workspace": "workspaces", "input": "inputs", "model": "models", "state": "states"}


def allpairs(dims):
    """Greedy all-pairs: deterministic, ties broken by value order."""
    names = [n for n, _ in dims]
    values = [v for _, v in dims]
    uncovered = set()
    for i, j in itertools.combinations(range(len(dims)), 2):
        for a in values[i]:
            for b in values[j]:
                uncovered.add((i, a, j, b))
    rows = []
    while uncovered:
        # Seed with the first uncovered pair (sorted for determinism).
        i, a, j, b = min(uncovered, key=lambda p: (p[0], values[p[0]].index(p[1]), p[2], values[p[2]].index(p[3])))
        row = [None] * len(dims)
        row[i], row[j] = a, b
        for k in range(len(dims)):
            if row[k] is not None:
                continue
            best, gain = values[k][0], -1
            for v in values[k]:
                g = 0
                for m in range(len(dims)):
                    if m == k or row[m] is None:
                        continue
                    p = (m, row[m], k, v) if m < k else (k, v, m, row[m])
                    g += p in uncovered
                if g > gain:
                    best, gain = v, g
            row[k] = best
        for m, n in itertools.combinations(range(len(dims)), 2):
            uncovered.discard((m, row[m], n, row[n]))
        rows.append(row)
    return names, rows


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "pairwise.tsv"
    lines = ["# Generated by planning/gui-qa/tools/pairwise.py; do not edit by hand.",
             "# Each row is one pairwise case for a control family. Result columns live in LEDGER.md.",
             "case\tfamily\t" + "\t".join(n for n, _ in DIMS)]
    total = 0
    for family, (_, overrides) in FAMILIES.items():
        dims = [(n, overrides.get(KEY[n], v)) for n, v in DIMS]
        names, rows = allpairs(dims)
        for idx, row in enumerate(rows, 1):
            lines.append(f"PW-{family}-{idx:03d}\t{family}\t" + "\t".join(row))
        total += len(rows)
        print(f"{family}: {len(rows)} cases")
    out.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"total {total} cases -> {out}")


if __name__ == "__main__":
    main()
