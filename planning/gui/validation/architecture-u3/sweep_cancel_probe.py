"""U3 step 1: an MCP sweep's job word and its run folder status.json agree.

Runs a real cold sweep through evolver-mcp twice: Stop before any point, and
Stop after the first point. Prints the job state and the persisted status.
Run with: py sweep_cancel_probe.py --server ... --engine ...  (not -I: the SDK
lives in the user site directory).
"""
import argparse, asyncio, json, os, tempfile, time
from datetime import timedelta
from pathlib import Path
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

ROOT = Path(__file__).resolve().parents[4]


async def run(args, project):
    env = os.environ.copy()
    env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env.get('PATH', '')
    params = StdioServerParameters(command=str(args.server), args=[
        '--mode', 'headless', '--engine', str(args.engine), '--project', str(project),
        '--root', str(ROOT / 'fe'), '--toolsets', 'core,advanced,design,jobs', '--engines', '4'], env=env, cwd=ROOT)
    rows = []
    with open(project / 'server.stderr.txt', 'w', encoding='utf-8') as err:
        async with stdio_client(params, errlog=err) as (read, write):
            async with ClientSession(read, write, read_timeout_seconds=timedelta(seconds=60)) as s:
                await s.initialize()
                async def call(name, a):
                    r = await s.call_tool(name, a)
                    if r.isError:
                        raise AssertionError(f'{name}: {r.model_dump()}')
                    return r.structuredContent
                sid = (await call('session_open', {}))['session']
                await call('design_new', {'session': sid, 'template': '01-sessile-drop'})
                for case, wait_points in (('stop-before-points', 0), ('stop-after-first-point', 1), ('full-success', None)):
                    values = [60, 70] if wait_points is None else [50, 60, 70, 80, 90, 100]
                    job = await call('sweep_run', {'session': sid, 'parameters': [
                        {'name': 'theta', 'values': values}], 'combine': 'grid', 'start': 'cold', 'parallel': 1})
                    jid = job['id']
                    if wait_points:
                        deadline = time.time() + 300
                        while time.time() < deadline:
                            st = await call('job_status', {'id': jid})
                            done = st['progress'] if st.get('message') == 'Sweep points completed' else 0
                            if done >= wait_points or st['state'] not in ('queued', 'running'):
                                break
                            await asyncio.sleep(0.2)
                    if wait_points is not None:
                        await call('job_cancel', {'id': jid})
                    final = None
                    for _ in range(30):
                        final = await call('job_wait', {'id': jid, 'timeout_s': 20})
                        if final['state'] not in ('queued', 'running'):
                            break
                    result = final.get('result', {})
                    sweep_id = result.get('sweep_id')
                    persisted = None
                    if sweep_id:
                        hits = [p for p in project.rglob('status.json') if sweep_id in str(p)]
                        persisted = json.loads(hits[0].read_text())['status'] if hits else None
                    rows.append({'case': case, 'job_state': final['state'], 'completed': result.get('completed'),
                                 'failed': result.get('failed'), 'stopped': result.get('stopped'), 'partial': result.get('partial'),
                                 'status_json': persisted, 'error': result.get('error')})
                    for p in project.rglob('status.json'):
                        if sweep_id and sweep_id not in str(p) and p.stat().st_mtime > 0:
                            pass
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--server', type=Path, required=True)
    ap.add_argument('--engine', type=Path, required=True)
    args = ap.parse_args()
    if os.environ.get('U3_PROJECT'):
        rows = asyncio.run(run(args, Path(os.environ['U3_PROJECT'])))
    else:
        with tempfile.TemporaryDirectory(prefix='u3-sweep-') as d:
            rows = asyncio.run(run(args, Path(d)))
    ok = True
    for r in rows:
        expect = {'stop-before-points': ('cancelled', 'cancelled'), 'stop-after-first-point': ('partial', 'partial'),
                  'full-success': ('done', 'ok')}[r['case']]
        agree = r['job_state'] == expect[0] and r['status_json'] == expect[1]
        if r['case'] == 'stop-after-first-point' and not r['completed']:
            agree = r['job_state'] == 'cancelled' and r['status_json'] == 'cancelled'
        ok &= agree
        print(('PASS ' if agree else 'FAIL ') + json.dumps(r))
    print('RESULT', 'PASS' if ok else 'FAIL')


if __name__ == '__main__':
    main()
