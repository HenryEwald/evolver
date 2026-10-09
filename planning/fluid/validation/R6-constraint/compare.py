#!/usr/bin/env python3
# Compares the Wall and Constraint drop transcripts (settings.md): 1e-6 relative at
# each checkpoint, 1e-12 for the fresh replays. Exits nonzero on any failure.
import re, sys, pathlib
here = pathlib.Path(__file__).resolve().parent
def energies(name):
    text = (here / name).read_text()
    return {m.group(1): float(m.group(2)) for m in re.finditer(r"^(ENERGY_\w+) (\S+)$", text, re.M)}
def rel(a, b):
    return abs(a - b) / max(abs(a), abs(b), 1e-300)
ok = True
wall, cons = energies("wall-drop.transcript.txt"), energies("constraint-drop.transcript.txt")
for key in ("ENERGY_SOLVE", "ENERGY_G500", "ENERGY_G1000"):
    r = rel(wall[key], cons[key])
    good = r <= 1e-6
    ok &= good
    print(f"{'PASS' if good else 'FAIL'} wall vs constraint {key}: {wall[key]:.17g} {cons[key]:.17g} relative {r:.3e} (limit 1e-6)")
for n in ("wall-drop", "constraint-drop"):
    first = energies(n + ".transcript.txt")
    again = energies(n + ".replay.transcript.txt")
    for key in first:
        r = rel(first[key], again.get(key, float("nan")))
        good = r <= 1e-12
        ok &= good
        print(f"{'PASS' if good else 'FAIL'} replay {n} {key}: relative {r:.3e} (limit 1e-12)")
sys.exit(0 if ok else 1)
