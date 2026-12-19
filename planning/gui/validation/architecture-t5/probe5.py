"""T5 probe 5 rerun: results_get and state_get latency against extra project files.

Two sessions each run design_new 01-sessile-drop and design_apply, then six
results_get {} and six state_get {} per file count. The first sample of each
method and size is discarded; the median of the other five is reported.
Forward order is 0,500,2500 extra empty files, reverse 2500,500,0. The
server's stderr is kept so T5 storage-scan lines can be counted.

Usage: python -I probe5.py --server S --engine E --out DIR
"""
import argparse
import asyncio
from datetime import timedelta
import json
import os
from pathlib import Path
import shutil
import site
import statistics
import sys
import tempfile
import time

try:
    import mcp
except ModuleNotFoundError:
    sdk_site = Path(site.getusersitepackages())
    sys.path.append(str(sdk_site))
    if os.name == 'nt':
        for leaf in ('win32', 'win32/lib'):
            if (sdk_site / leaf).is_dir():
                sys.path.append(str(sdk_site / leaf))
        if (sdk_site / 'pywin32_system32').is_dir():
            _dlls = os.add_dll_directory(str(sdk_site / 'pywin32_system32'))
    import mcp
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

ROOT = Path(__file__).resolve().parents[4]


def set_extra(project, count):
    extra = project / 'extra'
    extra.mkdir(exist_ok=True)
    have = {p.name for p in extra.iterdir()}
    for i in range(count):
        if str(i) not in have:
            (extra / str(i)).write_bytes(b'')
    for name in have:
        if int(name) >= count:
            (extra / name).unlink()


async def run(args, project, order, label):
    env = os.environ.copy()
    env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env.get('PATH', '')
    env['EVOLVER_MCP_STORAGE_TRACE'] = '1'
    params = StdioServerParameters(command=str(args.server), args=[
        '--mode', 'headless', '--engine', str(args.engine), '--project', str(project),
        '--root', str(ROOT / 'fe'), '--root', str(ROOT / 'doc'),
        '--toolsets', 'core,advanced,design', '--engines', '4'], env=env, cwd=ROOT)
    rows = []
    with (args.out / f'{label}.stderr.txt').open('w', encoding='utf-8') as err:
        async with stdio_client(params, errlog=err) as (read, write):
            async with ClientSession(read, write, read_timeout_seconds=timedelta(seconds=60)) as session:
                await session.initialize()

                async def call(name, arguments):
                    start = time.perf_counter()
                    result = await session.call_tool(name, arguments)
                    ms = (time.perf_counter() - start) * 1000
                    if result.isError:
                        raise RuntimeError(f'{name}: {result.model_dump()}')
                    return result.structuredContent, ms

                sids = []
                for _ in range(2):
                    sid = (await call('session_open', {}))[0]['session']
                    await call('design_new', {'session': sid, 'template': '01-sessile-drop'})
                    await call('design_apply', {'session': sid})
                    sids.append(sid)
                for count in order:
                    set_extra(project, count)
                    for method in ('results_get', 'state_get'):
                        samples = []
                        for i in range(6):
                            sid = sids[i % 2]
                            _, ms = await call(method, {'session': sid})
                            samples.append(ms)
                        rows.append({'files': count, 'method': method, 'samples_ms': samples,
                                     'median_ms': statistics.median(samples[1:])})
                for sid in sids:
                    await call('session_close', {'session': sid})
    return rows


async def main_async(args):
    args.out.mkdir(parents=True, exist_ok=True)
    report = {}
    for label, order in (('forward', (0, 500, 2500)), ('reverse', (2500, 500, 0))):
        project = Path(tempfile.mkdtemp(prefix='evolver-t5-'))
        try:
            report[label] = await run(args, project, order, label)
        finally:
            shutil.rmtree(project, ignore_errors=True)
    (args.out / 'probe5.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    for label, rows in report.items():
        for row in rows:
            print(f"{label:8} {row['files']:5} {row['method']:12} median {row['median_ms']:8.2f} ms")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    args.server = args.server.resolve(); args.engine = args.engine.resolve(); args.out = args.out.resolve()
    asyncio.run(main_async(args))


if __name__ == '__main__':
    main()
