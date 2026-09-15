"""Audit retained phase-04 evidence; does not execute engine/graphics tests."""
import ast
import csv
import hashlib
import json
from pathlib import Path
import re

root = Path(__file__).resolve().parents[3]
protocol = root / 'gui/protocol'
evidence = root / 'planning/gui/validation'
files = [p for p in protocol.iterdir() if p.suffix in {'.c', '.h', '.py', '.md', '.json', '.csv', '.txt'}]
files += [root / 'gui/README.md']
files += [root / 'planning/gui' / name for name in
          ['protocol.md', 'STATUS.md', 'DECISIONS.md', 'validation.md', 'sessions/04.md']]
files += [Path(__file__).resolve(), protocol / 'vendor/README.md']
for path in files:
    text = path.read_text(encoding='utf-8-sig')
    assert all(line == line.rstrip() for line in text.splitlines()), path
    if path.suffix == '.md':
        for target in re.findall(r'\]\(([^)]+)\)', text):
            if not target.startswith(('http:', 'https:')):
                assert (path.parent / target.split('#')[0]).exists(), (path, target)
hashes = {
    'cJSON.c': '298581a04a36c0165da4b0aade235c23088cb2faa58651d720ea2f3706ed0b0d',
    'cJSON.h': '25b0145150d500498e4d209cec69c18c42cf818bffcc54690be3b895a2a16dee',
    'LICENSE': 'a36dda207c36db5818729c54e7ad4e8b0c6fba847491ba64f372c1a2037b6d5c',
}
for name, digest in hashes.items():
    assert hashlib.sha256((protocol / 'vendor' / name).read_bytes()).hexdigest() == digest, name
    assert digest in (protocol / 'vendor/README.md').read_text(), name
schema = json.loads((protocol / 'schema.json').read_text())
rows = re.findall(r'\{"([a-z_]+)", "([^"]*)", "([^"]*)"\}',
                  (protocol / 'protocol.c').read_text())
assert len(rows) == len(schema['oneOf']) == 20
types = dict(d='string', s='string', t='string', a='array', o='object', n='number', b='boolean')
for (family, envelope, payload), branch in zip(rows, schema['oneOf']):
    properties = branch['properties']
    assert properties['message_type']['const'] == family
    for spec, node in [(envelope, branch), (payload, properties['payload'])]:
        fields = dict(item.split(':') for item in spec.split())
        assert set(fields) <= set(node['required']), family
        for field, kind in fields.items():
            assert node['properties'][field]['type'] == types[kind], (family, field)
tests = set()
for cls in ast.parse((protocol / 'test_protocol.py').read_text()).body:
    if isinstance(cls, ast.ClassDef):
        tests.update(f'{cls.name}.{method.name}' for method in cls.body
                     if isinstance(method, ast.FunctionDef) and method.name.startswith('test_'))
assert len(tests) == 22
with (protocol / 'coverage.csv').open(newline='') as stream:
    coverage = list(csv.DictReader(stream))
assert {row['test'] for row in coverage} == tests | {'protocol-c-codec'}
for row in coverage:
    for name in row['evidence'].split(';'):
        path = root / name
        text = path.read_text(encoding='utf-8')
        if row['test'] == 'protocol-c-codec':
            assert '100% tests passed, 0 tests failed out of 2' in text, path
            assert 'protocol-c-codec' in text, path
        else:
            method = row['test'].split('.')[1]
            assert method in text and 'Ran 22 tests' in text and text.rstrip().endswith('OK'), path
for platform in ['native', 'wsl']:
    path = evidence / f'04-{platform}-cube.stdout.txt'
    text = path.read_text(encoding='utf-8')
    energies = re.findall(r'^BASELINE fixture=cube stage=\w+ energy=([0-9.e+-]+)', text, re.MULTILINE)
    assert energies == ['6', '5.1124931277273973', '4.9046537626615123'], energies
    assert '1.00000000429515' in text and '3.27089373812904' in text
    assert 'Vertices: 50  Edges: 144  Facets: 96  Bodies: 1  Facetedges: 288' in text
    assert text.count('Checks completed.') >= 3
    assert (evidence / f'04-{platform}-cube.stderr.txt').stat().st_size == 0
checks = (evidence / '04-native-shell/checks.txt').read_text()
assert 'RESULT PASS' in checks and 'FAIL ' not in checks
assert 'Intel(R) Graphics' in checks and 'PASS real OpenGL context' in checks
for name in ['window.png', 'layout.png', 'floating.png', 'gpu.png']:
    assert (evidence / '04-native-shell' / name).stat().st_size > 1000
print('PASS phase-04 whitespace/links, vendor hashes, schema/C fields, 23 coverage rows, native/WSL protocol and cube evidence, real GUI artifacts')
