"""Task 54 (G-CC12, G-CC13): replay channel cases in three CLIs.

Every case runs `-p1 -x -f run.cmd model.fe` with stdin from a closed file
that holds q, q, in the native Windows CLI, the WSL branch CLI and the WSL stock 2.30c CLI
(planning/fluid/validation/cc-task-53/builds.txt). Each case directory holds
the frozen model.fe and run.cmd with output paths rewritten to bare file
names, so the three runs write into their own folders. Commands go through
-f, as replay_cli does (gui/mcp/tools_replay.cpp): the interactive stdin
reader splits long lines, and the generated convergence loop then fails with
ERROR 2381 in every build (stock and branch alike).

    py -3 -I research/tools/engine_equivalence.py OUT [--jobs N] [--only a,b] [--collect]

Writes OUT/equivalence.csv (case, quantity, gui, native, wsl_branch,
wsl_stock and the relative differences native-gui (G-CC12), stock-branch
(source effect) and branch-native (platform effect)) and
OUT/equivalence.json (binary hashes, case sources and per-run status).
"""
import csv
import hashlib
import json
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
B = ROOT/'build-mcp-gui'
NATIVE = ROOT/'build-native/bin/evolver.exe'
WSL = {'wsl_branch': '/root/cc53/branch-src/bin/evolver', 'wsl_stock': '/root/cc53/stock-src/bin/evolver'}
BUILDS = ['native', 'wsl_branch', 'wsl_stock']
PRINT = ('printf "EQ energy %.17g\\n",total_energy\n'
         'printf "EQ area %.17g\\n",total_area\n'
         'foreach body bb do printf "EQ body %d %.17g %.17g\\n",bb.id,bb.volume,bb.pressure\n')


def wslpath(p):
    p = str(Path(p).resolve()).replace('\\', '/')
    return '/mnt/'+p[0].lower()+p[2:]


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def body_lines(text):
    """Command text without its trailing q lines, output paths made bare."""
    lines = text.rstrip('\n').split('\n')
    while lines and lines[-1].strip() in ('q', ''):
        lines.pop()
    out = '\n'.join(lines)+'\n'
    return re.sub(r'"[A-Za-z]:/[^"]*/([^/"]+)"', r'"\1"', out)


def gui_from_state(state):
    v = {'energy': state['total_energy'], 'area': state['total_area']}
    for b in state.get('bodies', []):
        v['body%s volume' % b['ordinal']] = b['volume']
        v['body%s pressure' % b['ordinal']] = b['pressure']
    return v


def stability_values(text):
    v = {}
    counts = re.findall(r'Eigencounts:\s+(\d+) <,\s+(\d+) ==,\s+(\d+) >', text)
    if counts:
        c = counts[-1]
        v['inertia <'], v['inertia =='], v['inertia >'] = c
    for i, x in re.findall(r'(?:^|: )fluid_ritz (\d+) (-?[0-9.]\S*)', text, re.M):
        v['fluid_ritz %s' % i] = x
    return v


def stability_file(cmd):
    """The stability file a run.cmd writes (warm-start runs write stability-warm.txt)."""
    m = re.findall(r'>>> "(?:[^"]*/)?(stability[^"/]*\.txt)"', cmd)
    return m[-1] if m else 'stability.txt'


