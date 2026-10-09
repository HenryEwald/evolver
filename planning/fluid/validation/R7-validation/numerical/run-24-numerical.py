import sys
from pathlib import Path
root = Path(r'C:\Users\Henry\Documents\evolver')
script = root / 'planning/gui/validation/24-numerical.py'
src = script.read_text(encoding='utf-8')
src = src.replace("'bin/evolver-engine.exe'", "'build-native/bin/evolver-engine.exe'")
src = src.replace("'bin/evolver.exe'", "'build-native/bin/evolver.exe'")
src = src.replace("'planning/gui/validation/24-native/numerical'", "'planning/fluid/validation/R7-validation/numerical'")
assert src.count('build-native/bin/') == 2 and 'R7-validation/numerical' in src
g = {'__file__': str(script), '__name__': '__main__'}
exec(compile(src, str(script), 'exec'), g)
