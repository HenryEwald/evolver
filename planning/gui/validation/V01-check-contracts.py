#!/usr/bin/env python3
"""Static acceptance gate for V01 authoring contracts."""

from __future__ import annotations

import csv
import re
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
AUTHORING = ROOT / "gui" / "authoring"
ERRORS: list[str] = []
CHECKS = 0


def check(condition: bool, message: str) -> None:
    global CHECKS
    CHECKS += 1
    if not condition:
        ERRORS.append(message)


def rows(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def paths_exist(spec: str, label: str) -> None:
    for raw in spec.split(";"):
        path = raw.split(":", 1)[0] if raw.startswith("src/") else raw
        check((ROOT / path).exists(), f"{label}: missing path {path}")


coverage = rows(AUTHORING / "coverage.csv")
fixtures = rows(AUTHORING / "fixtures.csv")
families = rows(AUTHORING / "grammar-families.csv")
actions = rows(ROOT / "gui" / "commands" / "coverage.csv")

coverage_ids = [row["id"] for row in coverage]
fixture_coverage = [row["coverage_id"] for row in fixtures]
fixture_ids = {row["fixture_id"] for row in fixtures}
action_ids = [row["id"] for row in actions]

check(len(coverage_ids) == len(set(coverage_ids)), "duplicate authoring coverage id")
check(len(action_ids) == len(set(action_ids)), "duplicate action coverage id")
check(len(fixture_coverage) == len(set(fixture_coverage)), "duplicate fixture mapping")
check(set(coverage_ids) == set(fixture_coverage), "every coverage row must have exactly one fixture mapping")
check(len(actions) >= 100, "accepted action registry inventory is unexpectedly small")

required_contracts = {
    "author.model_ir", "author.program_ir", "author.identity",
    "author.runtime_binding", "source.map", "source.lossless",
    "sync.text_visual", "undo.document", "execution.engine_authority",
    "program.action_blocks",
}
check(required_contracts <= set(coverage_ids), "one or more V01 contract rows are absent")
for row in coverage:
    check(bool(row["visual_representation"].strip()), f"{row['id']}: no visual representation")
    check(bool(row["phase_owner"].strip()), f"{row['id']}: no phase owner")
    paths_exist(row["source_reference"], row["id"])

for row in fixtures:
    check(bool(row["required_observation"].strip()), f"{row['coverage_id']}: empty fixture assertion")
    paths_exist(row["fixture_path"], row["coverage_id"])

family_ids = [row["family_id"] for row in families]
check(len(family_ids) == len(set(family_ids)), "duplicate grammar family id")
required_family_prefixes = {"lexer", "datafile", "grammar", "synchronization"}
check(required_family_prefixes <= {item.split(".", 1)[0] for item in family_ids},
      "lexer/datafile/grammar/synchronization family missing")
for row in families:
    check(bool(row["visual_representation"].strip()), f"{row['family_id']}: no visual representation")
    check(row["fixture_id"] in fixture_ids, f"{row['family_id']}: unknown fixture {row['fixture_id']}")
    for coverage_id in row["coverage_ids"].split(";"):
        check(coverage_id in coverage_ids, f"{row['family_id']}: unknown coverage row {coverage_id}")
    for name in filter(None, row["continuation_card"].split(";")):
        card = ROOT / "planning" / "gui" / "sessions" / f"{name}.md"
        check(card.exists(), f"{row['family_id']}: missing continuation {card.name}")

# V14 (D-077): every coverage row that is not implemented or a classified
# non-action names the numbered phase-21 card that closes it.
for row in coverage:
    status = row["implementation_status"]
    outstanding = not (status.startswith("implemented") or status == "classified")
    card = row.get("continuation_card", "")
    check(not outstanding or bool(card), f"{row['id']}: outstanding row without a continuation card")
    if card:
        check((ROOT / "planning" / "gui" / "sessions" / f"{card}.md").exists(),
              f"{row['id']}: missing continuation {card}.md")

# Authoring cards 21a-21ac (V14) and operational cards 21ad-21ba (phase-21
# coordinator); every outstanding operational row names one of the latter.
phase21 = [f"21{suffix}" for suffix in "abcdefghijklmnopqrstuvwxyz"] +     [f"21a{suffix}" for suffix in "abcdefghijklmnopqrstuvwxyz"] + ["21ba"]
phase21 += ["21ah1", "21ah2", "21aj1", "21aj2", "21ak1", "21al1", "21al2", "21am1", "21am2", "21ap1"]  # Bounded operational families.
for row in actions:
    status = row["implementation_status"]
    card = row.get("continuation_card", "")
    outstanding = status not in ("implemented", "excluded_reviewed", "authoring_row")
    check(not outstanding or bool(card), f"{row['id']}: outstanding operation without a continuation card")
    if card:
        check(card in phase21, f"{row['id']}: card {card} is not a phase-21 card")
cards = ["V06a", "V06b", "V07a", "V08-01", "V08-02", "V08-02a", "V08-03", "V08-04",
         "V08a", "V08b", "V08c", "V10a", "V11a", "V12a", "V12b", "V13a"] + phase21
for name in cards:
    text = (ROOT / "planning" / "gui" / "sessions" / f"{name}.md").read_text(encoding="utf-8")
    check("Scope bound:" in text, f"{name}: no scope bound")
    check("Gate:" in text, f"{name}: no acceptance gate")
    check("Copy/paste prompt:" in text, f"{name}: no next-session prompt")

lex = (ROOT / "src" / "datafile.lex").read_text(encoding="latin-1")
grammar = (ROOT / "src" / "command.yac").read_text(encoding="latin-1")
table_counts = {}
for table in ("datafile_keywords", "mathfunc_keywords", "mathfunc2_keywords",
              "command_keywords", "togglenames", "colornames", "internal_variables"):
    match = re.search(rf"{table}\[\]\s*=\s*\{{(.*?)\n\s*\}};", lex, re.S)
    check(match is not None, f"lexer table {table} not found")
    if match:
        table_counts[table] = len(re.findall(r'^\s*\{"', match.group(1), re.M))
        check(table_counts[table] > 0, f"lexer table {table} is empty")

rule_names = set(re.findall(r"^([a-zA-Z_][a-zA-Z0-9_]*)\s*:", grammar, re.M))
for name in ("command", "vcommand", "commandblock", "rexpr", "stringexpr",
             "element_gen", "aggregate", "arraydecl", "arraylvalue",
             "set_attrib", "setattrib", "unsetattrib"):
    check(name in rule_names, f"required grammar family {name} not found")

contract = (AUTHORING / "README.md").read_text(encoding="utf-8")
for phrase in ("engine remains the sole execution", "AuthorId", "SourceLink",
               "preserving emission", "TEXT_INVALID", "Author-document undo"):
    check(phrase.lower() in contract.lower(), f"contract missing {phrase!r}")
check("protocol v1" in contract and "action registry" in contract,
      "contract does not reuse protocol v1 and the action registry")

print(f"V01 authoring contract gate: {CHECKS - len(ERRORS)}/{CHECKS} checks passed")
print(f"coverage rows: {len(coverage)}; grammar families: {len(families)}; action rows: {len(actions)}")
print("lexer table entries: " + ", ".join(f"{key}={value}" for key, value in table_counts.items()))
print(f"grammar nonterminals: {len(rule_names)}; continuation cards: {len(cards)}")
if ERRORS:
    for error in ERRORS:
        print(f"FAIL: {error}")
    sys.exit(1)
print("PASS: every authoring row has a visual representation and concrete fixture mapping")
print("PASS: required IR/identity/source-map/lossless/synchronization/undo/authority contracts are present")
print("PASS: lexer/datafile/program families map to coverage and bounded continuation cards")