def limit_cases():
    """G-CC4: per angle the seed, mid-branch, last accepted and first failed."""
    cases = []
    for theta in (20, 40, 60, 80):
        g = B/'task52-cc-groups'/('limit-%d' % theta)
        e = json.loads((g/('limit-t%d.existence.json' % theta)).read_text())
        branch = e['branches'][0]
        accepted = [p['v'] for p in branch['points']]
        bound = branch['boundaries'][0]
        picks = {'seed': accepted[0], 'mid': accepted[len(accepted)//2], 'last': bound['v_ok'],
                 'failed': bound['v_fail']}
        runs = [r for r in sorted((g/'runs').iterdir()) if (r/'run.cmd').exists() and (r/'results.json').exists()]
        for label, v in picks.items():
            hit = [r for r in runs if re.search(r'(volume_Water|target) := %s;' % re.escape(v), (r/'run.cmd').read_text())]
            if not hit:
                print('no run for limit-%d %s v=%s' % (theta, label, v), flush=True)
                continue
            r = hit[-1]
            res = json.loads((r/'results.json').read_text())
            gui = gui_from_state(res['engine_state'])
            name = stability_file((r/'run.cmd').read_text())
            if (r/name).exists():
                gui.update(stability_values((r/name).read_text()))
            cases.append(dict(case='G-CC4 limit-t%d %s v=%s' % (theta, label, v), model=r/'model.fe',
                              cmd=(r/'run.cmd').read_text(), gui=gui, source=str(r.relative_to(ROOT)),
                              timeout=max(4*float(json.loads((r/'status.json').read_text())['elapsed_s']), 3600)))
    return cases


GATES = [
    ('G-CC1', 'task52-regressions-fix1/channel-physics-attempt-1', 'circle-t30-h0.10000000000000001-gap0'),
    ('G-CC2', 'task52-cc-groups/circle-40-add2', 'circle-solve-t40-add2'),
    ('G-CC3', 'task52-cc-groups/drop-flat-30', 'flat-drop-t30'),
    ('G-CC5', 'task52-cc-groups/sleeve-oracle', 'sleeve-t10-v3'),
    ('G-CC6', 'task52-cc-groups/bridge-oracle', 'bridge-t60-v0.05'),
    ('G-CC7', 'task52-cc-groups/shape-plug', 'starting-plug'),
    ('G-CC8', 'task52-cc-groups/stability-plug', 'stability-plug-t30'),
    ('G-CC9', 'task52-cc-groups/gap-plug', 'gap-plug-h0.2-g1'),
    ('G-CC10', 'task52-cc-groups/split', 'split-single-v0.4'),
    ('G-CC11', 'task52-cc-groups/migrate', 'migrate-side'),
]


def gate_cases():
    cases = []
    for gate, group, name in GATES:
        g = B/group
        state = json.loads((g/(name+'.state.json')).read_text())
        cases.append(dict(case='%s %s' % (gate, name), model=g/(name+'.generated.fe'),
                          cmd=(g/(name+'.replay.cmd')).read_text(), gui=gui_from_state(state),
                          source=str((g/name).relative_to(ROOT)), timeout=6*3600))
    return cases


def sample_cases():
    # tankex.fe states no schedule in its header, so it takes g 10; r; g 10 too.
    return [dict(case='sample %s' % n, model=ROOT/'fe'/(n+'.fe'), cmd='g 10\nr\ng 10\n', gui={},
                 source='fe/%s.fe' % n, timeout=600) for n in ('cube', 'mound', 'column', 'tankex')]


def safe(name):
    return re.sub(r'[^A-Za-z0-9.=-]+', '_', name)


def run(job):
    case, build, out = job
    d = out/safe(case['case'])/build
    if COLLECT:
        # --collect: read the outputs of an earlier run again, run nothing.
        old = json.loads((d/'result.json').read_text())
        return parse(case, build, d, old['status'], old['seconds'])
    d.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(case['model'], d/'model.fe')
    (d/'run.cmd').write_text(body_lines(case['cmd'])+PRINT, newline='\n')
    (d/'quit.cmd').write_text('q\nq\n', newline='\n')
    start = time.time()
    try:
        with (d/'quit.cmd').open('rb') as stdin, (d/'stdout.txt').open('wb') as so, (d/'stderr.txt').open('wb') as se:
            if build == 'native':
                env = {'EVOLVERPATH': str(ROOT/'fe')+';'+str(ROOT/'doc'), 'PATH': str(NATIVE.parent),
                       'SYSTEMROOT': 'C:\\Windows'}
                code = subprocess.run([str(NATIVE), '-p1', '-x', '-f', 'run.cmd', 'model.fe'], cwd=d, stdin=stdin, stdout=so,
                                      stderr=se, env=env, timeout=case['timeout']).returncode
            else:
                cmd = 'cd %s && EVOLVERPATH=%s:%s %s -p1 -x -f run.cmd model.fe' % (wslpath(d), wslpath(ROOT/'fe'),
                                                                         wslpath(ROOT/'doc'), WSL[build])
                code = subprocess.run(['wsl.exe', '-d', 'Ubuntu', '--', 'bash', '-c', cmd], stdin=stdin, stdout=so,
                                      stderr=se, timeout=case['timeout']).returncode
        status = 'exit %d' % code
    except subprocess.TimeoutExpired:
        status = 'timeout'
    return parse(case, build, d, status, round(time.time()-start, 1))


def parse(case, build, d, status, seconds):
    text = (d/'stdout.txt').read_text(errors='replace')
    v = {}
    m = re.findall(r'(?:^|: )EQ energy (-?[0-9.][^\s]*)', text, re.M)
    if m: v['energy'] = m[-1]
    m = re.findall(r'(?:^|: )EQ area (-?[0-9.][^\s]*)', text, re.M)
    if m: v['area'] = m[-1]
    for i, vol, p in re.findall(r'(?:^|: )EQ body (\d+) (-?[0-9.]\S*) (-?[0-9.]\S*)', text, re.M):
        v['body%s volume' % i], v['body%s pressure' % i] = vol, p
    name = stability_file(case['cmd'])
    if (d/name).exists():
        v.update(stability_values((d/name).read_text(errors='replace')))
    result = dict(case=case['case'], build=build, status=status, seconds=seconds, values=v)
    (d/'result.json').write_text(json.dumps(result, indent=1)+'\n')
    print(json.dumps({k: result[k] for k in ('case', 'build', 'status', 'seconds')}), flush=True)
    return result


def rel(a, b):
    try:
        a, b = float(a), float(b)
    except (TypeError, ValueError):
        return ''
    if a == b:
        return '0'
    return '%.3e' % (abs(a-b)/max(abs(a), abs(b)))


COLLECT = '--collect' in sys.argv


def main():
    out = Path(sys.argv[1]).resolve()
    jobs_n = int(sys.argv[sys.argv.index('--jobs')+1]) if '--jobs' in sys.argv else 12
    cases = limit_cases()+gate_cases()+sample_cases()
    if '--only' in sys.argv:
        keep = sys.argv[sys.argv.index('--only')+1].split(',')
        cases = [c for c in cases if any(k in c['case'] for k in keep)]
    out.mkdir(parents=True, exist_ok=True)
    jobs = [(c, b, out) for c in sorted(cases, key=lambda c: -c['timeout']) for b in BUILDS]
    with ThreadPoolExecutor(jobs_n) as pool:
        results = list(pool.map(run, jobs))
    by = {(r['case'], r['build']): r for r in results}
    with (out/'equivalence.csv').open('w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['case', 'quantity', 'gui', 'native', 'wsl_branch', 'wsl_stock', 'rel_native_gui',
                    'rel_stock_branch', 'rel_branch_native'])
        for c in cases:
            vals = {b: by[(c['case'], b)]['values'] for b in BUILDS}
            keys = list(dict.fromkeys(list(c['gui'])+[k for b in BUILDS for k in vals[b]]))
            for k in keys:
                g, n, wb, ws = c['gui'].get(k, ''), vals['native'].get(k, ''), vals['wsl_branch'].get(k, ''), \
                    vals['wsl_stock'].get(k, '')
                w.writerow([c['case'], k, g, n, wb, ws, rel(n, g) if g != '' else '', rel(ws, wb), rel(wb, n)])
    meta = dict(native=dict(path=str(NATIVE.relative_to(ROOT)), sha256=sha(NATIVE)),
                cases=[dict(case=c['case'], source=c['source'], model_sha256=sha(c['model'])) for c in cases],
                runs=[{k: r[k] for k in ('case', 'build', 'status', 'seconds')} for r in results])
    for b, p in WSL.items():
        meta[b] = dict(path=p, sha256=subprocess.run(['wsl.exe', '-d', 'Ubuntu', '--', 'sha256sum', p],
                                                     capture_output=True, text=True).stdout.split(' ')[0])
    (out/'equivalence.json').write_text(json.dumps(meta, indent=1)+'\n')


if __name__ == '__main__':
    main()
