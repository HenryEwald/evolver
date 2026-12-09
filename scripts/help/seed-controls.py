#!/usr/bin/env python3
"""Seed the control help catalog (D-258 Task 2).

Merges three id sources into gui/help/controls.json (plan section 4.1):

  1. the action registry and the tutorial target catalog, as written by
     `evolver-gui --dump-help-seed FILE`;
  2. the control ledger written by `evolver-gui --verify-control-ledger DIR`
     (DIR/ledger.tsv);
  3. the existing catalog, whose entries are kept verbatim.

Each identity gets one entry. New entries carry the title, the short text
(ActionSpec.summary, the target description or the visible label), the
object, the workspace, the command, the shortcut and the manual link. Their
`what` is "TODO" and their `sources` is ["TODO"], to be written by hand
(Tasks 4-6); the lint's --allow-todo mode accepts them until then.

Usage:
  py -3 scripts/help/seed-controls.py --seed seed.json --ledger ledger.tsv \
      --catalog gui/help/controls.json [--out gui/help/controls.json]

Python 3 standard library only.
"""
import argparse
import csv
import json
import re
import sys
from collections import defaultdict

WORKSPACES = {"evolve", "design", "editor", "research", "global"}
TODO = "TODO"

# Ledger kinds that name a control a user operates, and how ui_act would
# operate it. A trailing "[on]" only records that the control was checked.
ACT_BY_CLASS = {
    "QPushButton": "trigger",
    "QToolButton": "trigger",
    "QCheckBox": "toggle",
    "QRadioButton": "select",
    "QComboBox": "select",
    "QSpinBox": "set",
    "QDoubleSpinBox": "set",
    "QLineEdit": "set",
}


def workspace_of(name):
    w = (name or "").strip().lower()
    return w if w in WORKSPACES and w != "global" else ""


def clean_label(label):
    """The last segment of a menu path, without accelerators or an ellipsis."""
    label = label.split(" > ")[-1].replace("&", "").strip()
    return re.sub(r"(\.\.\.|…)$", "", label).strip()


def stable_identity(ident):
    """Ledger ids that name a real object: not empty, not a synthetic '~'
    label, not a tab key ('dock tabs#Console') and not a free-text path."""
    return bool(ident) and not ident.startswith("~") and "#" not in ident \
        and " " not in ident


def act_of(kind, checkable):
    if kind.startswith("control:"):
        cls = kind[len("control:"):]
        on = cls.endswith("[on]")
        cls = cls.replace("[on]", "")
        act = ACT_BY_CLASS.get(cls)
        if act == "trigger" and (on or checkable):
            return "toggle"
        return act
    if kind in ("menu", "toolbar", "shortcut", "workspace"):
        return "toggle" if checkable else "trigger"
    if kind == "tab":
        return "select"
    return None


def read_ledger(path):
    """identity -> {workspaces, labels, shortcut, kinds, checkable}"""
    info = defaultdict(lambda: {"workspaces": set(), "labels": [], "shortcut": "",
                                "kinds": [], "checkable": False})
    with open(path, encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE):
            ident = row.get("id") or ""
            if not stable_identity(ident) or row.get("kind") in ("context",):
                continue
            rec = info[ident]
            w = workspace_of(row.get("workspace"))
            if w:
                rec["workspaces"].add(w)
            label = clean_label(row.get("label") or "")
            if label and label not in rec["labels"]:
                rec["labels"].append(label)
            if row.get("shortcut") and not rec["shortcut"]:
                rec["shortcut"] = row["shortcut"]
            kind = row.get("kind") or ""
            if kind not in rec["kinds"]:
                rec["kinds"].append(kind)
            if kind.endswith("[on]"):
                rec["checkable"] = True
    return info


def one_workspace(workspaces, fallback):
    return next(iter(workspaces)) if len(workspaces) == 1 else fallback


def new_entry(ident, obj, workspace, title, short):
    return {"id": ident, "object": obj, "workspace": workspace,
            "title": title or obj, "short": short or title or obj,
            "what": TODO, "sources": [TODO]}


