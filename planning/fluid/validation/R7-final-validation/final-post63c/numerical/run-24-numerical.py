from pathlib import Path

root = Path(__file__).resolve().parents[6]
script = root / 'planning/gui/validation/24-numerical.py'
source = script.read_text(encoding='utf-8')
replacements = (
    ("'bin/evolver-engine.exe'", "'build-native/bin/evolver-engine.exe'"),
    ("'bin/evolver.exe'", "'build-native/bin/evolver.exe'"),
    ("'planning/gui/validation/24-native/numerical'", "'planning/fluid/validation/R7-final-validation/final-post63c/numerical'"),
)
for original, replacement in replacements:
    assert source.count(original) == 1, original
    source = source.replace(original, replacement)
assert source.count('build-native/bin/') == 2
globals_for_original = {'__file__': str(script), '__name__': '__main__'}
exec(compile(source, str(script), 'exec'), globals_for_original)
