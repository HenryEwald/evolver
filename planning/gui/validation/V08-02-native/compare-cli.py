"""V08-02 CLI comparison: native and WSL CLI transcripts against the GUI engines.

Run from the repository root after the gate and the CLI runs:
    py -3 planning/gui/validation/V08-02-native/compare-cli.py
Writes cli-compare.txt beside this script.  Values are the engine's own %.17g
strings; equality is exact string equality, and cross-platform differences are
reported as relative differences.
"""
import pathlib
import re

here = pathlib.Path(__file__).parent
line = re.compile(r"V08M (\S+) (\S+) (\S+)")


def values(path):
    text = path.read_text(errors="replace")
    return {m.group(1) + " " + m.group(2): m.group(3) for m in line.finditer(text)}


gui = {"quadratic_cube": {}, "string": {}}
for row in (here / "models.txt").read_text().splitlines()[1:]:
    key, generated, handwritten, _ = row.split("\t")
    model, stage, name = key.split(" ")
    gui[model][stage + " " + name] = generated

out = []
ok = True
for model, name in (("cube", "quadratic_cube"), ("string", "string")):
    native_g = values(here / f"cli-native-{model}-generated.txt")
    native_h = values(here / f"cli-native-{model}-handwritten.txt")
    wsl_g = values(here / f"cli-wsl-{model}-generated.txt")
    wsl_h = values(here / f"cli-wsl-{model}-handwritten.txt")
    keys = sorted(gui[name])
    same_native = sum(native_g.get(k) == native_h.get(k) for k in keys)
    same_gui = sum(native_g.get(k) == gui[name][k] for k in keys)
    same_wsl = sum(wsl_g.get(k) == wsl_h.get(k) for k in keys)
    wsl_native = sum(wsl_g.get(k) == native_g.get(k) for k in keys)
    worst = 0.0
    for k in keys:
        a, b = float(native_g.get(k, "nan")), float(wsl_g.get(k, "nan"))
        if a != b:
            worst = max(worst, abs(a - b) / max(abs(a), 1e-300))
    out.append(f"{model}: values {len(keys)}; native generated = handwritten {same_native}/{len(keys)}; "
               f"native CLI = GUI engine {same_gui}/{len(keys)}; WSL generated = handwritten "
               f"{same_wsl}/{len(keys)}; WSL = native {wsl_native}/{len(keys)}, worst relative {worst:.2g}")
    ok &= same_native == same_gui == same_wsl == len(keys) and worst < 1e-12
out.append("RESULT " + ("PASS" if ok else "FAIL"))
(here / "cli-compare.txt").write_text("\n".join(out) + "\n")
print("\n".join(out))
