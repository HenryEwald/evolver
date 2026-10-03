#!/usr/bin/env python3
"""Close the built-in source-only inventory against a fresh acceptance run."""

import csv
import re
import sys
from pathlib import Path


root = Path(__file__).resolve().parents[3]
evidence = root / "planning/gui/validation/21ac4-native"
acceptance = root / "planning/gui/validation/21ac4-acceptance"
roundtrip = root / "build-21-gui/regressions/roundtrip/opaque-audit.txt"
errors = []


def rows(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def check(condition, message):
    if not condition:
        errors.append(message)


coverage = {row["id"]: row for row in rows(root / "gui/authoring/coverage.csv")}
fixtures = {row["fixture_id"] for row in rows(root / "gui/authoring/fixtures.csv")}
families = rows(root / "gui/authoring/grammar-families.csv")
models = rows(acceptance / "corpus-models.csv")
programs = rows(acceptance / "corpus-programs.csv")
catalog = rows(acceptance / "catalog-expressions.csv")
tally = rows(acceptance / "source-only-tally.csv")
model_regions = rows(acceptance / "corpus-model-regions.csv")
program_regions = rows(acceptance / "corpus-program-regions.csv")

check(len(models) == 25 and all(row["text_valid"] == "1" and
      row["opaque_regions"] == "0" for row in models),
      "all 25 sample datafiles must import without source-only regions")
valid = [row for row in programs if row["valid"] == "1"]
refused = [row for row in programs if row["valid"] != "1"]
check(len(programs) == 73 and len(valid) == 71 and all(
      row["opaque_blocks"] == "0" and row["opaque_expression_nodes"] == "0" and
      row["lossless"] == "1" for row in valid),
      "all 71 valid sample programs must be visual and lossless")
check({row["source"] for row in refused} == {"fe/rotate.cmd", "fe/slice2.cmd"} and
      all("2624" in row["first_diagnostic"] for row in refused),
      "only rotate.cmd and slice2.cmd may be refused, both with engine error 2624")
cli = (root / "planning/gui/validation/V14-native/refused-programs-cli.txt").read_text(
    encoding="utf-8")
check(all(f"{name} read in the CLI" in cli and
          "ERROR 2624: Missing function body" in cli.split(f"{name} read in the CLI", 1)[1].splitlines()[0]
          for name in ("fe/rotate.cmd", "fe/slice2.cmd")),
      "the two refused programs must have matching real CLI diagnostics")
check(not tally and not model_regions and not program_regions,
      "acceptance must report no source-only built-in syntax")
check(len(catalog) == 155 and all(row["result"] == "typed" for row in catalog),
      "all 155 lexer catalog probes must be typed")
check(roundtrip.exists() and not any(line.strip() and not line.startswith("#")
      for line in roundtrip.read_text(encoding="utf-8").splitlines()) if roundtrip.exists() else False,
      "V12 opaque audit must contain no built-in opaque block")

report = []
for family in families:
    ids = family["coverage_ids"].split(";")
    links = []
    for row_id in ids:
        row = coverage.get(row_id)
        check(row is not None, f"{family['family_id']}: missing coverage row {row_id}")
        if row is None:
            continue
        check(row["implementation_status"].startswith("implemented") or
              row["implementation_status"] == "classified",
              f"{family['family_id']}: {row_id} is not closed")
        for ref in row["manual_reference"].split(";"):
            if not ref.startswith("doc/"):
                continue
            path, _, anchor = ref.partition("#")
            document = root / path
            check(document.exists(), f"{row_id}: missing manual {path}")
            if document.exists() and anchor:
                pattern = r"(?i)(?:id|name)\s*=\s*['\"]?" + re.escape(anchor) + r"(?:['\"\s>])"
                check(re.search(pattern, document.read_text(encoding="utf-8", errors="replace")) is not None,
                      f"{row_id}: missing manual anchor {ref}")
            links.append(ref)
    check(family["fixture_id"] in fixtures, f"{family['family_id']}: missing fixture")
    check(bool(links), f"{family['family_id']}: no local manual section")
    for ref in family["source_reference"].split(";"):
        check((root / ref.split(":", 1)[0]).exists(),
              f"{family['family_id']}: missing source reference {ref}")
    report.append([family["family_id"], family["construct_scope"], ";".join(ids),
                   family["visual_representation"], ";".join(sorted(set(links))),
                   family["fixture_id"]])

evidence.mkdir(parents=True, exist_ok=True)
if roundtrip.exists():
    (evidence / "v12-opaque-audit.txt").write_text(
        roundtrip.read_text(encoding="utf-8"), encoding="utf-8")
with (evidence / "grammar-family-audit.csv").open("w", encoding="utf-8", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(["family_id", "construct_scope", "coverage_rows", "visual_representation",
                     "reachable_manual_sections", "fixture_id"])
    writer.writerows(report)
summary = [f"{len(models)} datafiles: valid and no source-only regions",
           f"{len(valid)}/{len(programs)} programs: valid, visual and lossless",
           "2 programs: engine rejection 2624 (rotate.cmd, slice2.cmd)",
           f"{len(catalog)} lexer catalog probes: typed",
           f"{len(families)} grammar families: mapped to closed coverage rows and checked manual links",
           "source-only tally and V12 opaque audit: empty",
           *(f"FAIL {error}" for error in errors),
           "RESULT " + ("FAIL" if errors else "PASS")]
(evidence / "audit.txt").write_text("\n".join(summary) + "\n", encoding="utf-8")
print("\n".join(summary))
sys.exit(bool(errors))
