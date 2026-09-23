"""V12: compare the native and WSL CLI outputs of cli.sh.

Platform lines (the banner, the worker-thread line, the memory statistics)
are left out.  Every other line must match exactly, or differ only in
numbers; the largest relative difference of those numbers is reported.
Usage (repository root): py -3 planning/gui/validation/V12-native/cross-platform.py
"""
import glob, os, re

V = os.path.dirname(os.path.abspath(__file__))
number = re.compile(r'[-+]?\d+\.\d+(?:[eE][-+]?\d+)?|[-+]?\d+')
platform = re.compile(r'worker threads|^Element memory|^Total data memory|^Surface Evolver Version')

def lines(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return [l.rstrip('\n') for l in f if not platform.search(l)]

worst = report = 0.0
identical = numeric = other = 0
for native in sorted(glob.glob(os.path.join(V, 'cli-native-*.txt'))):
    wsl = native.replace('cli-native-', 'cli-wsl-')
    if not os.path.exists(wsl):
        continue
    a, b = lines(native), lines(wsl)
    if a == b:
        identical += 1
        continue
    ok = len(a) == len(b)
    for x, y in zip(a, b):
        if x == y:
            continue
        nx, ny = number.findall(x), number.findall(y)
        # Column alignment follows the width of the numbers.
        if number.sub('#', x).split() != number.sub('#', y).split() or len(nx) != len(ny):
            ok = False
            continue
        for p, q in zip(nx, ny):
            p, q = float(p), float(q)
            if p != q:
                r = abs(p - q) / max(abs(p), abs(q), 1e-300)
                worst = max(worst, r)
                if x.startswith('V1') or x.startswith('V0'):
                    report = max(report, r)
    if ok:
        numeric += 1
        print('numbers only:', os.path.basename(native))
    else:
        other += 1
        print('DIFFERENT TEXT:', os.path.basename(native))
print(f'identical {identical}, numbers only {numeric}, other {other}; largest relative difference {worst:.3g} '
      f'(any number, including an iteration scale), {report:.3g} on the programs\' own report lines')
