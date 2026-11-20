"""Resumable campaign runner for evolver-mcp jobs (Option B, replaces the cc47_* controllers).

One process owns one evolver-mcp server over stdio (the SDK client of
gui/mcp/python/test_mcp.py) and one state file. A job list names MCP tool calls;
the runner submits them up to the engine count, waits for each job, saves every
result, quarantines failures and continues, and stops submitting when the next
job would not fit the approved job-hour total or the host refuses the budget.
Option B decision 3: after an existence job it queues replay_cli only for the
runs that bracket each boundary, plus any runs a job names in "cite".

Run with the SDK venv:
  build-mcp-gui/mcp-sdk-venv/Scripts/python.exe research/tools/campaign.py \
      --jobs JOBS.json --state STATE.json [--engines 6] [--dry-run]

Jobs file: {"project": "research/jaron-2008", "jobs": [{"id": "c01-th10",
  "tool": "existence_find", "arguments": {...}, "design_path": "designs/x.evfd",
  "estimate_s": 5000, "replay": "boundaries", "cite": []}]}
design_path (project-relative) fills arguments.design at submission. The state
file is the only memory: rerunning with the same files resumes. A job left
"submitted" by a dead runner is marked "interrupted" and never resubmitted
automatically; its run records may need the host's interrupted-run recovery.
"""
import argparse
import asyncio
import csv
from datetime import datetime, timedelta, timezone
import importlib.util
import io
import json
import math
import os
from pathlib import Path
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
REPLAY_ESTIMATE = 1.2   # replay costs about 1.03x its solve (p90 1.2x, Task 47's 321 replays)
# F-47A: existence jobs on one design started together fail with "File operation
# requires confirmation" or "Model load timed out". A new one starts only after the
# previous one has recorded progress, or after this many seconds. 30 s since
# 42f1e2e7 (seed generation off the host's event loop) and b1a06a27 (120 s
# model-load wait) removed the causes; 120 s held a 12-engine batch to about
# 5 busy engines on average.
STAGGER_S = 30
FINAL = ('done', 'failed', 'partial', 'cancelled')


def now():
    return datetime.now(timezone.utc).isoformat()


def read_json(path):
    for _ in range(20):
        try:
            return json.loads(Path(path).read_text(encoding='utf-8-sig'))
        except (json.JSONDecodeError, PermissionError):
            time.sleep(0.25)   # a writer may hold or be replacing the file
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def write_json(path, value):
    path = Path(path)
    temp = path.with_suffix(path.suffix + '.tmp')
    temp.write_text(json.dumps(value, indent=2) + '\n', encoding='utf-8')
    temp.replace(path)


def launch_config():
    config = read_json(ROOT / '.mcp.json')['mcpServers']['evolver']
    args = list(config['args'])
    budget = {key: int(args[args.index(flag) + 1]) for key, flag in [
        ('job_hours', '--job-hours'), ('engines', '--engines'), ('disk_gb', '--disk-gb'), ('sweep_points', '--sweep-points')]}
    project = ROOT / args[args.index('--project') + 1]
    return config, args, budget, project


def approved(budget):
    """The launch budget must equal the last approval in the chain (Henry's)."""
    _, _, _, project = launch_config()
    records = read_json(project / 'data/inputs/budget-approvals.json')
    for prior, later in zip(records, records[1:]):
        if later['approved_by'] != 'Henry' or later['before'] != prior['after']:
            raise SystemExit('Unchained budget approval ' + later.get('id', '?'))
    if records[-1]['after'] != budget:
        raise SystemExit('.mcp.json budget differs from the last approval: ' + json.dumps(records[-1]['after']))


