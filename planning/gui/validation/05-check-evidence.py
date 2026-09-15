"""Audit retained real-engine/Qt evidence; does not run the engine or graphics."""
import csv
import hashlib
import json
from pathlib import Path
import re
root=Path(__file__).resolve().parents[3]
v=root/'planning/gui/validation'
for platform in ('native','wsl'):
    text=(v/f'05-{platform}-cube.stdout.txt').read_text()
    energies=re.findall(r'^BASELINE fixture=cube stage=\w+ energy=([0-9.e+-]+)',text,re.M)
    assert energies==['6','5.1124931277273973','4.9046537626615123'],energies
    assert '1.00000000429515' in text and '3.27089373812904' in text
    assert 'Vertices: 50  Edges: 144  Facets: 96  Bodies: 1  Facetedges: 288' in text
    assert text.count('Checks completed.')>=3
    assert (v/f'05-{platform}-cube.stderr.txt').stat().st_size==0
    assert 'smoke check passed' in (v/f'05-smoke-{platform}.txt').read_text()
    harness=(v/f'05-real-{platform}.txt').read_text()
    assert harness.count('PASS')==4 and 'Traceback' not in harness
for case in ('05-native-console','05-native-startup','05-native-unicode'):
    d=v/case;checks=(d/'checks.txt').read_text()
    assert 'RESULT PASS' in checks and 'FAIL ' not in checks
    assert 'PASS window close waits for engine exit' in checks
    assert 'Intel(R) Graphics' in checks
    assert 'PASS real GUI load via interpreter loadjumpbuf' in checks
    assert (d/'window.png').stat().st_size>1000 and (d/'stderr.txt').stat().st_size==0
    stdout=(d/'stdout.txt').read_text()
    assert 'BRIDGE load 6' in stdout and 'BRIDGE g10 5.1124931277273973' in stdout
    assert 'BRIDGE energy 4.9046537626615123 counts 50 144 96 1' in stdout
    events=[json.loads(l) for l in (d/'events.jsonl').read_text().splitlines()]
    assert events[-1]['message_type']=='shutdown_ack'
    assert [int(e['sequence']) for e in events]==list(range(1,len(events)+1))
    assert len({e['session_id'] for e in events})==1
    starts=[e for e in events if e['message_type']=='command_started']
    ends=[e for e in events if e['message_type']=='command_finished']
    assert len(starts)==len(ends)
    for start,end in zip(starts,ends):
        assert start['execution_id']==end['execution_id'] and start['request_id']==end['request_id']
        assert end['payload']['outcome']=='ok'
    assert all(int(e['execution_id'])>0 for e in starts)
    replacements=[int(e['model_generation']) for e in events
                  if e['message_type']=='state_invalidated' and e['payload']['reason']=='model_replaced']
    assert replacements==list(range(1,len(replacements)+1))
    if case=='05-native-startup':assert ends[0]['model_generation']=='0'

commands=json.loads((v/'05-native-gui-commands.json').read_text())
assert len(commands)==3 and all(c[2]==0 for c in commands)
assert any(any(ord(c)>127 for c in cwd) for _,cwd,_ in commands)
assert 'PASS' in (v/'05-job-cleanup.txt').read_text()
assert 'PASS no GLUT/OpenGL' in (v/'05-engine-imports.txt').read_text()
assert 'after repair: exit 0' in (v/'05-native-cli-load-result.txt').read_text()
for path,digest in json.loads((v/'05-binary-hashes.json').read_text()).items():
    assert hashlib.sha256((root/path).read_bytes()).hexdigest()==digest,path
with (root/'gui/bridge-coverage.csv').open(newline='') as file:
    for row in csv.DictReader(file):
        for key in ('implementation','evidence'):
            for name in row[key].split(';'):assert (root/name).exists(),name
paths=list((root/'gui').glob('*.cpp'))+list((root/'gui').glob('*.h'))
paths+=[root/p for p in ['gui/README.md','gui/bridge-coverage.csv','gui/protocol/test_real_engine.py',
    'src/bridge.c','src/bridge.h','planning/gui/STATUS.md','planning/gui/DECISIONS.md',
    'planning/gui/protocol.md','planning/gui/validation.md','planning/gui/sessions/05.md']]
for p in paths:
    text=p.read_text(encoding='utf-8-sig')
    assert all(line==line.rstrip() for line in text.splitlines()),p
    if p.suffix=='.md':
        for target in re.findall(r'\]\(([^)]+)\)',text):
            if not target.startswith(('https:','http:')):
                assert (p.parent/target.split('#')[0]).exists(),(p,target)
print('PASS phase-05 real GUI/engine/close, baseline values, Unicode commands, jobs/imports, hashes, coverage, links and whitespace')
