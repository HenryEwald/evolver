#!/usr/bin/env python3
"""V14: publish visual-authoring coverage separately from operational UI coverage.

Reads gui/authoring/coverage.csv (visual authoring inventory) and
gui/commands/coverage.csv (operational action inventory), plus the V14 corpus
measurements, and writes two separate reports:

  planning/gui/coverage-authoring.md
  planning/gui/coverage-operational.md

It fails (exit 1) when the two inventories share a row id, when an outstanding
authoring row has no numbered continuation card, or when a row the V14 corpus
audit shows as source-only is marked implemented.  Phase 21 (coordinator
session): an outstanding operational row must name its numbered card too.
Run from any directory:

  py -3 planning/gui/validation/V14-coverage.py [--tally CSV]

--tally names a newer source-only-tally.csv (written by --verify-acceptance)
to check and report instead of V14's; card 21d uses its own acceptance run's,
because a card that closes a row the V14 corpus showed as source-only
(data.aliases, fe/sphere.fe) must be checked against the current importer.
"""

from __future__ import annotations

import csv
import sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
GUI = ROOT / "planning" / "gui"
EVIDENCE = GUI / "validation" / "V14-native"
ERRORS: list[str] = []


def rows(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def authoring_class(status: str) -> str:
    if status.startswith("implemented"):
        return "visual"
    if status == "classified":
        return "classified"
    if status == "reviewed_exclusion":   # D-238: the visual builder was removed
        return "excluded"
    if status.startswith("partial"):
        return "partial"
    if status.startswith("opaque"):
        return "source-only"
    return "not started"


def operational_class(status: str) -> str:
    if status in ("implemented", "implemented_ide"):   # implemented_ide: D-238 Editor
        return "implemented"
    if status == "excluded_reviewed":
        return "excluded"
    if status == "implemented_partial":
        return "partial"
    if status == "authoring_row":
        return "moved"
    return "not started"


authoring = rows(ROOT / "gui" / "authoring" / "coverage.csv")
operational = rows(ROOT / "gui" / "commands" / "coverage.csv")
TALLY = EVIDENCE / "source-only-tally.csv"
if "--tally" in sys.argv[1:-1]:
    TALLY = Path(sys.argv[sys.argv.index("--tally") + 1]).resolve()
tally = rows(TALLY) if TALLY.exists() else []
programs = rows(EVIDENCE / "corpus-programs.csv") if (EVIDENCE / "corpus-programs.csv").exists() else []
models = rows(EVIDENCE / "corpus-models.csv") if (EVIDENCE / "corpus-models.csv").exists() else []
catalog = rows(EVIDENCE / "catalog-expressions.csv") if (EVIDENCE / "catalog-expressions.csv").exists() else []

shared = {r["id"] for r in authoring} & {r["id"] for r in operational
                                          if operational_class(r["implementation_status"]) != "moved"}
if shared:
    ERRORS.append("rows in both inventories: " + ", ".join(sorted(shared)))

by_id = {r["id"]: r for r in authoring}
for row in authoring:
    cls = authoring_class(row["implementation_status"])
    if cls not in ("visual", "classified", "excluded") and not row.get("continuation_card"):
        ERRORS.append(f"{row['id']}: outstanding without a continuation card")
    card = row.get("continuation_card")
    if card and not (GUI / "sessions" / f"{card}.md").exists():
        ERRORS.append(f"{row['id']}: card {card} missing")
for item in tally:
    row = by_id.get(item["coverage_row"])
    if row is None:
        ERRORS.append(f"source-only text names no inventory row: {item['coverage_row']}")
    elif authoring_class(row["implementation_status"]) == "visual":
        ERRORS.append(f"{row['id']}: implemented but the corpus has source-only text for it")

o_cards: dict[str, list[str]] = defaultdict(list)
for row in operational:
    if operational_class(row["implementation_status"]) in ("partial", "not started"):
        card = row.get("continuation_card", "")
        if not card:
            ERRORS.append(f"{row['id']}: outstanding operational row without a continuation card")
        elif not (GUI / "sessions" / f"{card}.md").exists():
            ERRORS.append(f"{row['id']}: card {card} missing")
        else:
            o_cards[card].append(row["id"])

# ---- authoring report -------------------------------------------------------
a_counts = Counter(authoring_class(r["implementation_status"]) for r in authoring)
a_denominator = len(authoring) - a_counts["classified"] - a_counts["excluded"]
cards: dict[str, list[str]] = defaultdict(list)
for r in authoring:
    if r.get("continuation_card"):
        cards[r["continuation_card"]].append(r["id"])
source_only = {t["coverage_row"]: int(t["occurrences"]) for t in tally}


def card_key(name: str) -> tuple[int, str]:
    suffix = name[2:]
    return (len(suffix), suffix)


def pct(n: int, d: int) -> str:
    return f"{100.0 * n / d:.1f}%" if d else "n/a"


out = []
out.append("# Visual-authoring coverage")
out.append("")
out.append("Generated by `planning/gui/validation/V14-coverage.py` from")
out.append("`gui/authoring/coverage.csv` and the V14 corpus audit")
out.append("(`planning/gui/validation/V14-native/`). This is the visual model-builder and")
out.append("programming inventory. It is published separately from the operational UI")
out.append("inventory ([coverage-operational.md](coverage-operational.md)); neither")
out.append("denominator counts rows of the other.")
if TALLY != EVIDENCE / "source-only-tally.csv":
    out.append("The source-only tally is the newer "
               f"`{TALLY.relative_to(ROOT).as_posix()}`; the corpus figures below are V14's.")
out.append("")
out.append("A row counts as **visual** only when its constructs are authored with visual")
out.append("editors and verified against a real engine. A source-only region, an opaque")
out.append("block or a raw-text box never counts. Outstanding rows require numbered")
out.append("phase-21 cards. Since D-238 (the Editor workspace replaced the visual builders)")
out.append("a row also counts as visual when its constructs are written, checked and applied")
out.append("in the Editor against a real engine (`implemented_ide`); rows whose visual builder")
out.append("was removed are reviewed exclusions. Coverage closure alone does not certify a release: the")
out.append("clean-install and release-audit gates are tracked in [STATUS.md](STATUS.md).")
out.append("")
out.append("## Denominator")
out.append("")
out.append("| Class | Rows | Share of denominator |")
out.append("| --- | --- | --- |")
for cls in ("visual", "partial", "source-only", "not started"):
    out.append(f"| {cls} | {a_counts[cls]} | {pct(a_counts[cls], a_denominator)} |")
out.append(f"| **denominator** | **{a_denominator}** | 100% |")
out.append(f"| classified non-action (reviewed, not counted) | {a_counts['classified']} | - |")
out.append(f"| reviewed exclusions, D-238 (not counted) | {a_counts['excluded']} | - |")
out.append("")
open_cards = {r["continuation_card"] for r in authoring
              if authoring_class(r["implementation_status"]) not in ("visual", "classified", "excluded")
              and r.get("continuation_card")}
out.append(f"Visual: **{a_counts['visual']} of {a_denominator}**. Outstanding: "
           f"**{a_denominator - a_counts['visual']}** rows on **{len(open_cards)}** cards.")
out.append("")
if models or programs or catalog:
    out.append("## Measured on the sample corpus (V14)")
    out.append("")
    if models:
        valid = sum(r["text_valid"] == "1" for r in models)
        clean = sum(r["text_valid"] == "1" and r["opaque_regions"] == "0" for r in models)
        out.append(f"- Datafiles `fe/*.fe`: {len(models)} imported; {valid} valid text; {clean} with no "
                   "source-only region (every sample carries at least its read section, which is a program).")
    if programs:
        valid = sum(r["valid"] == "1" for r in programs)
        clean = sum(r["valid"] == "1" and r["opaque_blocks"] == "0" and r["opaque_expression_nodes"] == "0"
                    for r in programs)
        lossless = sum(r["lossless"] == "1" for r in programs)
        out.append(f"- Programs (`fe/*.cmd` and every read section): {len(programs)} imported; {valid} valid; "
                   f"{clean} entirely visual; {lossless}/{valid} valid imports keep their exact bytes.")
    if catalog:
        t = defaultdict(lambda: [0, 0])
        for r in catalog:
            t[r["table"]][1] += 1
            t[r["table"]][0] += r["result"] == "typed"
        out.append("- Lexer catalogs imported one name at a time: " +
                   ", ".join(f"`{k}` {v[0]}/{v[1]} typed" for k, v in sorted(t.items())) + ".")
    out.append("")
out.append("## Rows")
out.append("")
out.append("| Row | Category | Status | Class | Source-only occurrences (corpus) | Card |")
out.append("| --- | --- | --- | --- | --- | --- |")
for r in authoring:
    cls = authoring_class(r["implementation_status"])
    card = r.get("continuation_card", "")
    link = f"[{card}](sessions/{card}.md)" if card else ""
    out.append(f"| `{r['id']}` | {r['category']} | {r['implementation_status']} | {cls} | "
               f"{source_only.get(r['id'], '')} | {link} |")
out.append("")
out.append("## Phase-21 authoring cards")
out.append("")
out.append("| Card | Rows |")
out.append("| --- | --- |")
for card in sorted(cards, key=card_key):
    out.append(f"| [{card}](sessions/{card}.md) | " + ", ".join(f"`{x}`" for x in cards[card]) + " |")
out.append("| [21ab1](sessions/21ab1.md), [21ab2](sessions/21ab2.md), [21ab3](sessions/21ab3.md) | kept-text model gesture performance target (no inventory row; closed by 21ab3) |")
out.append("")
(GUI / "coverage-authoring.md").write_text("\n".join(out), encoding="utf-8", newline="\n")

# ---- operational report -----------------------------------------------------
o_counts = Counter(operational_class(r["implementation_status"]) for r in operational)
o_denominator = len(operational) - o_counts["excluded"] - o_counts["moved"]
by_category: dict[str, Counter] = defaultdict(Counter)
for r in operational:
    by_category[r["category"]][operational_class(r["implementation_status"])] += 1
out = []
out.append("# Operational UI coverage")
out.append("")
out.append("Generated by `planning/gui/validation/V14-coverage.py` from")
out.append("`gui/commands/coverage.csv` (one row per user-facing operation, phase 01 and")
out.append("phases 11-20). It is published separately from visual-authoring coverage")
out.append("([coverage-authoring.md](coverage-authoring.md)); a program block or a model")
out.append("declaration is not an operational row, and an operation is not an authoring row.")
out.append("")
out.append("A guided form or control counts; a raw-command box does not. Every")
out.append("outstanding row names its numbered card (column `continuation_card`), generated")
out.append("by the phase-21 coordinator ([session 21](sessions/21.md)).")
out.append("Coverage closure alone does not certify a release: the clean-install and")
out.append("release-audit gates are tracked in [STATUS.md](STATUS.md).")
out.append("")
out.append("## Denominator")
out.append("")
out.append("| Class | Rows | Share of denominator |")
out.append("| --- | --- | --- |")
for cls in ("implemented", "partial", "not started"):
    out.append(f"| {cls} | {o_counts[cls]} | {pct(o_counts[cls], o_denominator)} |")
out.append(f"| **denominator** | **{o_denominator}** | 100% |")
out.append(f"| reviewed exclusions (not counted) | {o_counts['excluded']} | - |")
out.append(f"| language constructs counted in the authoring inventory (not counted here) | {o_counts['moved']} | - |")
out.append("")
out.append("## By category")
out.append("")
out.append("| Category | Implemented | Partial | Not started | Excluded |")
out.append("| --- | --- | --- | --- | --- |")
for cat in sorted(by_category):
    c = by_category[cat]
    out.append(f"| {cat} | {c['implemented']} | {c['partial']} | {c['not started']} | {c['excluded']} |")
out.append("")
out.append("## Outstanding rows")
out.append("")
out.append("| Row | Category | Status | Card |")
out.append("| --- | --- | --- | --- |")
for r in operational:
    if operational_class(r["implementation_status"]) in ("partial", "not started"):
        card = r.get("continuation_card", "")
        link = f"[{card}](sessions/{card}.md)" if card else ""
        out.append(f"| `{r['id']}` | {r['category']} | {r['implementation_status']} | {link} |")
out.append("")
out.append("## Continuation cards (phase 21 must close)")
out.append("")
out.append("| Card | Rows |")
out.append("| --- | --- |")
for card in sorted(o_cards, key=card_key):
    out.append(f"| [{card}](sessions/{card}.md) | " + ", ".join(f"`{x}`" for x in o_cards[card]) + " |")
out.append("")
(GUI / "coverage-operational.md").write_text("\n".join(out), encoding="utf-8", newline="\n")

print(f"authoring: {a_counts['visual']}/{a_denominator} visual; partial {a_counts['partial']}, "
      f"source-only {a_counts['source-only']}, not started {a_counts['not started']}; "
      f"classified {a_counts['classified']}; open row cards {len(open_cards)} "
      f"({len(cards)} recorded, performance cards 21ab1, 21ab2 and 21ab3 closed)")
print(f"operational: {o_counts['implemented']}/{o_denominator} implemented; partial {o_counts['partial']}, "
      f"not started {o_counts['not started']}; excluded {o_counts['excluded']}; moved to authoring {o_counts['moved']}; "
      f"cards {len(o_cards)}")
if ERRORS:
    for e in ERRORS:
        print("FAIL:", e)
    sys.exit(1)
print("PASS: the two inventories are disjoint and published separately; every outstanding authoring row "
      "and every outstanding operational row has a numbered card; no implemented row keeps source-only text in the corpus")
