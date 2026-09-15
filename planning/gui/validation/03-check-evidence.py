"""Check retained phase-03 artifacts; this does not run graphics or the engine."""
from pathlib import Path
import csv
import re

root = Path(__file__).resolve().parents[3]
files = [p for p in (root / "gui").iterdir()
         if p.suffix in {".cpp", ".h", ".md", ".csv", ".txt"}]
files += [root / "planning/gui" / p for p in
          ["STATUS.md", "DECISIONS.md", "validation.md", "sessions/03.md"]]
for path in files:
    text = path.read_text(encoding="utf-8-sig")
    assert all(line == line.rstrip() for line in text.splitlines()), path
    if path.suffix == ".md":
        for target in re.findall(r"\]\(([^)]+)\)", text):
            if not target.startswith(("http:", "https:")):
                assert (path.parent / target.split("#")[0]).exists(), (path, target)
for case in ["03-native", "03-scaled", "03-100percent"]:
    directory = root / "planning/gui/validation" / case
    checks = (directory / "checks.txt").read_text(encoding="utf-8")
    assert "RESULT PASS" in checks and "FAIL " not in checks, case
    assert "PASS whole window fits desktop work area" in checks, case
    for name in ["window.png", "layout.png", "floating.png", "gpu.png"]:
        assert (directory / name).stat().st_size > 1000, (case, name)
with (root / "gui/shell-coverage.csv").open(encoding="utf-8", newline="") as stream:
    for row in csv.DictReader(stream):
        assert (root / row["evidence"]).exists(), row
for platform in ["native", "wsl"]:
    directory = root / "planning/gui/validation"
    text = (directory / f"03-{platform}-cube.stdout.txt").read_text(encoding="utf-8")
    energies = re.findall(r"^BASELINE fixture=cube stage=\w+ energy=([0-9.e+-]+)",
                          text, re.MULTILINE)
    assert energies == ["6", "5.1124931277273973", "4.9046537626615123"], energies
    assert "1.00000000429515" in text and "3.27089373812904" in text
    assert "Vertices: 50  Edges: 144  Facets: 96  Bodies: 1  Facetedges: 288" in text
    assert text.count("Checks completed.") >= 3
    assert (directory / f"03-{platform}-cube.stderr.txt").stat().st_size == 0
for cache in ["build-native/CMakeCache.txt", "build-wsl/CMakeCache.txt"]:
    text = (root / cache).read_text(encoding="utf-8")
    assert "EVOLVER_BUILD_GUI:BOOL=OFF" in text and "Qt6_DIR:" not in text, cache
print("PASS: whitespace, links, coverage paths, graphics evidence, cube values, CLI caches")
