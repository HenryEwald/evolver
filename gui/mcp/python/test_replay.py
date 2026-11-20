"""Replay legacy command files in a real CLI without rewriting source evidence."""
import argparse
import asyncio
import csv
from datetime import datetime, timedelta, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from test_mcp import ClientSession, StdioServerParameters, require, stdio_client

ROOT = Path(__file__).resolve().parents[3]


async def check(args):
    server, engine, cli = (Path(getattr(args, name)).resolve() for name in ('server', 'engine', 'cli'))
    env = dict(os.environ)
    if os.name == 'nt':
        env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env.get('PATH', '')
    env['EVOLVERPATH'] = str(ROOT / 'fe') + os.pathsep + str(ROOT / 'doc')
    with tempfile.TemporaryDirectory(prefix='evolver-replay-') as temporary:
        project = Path(temporary)
        runs = project / 'runs'
        runs.mkdir()
        records, originals = [], {}
        cases = [('legacy', b'g 2\n', False),
                 ('marked', b'g 2\nprintf "EVOLVER_REPLAY_ENERGY %21.17g\\n", total_energy\n', False),
                 ('stale-marker', b'printf "EVOLVER_REPLAY_ENERGY %21.17g\\n", total_energy\ng 2\n', False),
                 ('mismatch', b'g 2\n', True)]
        for name, commands, mismatch in cases:
            folder = runs / name
            folder.mkdir()
            (folder / 'model.fe').write_bytes((ROOT / 'fe/cube.fe').read_bytes())
            (folder / 'run.cmd').write_bytes(commands)
            # Independent reference read; the legacy recorded file has no marker.
            run = subprocess.run([str(cli), '-x', '-f', 'run.cmd', 'model.fe'], cwd=folder, env=env,
                                 input=b'printf "REPLAY_TEST_REFERENCE %21.17g\\n", total_energy\nq\nq\n',
                                 stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
            require(run.returncode == 0, f'Reference CLI failed: {run.stderr!r}')
            values = re.findall(rb'REPLAY_TEST_REFERENCE\s+([-+0-9.eE]+)', run.stdout)
            require(len(values) == 1, 'Missing independent reference energy')
            energy = values[0].decode('ascii')
            if mismatch:
                energy = format(float(energy) * 1.000001, '.17g')
            (folder / 'transcript.txt').write_bytes(run.stdout)
            (folder / 'results.json').write_text(json.dumps({'energy': energy}))
            stamp = datetime.now(timezone.utc).isoformat()
            status = dict(kind='evolver-mcp-run', format_version=1, id=name, run_kind='existence_point',
                          time=stamp, status='ok', replay='not_run', elapsed_s=0)
            originals[name] = {}
            for artifact in ['model.fe', 'run.cmd', 'transcript.txt', 'results.json']:
                digest = hashlib.sha256((folder / artifact).read_bytes()).hexdigest()
                status[artifact + '_sha256'] = digest
                originals[name][artifact] = digest
            (folder / 'status.json').write_text(json.dumps(status))
            records.append([name, stamp, '', 'existence_point', '', '{}', '', 'g 2', '', energy, 'true', 'ok', 'not_run'])
        with (runs / 'ledger.csv').open('w', newline='') as ledger:
            writer = csv.writer(ledger)
            writer.writerow('run_id,time,target,kind,design_sha256,params,engine_build,schedule,coefficient,energy,converged,status,replay'.split(','))
            writer.writerows(records)
        params = StdioServerParameters(command=str(server), args=[
            '--mode', 'headless', '--engine', str(engine), '--cli', str(cli),
            '--project', str(project), '--toolsets', 'core,advanced,design,jobs,research'], env=env, cwd=ROOT)
        async with stdio_client(params) as (read, write):
            async with ClientSession(read, write, read_timeout_seconds=timedelta(seconds=30)) as session:
                await session.initialize()
                for name, _, mismatch in cases:
                    result = await session.call_tool('replay_cli', {'run': name})
                    require(not result.isError, f'Replay failed: {result.model_dump()}')
                    data = result.structuredContent
                    while 'replay' not in data:
                        require(data.get('state') not in ['failed', 'cancelled'], str(data))
                        result = await session.call_tool('job_wait', {'id': data['id'], 'timeout_s': 20})
                        require(not result.isError, str(result.model_dump()))
                        data = result.structuredContent
                        if data.get('state') == 'done':
                            data = data['result']
                    verdict = data['replay']
                    require(verdict.startswith('fail ') if mismatch else verdict == 'pass', f'{name}: {verdict}')
                    status = json.loads((runs / name / 'status.json').read_text())
                    require(status['replay'] == verdict, 'Persisted verdict differs')
                    for artifact, digest in originals[name].items():
                        require(hashlib.sha256((runs / name / artifact).read_bytes()).hexdigest() == digest,
                                f'Replay changed original evidence: {name}/{artifact}')
                    print(f'PASS {name}: {verdict}; original evidence unchanged', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', default='build-mcp-gui/gui/bin/evolver-mcp.exe')
    parser.add_argument('--engine', default='build-native/bin/evolver-engine.exe')
    parser.add_argument('--cli', default='build-native/bin/evolver.exe')
    asyncio.run(check(parser.parse_args()))
