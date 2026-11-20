"""Check that `evolver-mcp --recover-run` honors the launch disk cap.

Recovery writes into the project, so `--disk-gb` must bound it exactly as it
bounds the server. Before the fix the option was ignored and recovery used
the 2 GB default, refusing every project already larger than that.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


def require(condition, message):
    if not condition:
        raise AssertionError(message)
    print('PASS', message, flush=True)


def dead_pid():
    # Windows and POSIX pids are multiples of 4 or small; this one is never live.
    return 4_000_000_001


def prepare(project, run):
    folder = project / 'runs' / run
    folder.mkdir(parents=True)
    status = dict(format_version=1, id=run, kind='evolver-mcp-run', owner=dict(host='evolver-mcp.exe', pid=dead_pid()),
                  run_kind='replay_cli', status='queued', time='2026-01-01T00:00:00.000Z')
    (folder / 'status.json').write_text(json.dumps(status, indent=4) + '\n', encoding='utf-8')
    (folder / 'transcript.txt').write_text('started\n', encoding='utf-8')
    for name in ['status.json', 'transcript.txt']:
        os.utime(folder / name, (1767225605, 1767225605))  # 2026-01-01T00:00:05Z
    return (folder / 'status.json').read_bytes()


def recover(server, env, project, run, *extra):
    return subprocess.run([str(server), '--project', str(project), '--recover-run', run, '--reason', 'Observed host exit',
                           '--ended-before', '2026-01-01T00:00:10.000Z', *extra],
                          env=env, capture_output=True, text=True, timeout=60)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--server', required=True)
    server = Path(parser.parse_args().server).resolve()
    env = dict(os.environ)
    if os.name == 'nt':
        env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env.get('PATH', '')
    with tempfile.TemporaryDirectory(prefix='evolver-recover-') as temporary:
        project = Path(temporary)
        before = prepare(project, 'capped')
        result = recover(server, env, project, 'capped', '--disk-gb', '0.000000001')
        require(result.returncode == 3 and 'over_budget' in result.stderr, 'recovery refuses a write above --disk-gb')
        require((project / 'runs/capped/status.json').read_bytes() == before, 'refused recovery leaves status unchanged')
        result = recover(server, env, project, 'capped', '--disk-gb', '-1')
        require(result.returncode == 3 and (project / 'runs/capped/status.json').read_bytes() == before,
                'recovery refuses an invalid --disk-gb')
        result = recover(server, env, project, 'capped', '--disk-gb', '1')
        require(result.returncode == 0, 'recovery succeeds inside --disk-gb: ' + result.stderr.strip())
        status = json.loads((project / 'runs/capped/status.json').read_text(encoding='utf-8'))
        require(status['status'] != 'queued' and 'recovery' in status, 'recovered status records the interruption')
        prepare(project, 'default')
        result = recover(server, env, project, 'default')
        require(result.returncode == 0, 'recovery without --disk-gb keeps the default cap: ' + result.stderr.strip())


if __name__ == '__main__':
    main()
