from pathlib import Path
root = Path(r'C:\Users\Henry\Documents\evolver')
script = root / 'planning/gui/validation/24-numerical.py'
src = script.read_text(encoding='utf-8')
replacements = [
    ("'bin/evolver-engine.exe'", "'build-native/bin/evolver-engine.exe'"),
    ("'bin/evolver.exe'", "'build-native/bin/evolver.exe'"),
    ("'planning/gui/validation/24-native/numerical'", "'planning/fluid/validation/R7-final-validation/final-post63b/numerical'"),
]
for original, replacement in replacements:
    assert src.count(original) == 1, original
    src = src.replace(original, replacement)
assert src.count('build-native/bin/') == 2
assert src.count('R7-final-validation/final-post63b/numerical') == 1
g = {'__file__': str(script), '__name__': '__main__'}
exec(compile(src, str(script), 'exec'), g)
