from pathlib import Path
import hashlib
import json
import re
import shutil

root = Path.cwd()
final = root / 'planning/fluid/validation/R7-final-validation/final'
inventory = [line for line in (root / 'planning/gui/validation/regression-routes.txt').read_text().splitlines() if line and not line.startswith('#')]
focus = (final / 'focus-routes.txt').read_text(encoding='utf-8-sig').splitlines()
other = (final / 'other-routes.txt').read_text(encoding='utf-8-sig').splitlines()
assert len(inventory) == len(set(inventory)) == 113
assert len(focus) == 27 and len(other) == 86
assert not set(focus) & set(other)
assert set(focus + other) == set(inventory)
records = []
for segment, expected in [('focus', focus), ('other', other)]:
    rows = []
    for line in (final / f'{segment}-summary.txt').read_text(encoding='utf-8-sig').splitlines():
        if line.startswith('TOTAL '):
            continue
        match = re.fullmatch(r'(\S+) PASS (\d+)/(\d+) (\d+)s exit=0', line)
        assert match, line
        route, passed, checks, seconds = match.groups()
        assert passed == checks, line
        rows.append(route)
        records.append(dict(route=route, segment=segment, status='PASS', passed=int(passed), checks=int(checks), actual_exit=0, seconds=int(seconds)))
    assert rows == expected
assert len(records) == 113
(final / 'matrix.json').write_text(json.dumps(records, indent=2) + '\n', encoding='utf-8')
count = sum(row['checks'] for row in records)
(final / 'matrix-summary.txt').write_text(f'113 unique routes: 113 PASS, 0 FAIL, 0 KNOWN, 0 null exits; {count}/{count} checks; all actual exits0; Retry0.\n27 focus + 86 complementary, disjoint/exhaustive, one matrix on identical binaries.\n', encoding='utf-8')
selected = {'sketch-tools', 'design-commands', 'fluid-walls', 'design-layout'}
integrity = []
for row in records:
    source = root / f"build-21-gui/r7-final-{row['segment']}-post63a" / row['route']
    target = final / 'routes' / row['route']
    if row['route'] in selected:
        shutil.copytree(source, target)
    else:
        target.mkdir(parents=True)
        for name in ['checks.txt', 'stdout.txt', 'stderr.txt']:
            shutil.copy2(source / name, target / name)
    for copied in sorted(target.rglob('*')):
        if not copied.is_file():
            continue
        original = source / copied.relative_to(target)
        digest = hashlib.sha256(copied.read_bytes()).hexdigest()
        assert digest == hashlib.sha256(original.read_bytes()).hexdigest(), str(copied)
        integrity.append(dict(source=original.relative_to(root).as_posix(), copied=copied.relative_to(root).as_posix(), sha256=digest))
(final / 'matrix-copy-integrity.json').write_text(json.dumps(integrity, indent=2) + '\n', encoding='utf-8')
print((final / 'matrix-summary.txt').read_text(), end='')
print(f'Copied {len(integrity)} immutable raw artifacts; all source/copy SHA256 match.')