def durable_seconds(project):
    """Recorded job seconds the host charges against the budget (as in cc47_resume_map_schema)."""
    total = 0.0
    for path in (project / 'runs').glob('*/status.json'):
        value = read_json(path)
        if value.get('kind') == 'evolver-mcp-run':
            elapsed = value.get('elapsed_s', 0)
            if not (isinstance(elapsed, (int, float)) and math.isfinite(elapsed) and elapsed >= 0):
                raise SystemExit('Invalid durable usage in ' + str(path))
            total += elapsed
    usage = project / 'runs/usage.csv'
    if usage.exists():
        total += sum(float(r['elapsed_s']) for r in csv.DictReader(io.StringIO(usage.read_text(encoding='utf-8'))))
    return total


def disk_bytes(project):
    return sum(p.stat().st_size for p in (project / 'runs').rglob('*') if p.is_file())


def bracket_runs(project, result):
    """Runs at each boundary's v_ok and v_fail, from the existence.json the job wrote."""
    runs = set()
    for link in result.get('artifacts', []):
        uri = link.get('uri', '') if isinstance(link, dict) else ''
        if not uri.endswith('existence.csv'):
            continue
        folder = Path(uri.replace('file:///', '').replace('file://', '')).parent
        data = read_json(folder / 'existence.json')
        for branch in data.get('branches', []):
            for boundary in branch.get('boundaries', []):
                for key in ('v_ok', 'v_fail'):
                    for row in data.get('rows', []):
                        if row.get('run_id') and abs(float(row['v']) - float(boundary[key])) < 1e-10:
                            status = read_json(project / 'runs' / row['run_id'] / 'status.json')
                            if status.get('status') == 'ok':
                                runs.add(row['run_id'])
    return sorted(runs)


def point_runs(project, result):
    """Every solved point of an existence job (for single-point checks a report cites)."""
    runs = []
    for link in result.get('artifacts', []):
        uri = link.get('uri', '') if isinstance(link, dict) else ''
        if uri.endswith('existence.csv'):
            data = read_json(Path(uri.replace('file:///', '').replace('file://', '')).parent / 'existence.json')
            runs += [r['run_id'] for r in data.get('rows', []) if r.get('run_id') and
                     read_json(project / 'runs' / r['run_id'] / 'status.json').get('status') == 'ok']
    return runs


