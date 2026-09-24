"""V13: compare each CLI replay of the saved session with the GUI session.

Each file holds the session's report, iteration and refine lines.  Lines are
compared in order with their numbers masked; for numbers, the largest relative
difference of the model values (area and energy on iteration lines, every
number on V13 report lines) is reported.  The scale column is a step length
and is not a model value.  Run from the repository root:
    py -3 planning/gui/validation/V13-native/compare.py
"""
import re
from pathlib import Path

V = Path("planning/gui/validation/V13-native")
NUMBER = re.compile(r"-?\d+\.\d+(?:e[-+]?\d+)?")


def values(line):
    found = [float(x) for x in NUMBER.findall(line)]
    return found[:-1] if "scale:" in line else found


gui = (V / "gui-session-lines.txt").read_text().splitlines()
rows = []
for name in ["cli-native-p1-lines.txt", "cli-native-lines.txt", "cli-wsl-p1-lines.txt", "cli-wsl-lines.txt"]:
    path = V / name
    if not path.exists():
        rows.append(f"{name}: not present")
        continue
    cli = path.read_text().replace("\r", "").splitlines()
    same_shape = len(cli) == len(gui) and all(
        NUMBER.sub("#", a) == NUMBER.sub("#", b) for a, b in zip(gui, cli))
    identical = cli == gui
    worst = 0.0
    first = None
    for i, (a, b) in enumerate(zip(gui, cli)):
        for x, y in zip(values(a), values(b)):
            if x != 0:
                d = abs(x - y) / abs(x)
                if d > 0 and first is None:
                    first = i + 1
                worst = max(worst, d)
    rows.append(f"{name}: {len(cli)} lines, identical {identical}, same lines apart from numbers {same_shape}, "
                f"largest relative difference {worst:.3g}"
                + (f" (first at line {first})" if first else ""))
text = "\n".join(rows) + "\n"
(V / "cli-compare.txt").write_text(text)
print(text, end="")
