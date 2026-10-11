from pathlib import Path
import hashlib
import json
import re
import shutil

root = Path(__file__).resolve().parents[2]
final = root / 'planning/fluid/validation/R7-final-validation/final-post63b'


def sha(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for data in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(data)
    return digest.hexdigest()


rows = []
for segment in ('focus', 'other'):
    for line in (final / f'{segment}-summary.txt').read_text(encoding='utf-8-sig').splitlines():
        if line.startswith('TOTAL'):
            continue
        match = re.fullmatch(r'(\S+) (PASS|FAIL|KNOWN) (\d+)/(\d+) (\d+)s exit=(-?\d+)(?: exit -?\d+)?', line)
        assert match, line
        route, status, passed, checks, seconds, code = match.groups()
        rows.append({'route': route, 'segment': segment, 'status': status,
                     'passed': int(passed), 'checks': int(checks),
                     'seconds': int(seconds), 'exit': int(code)})
inventory = (final / 'all-routes.txt').read_text().splitlines()
assert len(rows) == 113
assert len({row['route'] for row in rows}) == 113
assert {row['route'] for row in rows} == set(inventory)
failures = [row for row in rows if row['status'] != 'PASS' or row['exit'] != 0]
assert len(failures) == 1 and failures[0]['route'] == 'display-entry'
matrix = {'status': 'BLOCKED: genuine required final matrix failure',
          'source_head': (final / 'head.txt').read_text().strip(),
          'routes': rows, 'route_passes': 112, 'route_failures': 1,
          'assertion_passes': sum(row['passed'] for row in rows),
          'assertion_total': sum(row['checks'] for row in rows),
          'focus_routes': 27, 'complement_routes': 86, 'intersection': 0,
          'unique_union': 113, 'exhaustive': True, 'retry': 0,
          'focus_segment_exit': 0, 'complement_segment_exit': 1,
          'failed_route_actual_exit': -1073740940,
          'failed_route_hex_exit': '0xC0000374', 'null_exits': 0, 'known_statuses': 0}
(final / 'blocked-matrix.json').write_text(json.dumps(matrix, indent=2) + '\n')
before = json.loads((final / 'binaries-before.json').read_text())
after = json.loads((final / 'binaries-after-blocked.json').read_text())
assert before == after
audit = []
for segment in ('focus', 'other'):
    source = root / f'build-21-gui/r7-final-{segment}-post63b'
    destination = final / 'blocked-whole-run' / segment
    assert not destination.exists(), destination
    for file in sorted(source.rglob('*')):
        if not file.is_file():
            continue
        target = destination / file.relative_to(source)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(file, target)
        original = sha(file)
        copied = sha(target)
        assert original == copied, (file, target)
        audit.append({'source': file.relative_to(root).as_posix(),
                      'copy': target.relative_to(root).as_posix(),
                      'bytes': file.stat().st_size, 'source_sha256': original,
                      'copy_sha256': copied, 'equal': True})
(final / 'blocked-whole-run-copy-integrity.json').write_text(json.dumps(audit, indent=2) + '\n')
readme = f'''# FAILED final-post63b matrix attempt

This is failed evidence, not a passing checkpoint. Checkpoint approval pending;
final branch review pending. Task63 stopped BLOCKED before any product/route
fix or later gate. Source {matrix['source_head']}.

Fresh disjoint exhaustive matrix: focus27/27PASS,exit0; complement85PASS/1FAIL,
exit1; all113unique routes once,Retry0,no null exits or KNOWN statuses.
display-entry has89/89PASS assertions and writes RESULT PASS, but its actual
process exit is -1073740940 (0xC0000374), therefore the required gate FAILS.
Across the matrix {matrix['assertion_passes']}/{matrix['assertion_total']} assertions PASS; process failure
is not weakened into a PASS. No silent retry was run.

Original fresh Out directories remain unchanged under build-21-gui. The whole
run is copied unchanged into blocked-whole-run/focus and blocked-whole-run/other:
{len(audit)}files,{sum(item['bytes'] for item in audit)}bytes,all source/copy SHA256 pairs equal.
blocked-whole-run-copy-integrity.json records every source and copy. Before/after
all four binary hashes match exactly. Previous failure packets were untouched.

Final gui-unit,protocol,numerical,native smoke,coverage regeneration,package stage/
pre-check,R6 scale1.5/2 and review capture packet were NOT RUN after this failure.
The numerical wrapper was prepared/syntax-checked but never executed. No product,
status/release/checkpoint acceptance documents or existing evidence were edited.
No installer/selftest/installation/system-setting action occurred. No commit was
created because mandatory checkpoint completion gates failed. Local full report:
.sdd/redesign/task-63-report.md (excluded from commits).
'''
(final / 'README.md').write_text(readme, encoding='utf-8', newline='\n')
print(f"BLOCKED: 113 unique routes, 112 PASS/1 FAIL; {matrix['assertion_passes']}/{matrix['assertion_total']} assertions; {len(audit)} files preserved, {sum(item['bytes'] for item in audit)} bytes; binary/source-copy hashes unchanged")