class Runner:
    def __init__(self, jobs_path, state_path, engines, dry, server=None):
        self.jobs_path, self.state_path, self.dry = Path(jobs_path).resolve(), Path(state_path).resolve(), dry
        self.state_path.parent.mkdir(parents=True, exist_ok=True)
        config, self.args, self.budget, self.project = launch_config()
        self.server = str(Path(server).resolve()) if server else config['command']
        if server and not Path(self.server).is_file():
            raise SystemExit(f'MCP executable not found: {self.server}')
        approved(self.budget)
        spec = read_json(self.jobs_path)
        if Path(ROOT / spec['project']).resolve() != self.project.resolve():
            raise SystemExit('Job list project differs from the .mcp.json project')
        # F-47A: an existence start applies its design in a disposable engine beside its
        # worker, so a full pool refuses it (over_budget, reported as "File operation
        # requires confirmation"). Keep one engine free.
        self.engines = min(engines or self.budget['engines'] - 1, self.budget['engines'] - 1)
        self.limit = self.budget['job_hours'] * 3600
        self.state = read_json(self.state_path) if self.state_path.exists() else dict(created=now(), jobs={})
        self.merge(spec)
        for entry in self.state['jobs'].values():
            if entry['status'] == 'submitted':
                entry.update(status='interrupted', note='runner ended while the job was live; inspect, recover if needed, then reset to pending')
        self.state.update(pid=os.getpid(), started=now(), budget=self.budget, stop=None)
        self.save()

    def merge(self, spec):
        """Add new jobs from the job file; pending entries take its latest spec."""
        for job in spec['jobs']:
            entry = self.state['jobs'].setdefault(job['id'], dict(status='pending', spec=job))
            entry['spec'] = job if entry['status'] == 'pending' else entry['spec']

    def stop_requested(self):
        """<state>.stop drains the batch: no new submissions, live jobs finish, the host exits normally."""
        return self.state_path.with_suffix('.stop').exists()

    def save(self):
        self.state['updated'] = now()
        counts = {}
        for entry in self.state['jobs'].values():
            counts[entry['status']] = counts.get(entry['status'], 0) + 1
        self.state['counts'] = counts
        write_json(self.state_path, self.state)
        print(self.state['updated'], json.dumps(counts), self.state.get('stop') or '', flush=True)

    def pending(self):
        return [k for k, e in self.state['jobs'].items() if e['status'] == 'pending']

    def live(self):
        return {e['job']: k for k, e in self.state['jobs'].items() if e['status'] == 'submitted'}

    def estimate(self, key):
        return float(self.state['jobs'][key]['spec'].get('estimate_s', 3600))

    def fits(self, key):
        committed = durable_seconds(self.project) + sum(self.estimate(k) for k in self.live().values())
        return committed + self.estimate(key) <= self.limit

    def arguments(self, key):
        spec = self.state['jobs'][key]['spec']
        args = dict(spec.get('arguments', {}))
        if 'design_path' in spec:
            args['design'] = read_json(self.project / spec['design_path'])
        return args

    def queue_replays(self, key, result):
        spec = self.state['jobs'][key]['spec']
        runs = []
        if spec.get('replay') == 'boundaries':
            runs += bracket_runs(self.project, result)
        elif spec.get('replay') == 'points':
            runs += point_runs(self.project, result)
        runs += spec.get('cite', [])
        for run in sorted(set(runs)):
            rid = 'replay-' + run
            if rid in self.state['jobs']:
                continue
            solve = read_json(self.project / 'runs' / run / 'status.json').get('elapsed_s', 600)
            self.state['jobs'][rid] = dict(status='pending', spec=dict(id=rid, tool='replay_cli', arguments=dict(run=run),
                                           estimate_s=REPLAY_ESTIMATE * solve + 30, parent=key))

    def finish(self, key, data, error=False):
        entry = self.state['jobs'][key]
        result = data.get('result', data) if isinstance(data, dict) else {}
        out = self.state_path.parent / (self.state_path.stem + '-results') / (key + '.json')
        out.parent.mkdir(exist_ok=True)
        write_json(out, data)
        entry.update(result=str(out.relative_to(ROOT)), finished=now())
        refused = data.get('needs_confirmation') or result.get('needs_confirmation') or result.get('kind') == 'over_budget'
        if refused and not data.get('id'):
            entry.update(status='pending', note='budget refusal; not started')
            self.state['stop'] = 'budget refusal from host'
            return
        replay_failed = entry['spec']['tool'] == 'replay_cli' and result.get('replay') != 'pass'
        if error or data.get('state') in ('failed', 'partial', 'cancelled') or replay_failed:
            entry.update(status='quarantined', error=result.get('error') or data.get('message') or 'see result')
            return
        entry['status'] = 'done'
        if entry['spec']['tool'] in ('existence_find',):
            self.queue_replays(key, result)

    async def staggered(self, session):
        """True when no existence job is still within its start-up window."""
        for job, key in self.live().items():
            entry = self.state['jobs'][key]
            if entry['spec']['tool'] != 'existence_find':
                continue
            age = (datetime.now(timezone.utc) - datetime.fromisoformat(entry['submitted'])).total_seconds()
            if age >= STAGGER_S:
                continue
            reply = await session.call_tool('job_status', dict(id=job))
            if not (reply.structuredContent or {}).get('progress'):
                return False
        return True

    async def run(self):
        if self.dry:
            for key in self.pending():
                print(key, self.estimate(key), 'fits' if self.fits(key) else 'does not fit')
            return
        sdk_spec = importlib.util.spec_from_file_location('conformance', ROOT / 'gui/mcp/python/test_mcp.py')
        sdk = importlib.util.module_from_spec(sdk_spec)
        sdk_spec.loader.exec_module(sdk)
        env = dict(os.environ)
        env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env['PATH']
        env['EVOLVERPATH'] = str(ROOT / 'fe') + ';' + str(ROOT / 'doc')
        args = self.args + ['--engine', str(ROOT / 'build-native/bin/evolver-engine.exe'),
                            '--cli', str(ROOT / 'build-native/bin/evolver.exe'),
                            '--toolsets', 'core,advanced,design,jobs,research']
        params = sdk.StdioServerParameters(command=str(ROOT / self.server), args=args, env=env, cwd=ROOT)
        log = self.state_path.with_suffix('.server.txt').open('a', encoding='utf-8')
        async with sdk.stdio_client(params, errlog=log) as (read, write):
            async with sdk.ClientSession(read, write, read_timeout_seconds=timedelta(seconds=120)) as session:
                await session.initialize()
                self.state['server'] = dict(command=self.server, args=args)
                while True:
                    try:
                        self.merge(read_json(self.jobs_path))   # jobs appended to the file join this batch
                    except (OSError, ValueError, KeyError):
                        pass
                    if self.stop_requested() and not self.state['stop']:
                        self.state['stop'] = 'drain requested'
                    if durable_seconds(self.project) >= self.limit:
                        self.state['stop'] = 'job-hour total reached'
                    pending, live = self.pending(), self.live()
                    if pending and len(live) < self.engines and not self.state['stop'] and \
                            disk_bytes(self.project) > 0.95 * self.budget['disk_gb'] * 1e9:
                        self.state['stop'] = 'run folders above 95% of the approved disk cap'
                    if pending and not live and not self.state['stop'] and not self.fits(pending[0]):
                        self.state['stop'] = 'next job does not fit the remaining job-hours'
                    while pending and len(live) < self.engines and not self.state['stop'] and self.fits(pending[0]):
                        key = pending[0]
                        tool = self.state['jobs'][key]['spec']['tool']
                        if tool == 'existence_find' and not await self.staggered(session):
                            break
                        pending.pop(0)
                        reply = await session.call_tool(tool, self.arguments(key))
                        data = reply.structuredContent or {}
                        if data.get('id') and not reply.isError:
                            self.state['jobs'][key].update(status='submitted', job=data['id'], submitted=now())
                        else:
                            self.finish(key, data or dict(error=str(reply.content)), True)
                        self.save()
                        live = self.live()
                    for job, key in list(self.live().items()):
                        reply = await session.call_tool('job_result', dict(id=job))
                        data = reply.structuredContent or {}
                        try:
                            if reply.isError:
                                self.finish(key, data or dict(error=str(reply.content)), True)
                            elif data.get('state') in FINAL:
                                self.finish(key, data, data['state'] != 'done')
                            else:
                                continue
                        except Exception as error:   # keep the live jobs; never exit mid-campaign on bookkeeping
                            self.state['jobs'][key].update(status='quarantined', error='runner bookkeeping: ' + repr(error))
                        self.save()
                    if not self.live() and (self.state['stop'] or not self.pending()):
                        break
                    await asyncio.sleep(10)
        self.state['ended'] = now()
        self.state['durable_hours'] = durable_seconds(self.project) / 3600
        self.state['disk_gb'] = disk_bytes(self.project) / 1e9
        self.save()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--jobs', required=True)
    parser.add_argument('--state', required=True)
    parser.add_argument('--engines', type=int, default=0)
    parser.add_argument('--server', help='MCP executable override; launch arguments and budget still come from .mcp.json')
    parser.add_argument('--dry-run', action='store_true')
    a = parser.parse_args()
    runner = Runner(a.jobs, a.state, a.engines, a.dry_run, a.server)
    try:
        asyncio.run(runner.run())
    except BaseException as error:
        runner.state.update(stop='runner error: ' + repr(error))
        runner.save()
        raise


if __name__ == '__main__':
    sys.exit(main())
