"""Validate both regime-map response forms with the official MCP SDK.

Supply a regime-map arguments JSON and completed tables. Only isolated copies
are written; the existence smoke job is cancelled immediately after submission.
"""
import argparse
import asyncio
import copy
from datetime import timedelta
import hashlib
import json
import os
from pathlib import Path
import shutil
import time

from jsonschema import ValidationError, validate
from test_mcp import ClientSession, StdioServerParameters, stdio_client


def hashes(folder):
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
            for p in folder.iterdir() if p.name.endswith(('.csv', '.csv.json'))}


async def check(args):
    raw = args.output.resolve()
    raw.mkdir()  # Keep earlier attempts and refuse an accidental rerun in place.
    project = raw / 'project'
    folder = project / 'tables'
    folder.mkdir(parents=True)
    original = hashes(args.tables)
    for name in original:
        shutil.copyfile(args.tables / name, folder / name)
    spec = json.loads(args.spec.read_text(encoding='utf-8'))
    spec = spec.get('arguments', spec)
    env = dict(os.environ)
    if os.name == 'nt':
        env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env['PATH']
    params = StdioServerParameters(command=str(args.server.resolve()), args=[
        '--mode', 'headless', '--project', str(project), '--job-hours', '1',
        '--engines', '1', '--disk-gb', '16', '--sweep-points', '20000',
        '--engine', str(args.engine.resolve()), '--cli', str(args.cli.resolve()),
        '--toolsets', 'core,design,jobs'], env=env)
    with (raw / 'server.stderr.txt').open('w') as errors:
        async with stdio_client(params, errlog=errors) as (read, write):
            async with ClientSession(read, write, read_timeout_seconds=timedelta(seconds=40)) as session:
                init = await session.initialize()
                catalog = await session.list_tools()
                schema = next(t.outputSchema for t in catalog.tools if t.name == 'regime_map_run')
                (raw / 'schema.json').write_text(json.dumps(schema, indent=2))

                async def call(name, arguments, label):
                    result = await session.call_tool(name, arguments)
                    (raw / (label + '.json')).write_text(result.model_dump_json(indent=2))
                    assert not result.isError, result
                    return result.structuredContent

                energy = dict(design=spec['design'], settings=dict(spec['settings'], stage='energy'), existence='tables')
                summary = await call('regime_map_run', energy, 'energy-response')
                validate(summary, schema)
                assert summary['winners'] > 0 and summary['points'] > 0
                assert all(hashes(folder)[n] == digest for n, digest in original.items()), 'Copied table contents changed'
                rejected = 0
                for key in summary:
                    malformed = dict(summary)
                    del malformed[key]
                    try:
                        validate(malformed, schema)
                    except ValidationError:
                        rejected += 1
                    else:
                        raise AssertionError('Missing required summary field accepted: ' + key)
                for malformed in [dict(summary, unexpected=True), dict(summary, winners='many'), {}]:
                    try:
                        validate(malformed, schema)
                    except ValidationError:
                        rejected += 1
                    else:
                        raise AssertionError('Malformed summary accepted')

                existence = copy.deepcopy(spec)
                existence['output'] = 'existence-smoke'
                existence['engines'] = 1
                settings = existence['settings']
                family = settings['families'][0]
                settings.update(stage='existence', families=[family], angles='30',
                                seed_volumes={family: '0.2'}, v_from='0.1', v_to='0.3',
                                v_step='0.1', v_min_step='0.01')
                queued = await call('regime_map_run', existence, 'existence-response')
                validate(queued, schema)
                await call('job_cancel', {'id': queued['id']}, 'cancel-response')
                began = time.monotonic()
                while True:
                    job = await call('job_result', {'id': queued['id']}, 'existence-final')
                    if job['state'] in ['done', 'failed', 'cancelled', 'partial']:
                        break
                    assert time.monotonic() - began < 90, 'Cancellation did not finish; inspect isolated project'
                    await asyncio.sleep(.5)
                assert hashes(args.tables) == original, 'Production tables changed'
                result = dict(status='PASS', server_sha256=hashlib.sha256(args.server.read_bytes()).hexdigest(),
                              catalog_version=init.serverInfo.model_dump().get('catalogVersion'),
                              energy=summary, existence=queued, final_state=job['state'],
                              rejected_malformed_summaries=rejected, source_table_hashes=original,
                              source_tables_unchanged=True, isolated_tables_identical=True)
                (raw / 'summary.json').write_text(json.dumps(result, indent=2) + '\n')
                print('PASS official SDK: synchronous energy summary, existence job, strict malformed-response checks; production tables unchanged')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ['server', 'engine', 'cli', 'spec', 'tables', 'output']:
        parser.add_argument('--' + name, type=Path, required=True)
    asyncio.run(check(parser.parse_args()))