def seed(seed_doc, ledger, catalog):
    entries = list(catalog.get("entries", []))
    ids = {e["id"] for e in entries}
    objects = {e["object"] for e in entries}
    added = []

    def add(entry, optional):
        for key, value in optional.items():
            if value:
                entry[key] = value
        added.append(entry)
        ids.add(entry["id"])
        objects.add(entry["object"])

    # A registry action's menu QAction is named action_<id>: fold its ledger
    # rows into the action's own identity rather than seeding a second entry.
    action_ids = {a["id"] for a in seed_doc["actions"]}
    for ident in [i for i in ledger if i.startswith("action_") and i[7:] in action_ids]:
        alias, target = ledger.pop(ident), ledger[ident[7:]]
        target["workspaces"] |= alias["workspaces"]
        target["shortcut"] = target["shortcut"] or alias["shortcut"]

    # Actions: the entry id and object are the ActionSpec id.
    for a in seed_doc["actions"]:
        if a["id"] in objects or a["id"] in ids:
            continue
        led = ledger.get(a["id"])
        if a.get("ribbonTab"):
            workspace = "design"
        else:
            workspace = one_workspace(led["workspaces"], "") if led else ""
            workspace = workspace or ("evolve" if a.get("commandTemplate") or a.get("letter")
                                      else "global")
        command = a.get("commandTemplate") or (f"'{a['letter']}'" if a.get("letter") else "")
        manual = a.get("manualFile") or ""
        if manual and a.get("manualAnchor"):
            manual += "#" + a["manualAnchor"]
        add(new_entry(a["id"], a["id"], workspace, clean_label(a.get("title") or ""),
                      a.get("summary") or ""),
            {"command": command, "shortcut": led["shortcut"] if led else "",
             "manual": manual, "act": "trigger"})

    # Tutorial targets: the entry id is the target id, the object its widget.
    for t in seed_doc["targets"]:
        if t["id"] in ids:
            continue
        led = ledger.get(t["objectName"])
        workspace = workspace_of(t.get("workspace")) or "global"
        act = act_of(led["kinds"][0], led["checkable"]) if led and led["kinds"] else None
        add(new_entry(t["id"], t["objectName"], workspace, t.get("label") or "",
                      t.get("description") or ""),
            {"shortcut": led["shortcut"] if led else "", "act": act})

    # Ledger identities not already covered: id <workspace>.<object>.
    for ident in sorted(ledger):
        if ident in objects or ident in ids:
            continue
        rec = ledger[ident]
        workspace = one_workspace(rec["workspaces"], "global")
        entry_id = f"{workspace}.{ident}"
        if entry_id in ids:
            continue
        label = rec["labels"][0] if rec["labels"] else ident
        kinds = [k for k in rec["kinds"] if k != "registry"]
        act = act_of(kinds[0], rec["checkable"]) if kinds else None
        add(new_entry(entry_id, ident, workspace, label, label),
            {"shortcut": rec["shortcut"], "act": act})

    order = {"evolve": 0, "design": 1, "editor": 2, "research": 3, "global": 4}
    added.sort(key=lambda e: (order[e["workspace"]], e["id"]))
    return {"format_version": 1, "entries": entries + added}, len(added)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--seed", required=True, help="JSON from --dump-help-seed")
    p.add_argument("--ledger", required=True, help="ledger.tsv from --verify-control-ledger")
    p.add_argument("--catalog", required=True, help="existing gui/help/controls.json")
    p.add_argument("--out", help="output file (default: overwrite --catalog)")
    args = p.parse_args()
    with open(args.seed, encoding="utf-8") as f:
        seed_doc = json.load(f)
    with open(args.catalog, encoding="utf-8") as f:
        catalog = json.load(f)
    if catalog.get("format_version") != 1:
        sys.exit("catalog format_version is not 1")
    doc, count = seed(seed_doc, read_ledger(args.ledger), catalog)
    with open(args.out or args.catalog, "w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"kept {len(doc['entries']) - count} entries, added {count}, total {len(doc['entries'])}")


if __name__ == "__main__":
    main()
