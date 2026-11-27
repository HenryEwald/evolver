#!/usr/bin/env python3
"""Summarise or compare control ledgers written by --verify-control-ledger (D-244).

    compare_ledger.py summary LEDGER.tsv
    compare_ledger.py compare BASE.tsv CANDIDATE.tsv [OUT.tsv]

A ledger row is one control in one state and workspace, with the path a user
takes to it and that path's click count (-1: not reachable there). The
comparison takes, for each control the baseline could reach, its cheapest
baseline path over all states and the candidate's cheapest path to the same
identity in the same workspace. Replaced selector widgets are matched through
REPLACED below; everything else matches by stable identity (registry action
ID or object name). Standard library only.
"""
import csv, re, sys
from collections import defaultdict

FAMILIES = ("registry", "menu", "toolbar", "control", "tab", "dock", "shortcut", "context", "workspace")

# Pre-redesign selectors whose job moved to a redesigned control (D-244).
REPLACED = {
    "workspaceMode": "workspace bar (workspaceEvolve, workspaceEditor, workspaceDesign)",
    "ribbonWorkspace": "workspace bar (workspaceEvolve, workspaceEditor, workspaceDesign)",
}

def family(kind):
    k = kind.split(":")[0]
    return "control" if k in ("control", "toolbar") else k

def load(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))

def portable(label):
    # Recent-file entries carry the checkout's absolute path; compare by file name.
    head, sep, tail = label.partition("Open recent > ")
    return head + sep + re.split(r"[\\/]", tail)[-1] if sep else label

def key(r):
    ident = r["id"]
    if not ident or ident.startswith("~"):
        ident = "~" + portable(r["label"])
    if family(r["kind"]) in ("tab",):
        ident = r["id"]
    return (r["workspace"], family(r["kind"]), ident)

def best(rows):
    out = {}
    for r in rows:
        k = key(r)
        c = int(r["clicks"])
        prev = out.get(k)
        if prev is None or (c >= 0 and (prev[0] < 0 or c < prev[0])):
            out[k] = (c, r["path"], r["state"], r["label"])
    return out

def summary(path):
    rows = load(path)
    per = defaultdict(lambda: defaultdict(lambda: [0, 0]))
    for r in rows:
        per[(r["state"], r["workspace"])][family(r["kind"])][0 if int(r["clicks"]) >= 0 else 1] += 1
    print("state\tworkspace\t" + "\t".join(f + " (reach/unreach)" for f in FAMILIES))
    for (s, w), fam in sorted(per.items()):
        print(f"{s}\t{w}\t" + "\t".join(f"{fam[f][0]}/{fam[f][1]}" for f in FAMILIES))
    b = best(rows)
    reach = [k for k, v in b.items() if v[0] >= 0]
    print(f"\nunique identities {len(b)}, reachable in some state {len(reach)}")
    print("\nEvolve and Design docks in the loaded state (clicks from the default arrangement):")
    for r in rows:
        if r["state"] == "loaded" and family(r["kind"]) == "dock" and r["workspace"] in ("Evolve", "Design"):
            print(f"  {r['workspace']}\t{r['id']}\t{r['label']}\t{r['clicks']}\t{r['path']}")
    print("\nWorkspace switch gestures (loaded):")
    for r in rows:
        if r["state"] == "loaded" and r["kind"] == "workspace":
            print(f"  from {r['workspace']}\t{r['label']}\t{r['clicks']}\t{r['path']}")

def compare(base_path, cand_path, out_path=None):
    base, cand = best(load(base_path)), best(load(cand_path))
    cand_by_id = defaultdict(list)
    for (w, f, i), v in cand.items():
        cand_by_id[i].append((w, f, v))
    # A control that moved to another container in the same workspace (a
    # toolbar button now reached through its menu entry or shortcut) is found
    # by its visible label: the last segment of a menu path, or the label.
    cand_by_label = {}
    for (w, f, i), v in cand.items():
        if v[0] < 0:
            continue
        label = v[3].split(" > ")[-1].strip()
        k = (w, label)
        if k not in cand_by_label or v[0] < cand_by_label[k][0]:
            cand_by_label[k] = (v[0], f"{f}: {v[1]}")
    result = []
    counts = defaultdict(int)
    for (w, f, i), (c, path, state, label) in sorted(base.items()):
        if c < 0:
            continue
        status, new_path, new_c = "", "", ""
        if i in REPLACED and not ((w, f, i) in cand and cand[(w, f, i)][0] >= 0):
            status, new_path = "replaced", REPLACED[i]
        elif (w, f, i) in cand and cand[(w, f, i)][0] >= 0:
            nc, npath = cand[(w, f, i)][0], cand[(w, f, i)][1]
            new_path, new_c = npath, str(nc)
            status = "same" if nc == c else ("cheaper" if nc < c else "costlier")
        else:
            elsewhere = [(cw, cf, v) for cw, cf, v in cand_by_id.get(i, []) if v[0] >= 0 and cw == w]
            if elsewhere:
                cw, cf, v = min(elsewhere, key=lambda e: e[2][0])
                new_path, new_c = f"{cf}: {v[1]}", str(v[0])
                status = "same" if v[0] == c else ("cheaper" if v[0] < c else "costlier")
            elif (w, label.split(" > ")[-1].strip()) in cand_by_label:
                nc, npath = cand_by_label[(w, label.split(" > ")[-1].strip())]
                new_path, new_c = "moved: " + npath, str(nc)
                status = "same" if nc == c else ("cheaper" if nc < c else "costlier")
            elif cand_by_id.get(i):
                status, new_path = "other workspace", "; ".join(f"{cw} {cf}" for cw, cf, v in cand_by_id[i] if v[0] >= 0) or "unreachable"
            else:
                status = "missing"
        counts[status] += 1
        result.append((w, f, i, label, path, str(c), new_path, new_c, status))
    if out_path:
        with open(out_path, "w", newline="", encoding="utf-8") as f:
            wr = csv.writer(f, delimiter="\t", lineterminator="\n")
            wr.writerow(["workspace", "family", "id", "label", "old_path", "old_clicks", "new_path", "new_clicks", "status"])
            wr.writerows(result)
    print("baseline-reachable identities:", sum(counts.values()))
    for k in sorted(counts):
        print(f"  {k}: {counts[k]}")
    for row in result:
        if row[-1] in ("missing", "costlier", "other workspace"):
            print("  " + "\t".join(row))
    return counts

if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "summary":
        summary(sys.argv[2])
    elif len(sys.argv) >= 4 and sys.argv[1] == "compare":
        compare(sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else None)
    else:
        sys.exit(__doc__)
