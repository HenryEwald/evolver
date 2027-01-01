"""Checkpoint A: official-SDK calls against native Evolver, with fresh CLI parity."""
import argparse
import asyncio
from datetime import timedelta
import hashlib
from importlib.metadata import version
import json
import os
from pathlib import Path
import re
import site
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit
from urllib.request import url2pathname

# -I excludes the user's SDK directory. Admit that directory only, without
# processing .pth files or adding this checkout to the import path (R-13).
try:
    import mcp
except ModuleNotFoundError as error:
    if error.name != 'mcp':
        raise
    sdk_site = Path(site.getusersitepackages())
    sys.path.append(str(sdk_site))
    if os.name == 'nt':
        # The SDK's Windows process wrapper imports pywin32. These are its
        # installed loader directories; do not execute unrelated .pth hooks.
        for leaf in ('win32', 'win32/lib'):
            directory = sdk_site / leaf
            if directory.is_dir():
                sys.path.append(str(directory))
        dlls = sdk_site / 'pywin32_system32'
        if dlls.is_dir():
            _sdk_dlls = os.add_dll_directory(str(dlls))
    import mcp
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from mcp.shared.exceptions import McpError
from mcp import types

ROOT = Path(__file__).resolve().parents[3]
RAW = ROOT / 'build-mcp-gui/mcp-conformance'


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def error_data(result):
    """Error results carry their JSON object as a text item after the summary."""
    for content in result.content[1:]:
        if content.type == 'text':
            try:
                value = json.loads(content.text)
            except ValueError:
                continue
            if isinstance(value, dict):
                return value
    return None


def cli_energy(cli, model, commands='g 10\nr\ng 10\n'):
    command_file = RAW / (model.stem + '-replay.cmd')
    command_file.write_text(commands + 'printf "MCP_PARITY %21.17g\\n", total_energy\nq\nq\n', encoding='utf-8')
    env = os.environ.copy()
    env['EVOLVERPATH'] = str(ROOT / 'fe') + os.pathsep + str(ROOT / 'doc')
    with command_file.open('rb') as source:
        run = subprocess.run([str(cli), '-x', str(model)], stdin=source, stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE, cwd=ROOT, env=env, timeout=30)
    (RAW / (model.stem + '-cli.stdout.txt')).write_bytes(run.stdout)
    (RAW / (model.stem + '-cli.stderr.txt')).write_bytes(run.stderr)
    require(run.returncode == 0, f'CLI exit {run.returncode}: {run.stderr!r}')
    values = re.findall(rb'MCP_PARITY\s+([-+0-9.eE]+)', run.stdout)
    require(len(values) == 1, 'CLI did not print exactly one energy marker')
    return values[0].decode('ascii')


def bad_utf8(server, engine, project, env):
    # Exercise byte framing separately: the SDK deliberately emits valid UTF-8.
    source = RAW / 'invalid-utf8.jsonl'
    source.write_bytes(b'{"jsonrpc":"2.0","id":99,"method":"ping"}\xc3\n')
    with source.open('rb') as stream:
        run = subprocess.run([str(server), '--mode', 'headless', '--engine', str(engine), '--project', str(project)],
                             stdin=stream, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, cwd=ROOT, timeout=10)
    (RAW / 'invalid-utf8.stdout.jsonl').write_bytes(run.stdout)
    (RAW / 'invalid-utf8.stderr.txt').write_bytes(run.stderr)
    rows = [json.loads(line) for line in run.stdout.splitlines()]
    require(run.returncode == 0 and len(rows) == 1 and rows[0].get('error', {}).get('code') == -32700,
            f'Invalid UTF-8 must be a parse error: {rows}')


async def check(args, project):
    server, engine, cli = (Path(getattr(args, name)).resolve() for name in ('server', 'engine', 'cli'))
    for binary in (server, engine, cli):
        require(binary.is_file(), f'Missing executable: {binary}')
    require(project.is_dir(), f'Project directory does not exist: {project}')
    require(version('mcp') == '1.27.1', 'This card pins the development SDK to mcp 1.27.1')
    RAW.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    if os.name == 'nt':
        env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env.get('PATH', '')
    params = StdioServerParameters(command=str(server), args=[
        '--mode', 'headless', '--engine', str(engine), '--project', str(project),
        '--root', str(ROOT / 'fe'), '--root', str(ROOT / 'doc'),
        '--toolsets', 'core,advanced,design', '--engines', '2'], env=env, cwd=ROOT)
    provenance = {'sdk': version('mcp'), 'executables': {
        str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in (server, engine, cli)}}
    (RAW / 'provenance.json').write_text(json.dumps(provenance, indent=2) + '\n', encoding='utf-8')
    with (RAW / 'server.stderr.txt').open('w', encoding='utf-8') as stderr:
        async with stdio_client(params, errlog=stderr) as (read, write):
            async with ClientSession(read, write, read_timeout_seconds=timedelta(seconds=20),
                                     client_info=types.Implementation(name='mcp-conformance', version='1')) as session:
                initialized = await session.initialize()
                require(initialized.protocolVersion in ('2025-11-25', '2025-06-18'), 'Protocol negotiation')
                require(initialized.serverInfo.name == 'evolver', 'Server name')
                caps = initialized.capabilities
                require(caps.tools is not None and caps.resources is not None and caps.prompts is not None and caps.logging is not None, 'Missing capability')
                require(caps.tools.listChanged is False and caps.resources.listChanged is False and caps.prompts.listChanged is False, 'Static catalog capabilities')
                catalog = await session.read_resource('evolver://catalog')
                require(any(getattr(item, 'text', '') for item in catalog.contents), 'Catalog text resource')
                print(f'PASS 1 initialize: {initialized.protocolVersion}, evolver, capabilities and catalog', flush=True)

                listed = await session.list_tools()
                names = {tool.name for tool in listed.tools}
                require({'session_open', 'engine_command', 'state_get', 'actions_list', 'action_run'} <= names, 'Missing tool')
                for tool in listed.tools:
                    description = tool.description or ''
                    sentences = [s for s in re.split(r'[.!?](?:\s|$)', description) if s.strip()]
                    require(description and len(sentences) <= 2 and tool.inputSchema.get('type') == 'object', f'Tool description/input schema: {tool.name}')
                print(f'PASS 2 tools/list: {len(listed.tools)} described tools with object input schemas', flush=True)

                async def call(name, arguments, error=False):
                    result = await session.call_tool(name, arguments)
                    require(result.isError == error, f'{name}: {result.model_dump()}')
                    if error:
                        require(result.structuredContent is None and error_data(result) is not None, f'{name}: error details belong in a JSON text item')
                    else:
                        require(result.structuredContent is not None, f'{name}: missing structuredContent')
                    for content in result.content:
                        if content.type == 'text':
                            require(len(content.text.splitlines()) <= 3, f'{name}: summary over three lines')
                    return result

                empty_sid=(await call('session_open',{})).structuredContent['session']
                empty_state=(await call('state_get',{'session':empty_sid,'precision':'full'})).structuredContent
                require(empty_state['energy'] is None,'No-model state remains readable')
                await call('session_close',{'session':empty_sid})
                opened = await call('session_open', {'mode': 'headless', 'model': str(ROOT / 'fe/cube.fe')})
                sid = opened.structuredContent['session']
                require(opened.structuredContent['capabilities']['external_processes'] is False, 'Engine not sandboxed')
                for command in ('g 10', 'r', 'g 10'):
                    command_result = await call('engine_command', {'session': sid, 'command': command})
                    capture = command_result.structuredContent['capture']
                    require(capture['attribution'] == 'best_effort' and capture['completed']
                            and int(capture['execution']) > 0, 'Missing command capture metadata')
                state = await call('state_get', {'session': sid, 'precision': 'full'})
                observed = state.structuredContent['energy']
                require(isinstance(observed, str), 'Full engine energy is not a decimal string')
                reference = await asyncio.to_thread(cli_energy, cli, ROOT / 'fe/cube.fe')
                require(observed == reference, f'17-digit parity: engine {observed}, CLI {reference}')
                (RAW / 'parity.json').write_text(json.dumps({'session': sid, 'commands': ['g 10', 'r', 'g 10'],
                    'engine_energy': observed, 'cli_energy': reference, 'comparison': 'exact decimal string, %.17g'}) + '\n', encoding='utf-8')
                history = await call('history_get', {'session': sid})
                require(all(row['origin'] == 'Agent (mcp-conformance)' for row in history.structuredContent['history']), 'Command origin')
                print(f'PASS 3 real cube + fresh CLI: engine={observed}, CLI={reference}, exact at 17 significant digits', flush=True)

                # D-234: full numerical reads survive source-metadata pressure.
                detail_model=project/'numerical-state.fe'
                declarations=''.join(f'parameter ndp{i} = {i+0.125:.17g}\n' for i in range(34))
                declarations+=''.join(f'quantity ndq{i} info_only method facet_area\n' for i in range(6))
                detail_model.write_text((ROOT/'fe/cube.fe').read_text().replace('vertices\n',declarations+'vertices\n',1))
                detail_sid=(await call('session_open',{'model':str(detail_model)})).structuredContent['session']
                detail_history=(await call('history_get',{'session':detail_sid})).structuredContent
                detail=(await call('state_get',{'session':detail_sid,'precision':'full'})).structuredContent
                require(detail.get('detail_profile')=='numerical' and detail['detail_truncated'] is False,'Complete numerical profile')
                require(detail['variables']['ndp33']=='33.125' and len(detail['quantities']['rows'])==6,'All exact numerical values after symbol pressure')
                require((await call('history_get',{'session':detail_sid})).structuredContent==detail_history,'Numerical query issued no model command')
                await call('session_close',{'session':detail_sid})
                fixture=os.environ.get('EVOLVER_STATE_DETAIL_FIXTURE')
                if fixture:
                    detail_model.write_bytes(Path(fixture).read_bytes())
                    detail_sid=(await call('session_open',{'model':str(detail_model)})).structuredContent['session']
                    detail=(await call('state_get',{'session':detail_sid,'precision':'full'})).structuredContent
                    require(detail['detail_profile']=='numerical' and len(detail['variables'])==34 and len(detail['quantities']['rows'])==6,'Exact generated F1 source load/query only')
                    await call('session_close',{'session':detail_sid})
                detail_model.write_text((ROOT/'fe/cube.fe').read_text().replace('vertices\n',''.join(
                    f'parameter overflow{i} = {i}\n' for i in range(120))+'vertices\n',1))
                detail_sid=(await call('session_open',{'model':str(detail_model)})).structuredContent['session']
                await call('state_get',{'session':detail_sid,'precision':'full'},error=True)
                summary=(await call('state_get',{'session':detail_sid,'fields':['energy','counts'],'precision':'full'})).structuredContent
                require(isinstance(summary['energy'],str),'Summary-only fields remain readable despite detail overflow')
                await call('session_close',{'session':detail_sid})
                (RAW/'numerical-state.json').write_text(json.dumps(detail,indent=2)+'\n')
                print('PASS numerical profile: complete exact values, inert history and oversized-state refusal',flush=True)

                running = asyncio.create_task(session.call_tool('engine_command', {'session': sid, 'command': 'g 100000'}))
                await asyncio.sleep(0.1)
                await call('engine_cancel', {'session': sid})
                cancelled = await asyncio.wait_for(running, timeout=10)
                require(cancelled.isError and (error_data(cancelled) or {}).get('outcome') == 'cancelled', f'Cancellation outcome: {cancelled.model_dump()}')
                prompt = await call('engine_command', {'session': sid, 'command': 's', 'timeout_s': 0.4}, error=True)
                require(error_data(prompt)['outcome'] == 'timeout', 'Prompt did not time out')
                resumed = await call('engine_command', {'session': sid, 'command': 'print 123'})
                require('123' in resumed.structuredContent['stdout_tail'] and
                        not resumed.structuredContent['stderr_tail'], 'Stale prompt output')
                flood = 'for (inx := 1; inx <= 2200; inx += 1) errprintf "' + 'x' * 1024 + '\\n"'
                large = await call('engine_command', {'session': sid, 'command': flood})
                require(large.structuredContent['capture']['stderr_truncated'], 'Missing stderr clipping flag')
                for marker in ('late-first', 'late-second'):
                    late = await call('engine_command', {'session': sid, 'command': f'errprintf "{marker}\\n"'})
                    require(marker in late.structuredContent['stderr_tail'], 'Short diagnostic lost after raw cap')
                require('late-first' not in late.structuredContent['stderr_tail'], 'Previous capture reused')
                transcript = Path(url2pathname(urlsplit(late.structuredContent['transcript']).path))
                require(transcript.stat().st_size > 2 * 1024 * 1024 and
                        b'late-second' in transcript.read_bytes()[-4096:], 'Transcript lost late stderr')
                print('PASS 4 cancellation: g 100000 cancelled; subsequent command works', flush=True)

                try:
                    await session.call_tool('no_such_tool', {})
                    raise AssertionError('Unknown tool accepted')
                except McpError as error:
                    require(error.error.code == -32602, f'Unknown tool code: {error}')
                await call('engine_command', {'session': sid}, error=True)
                with tempfile.TemporaryDirectory(prefix='evolver-mcp-outside-') as outside:
                    foreign = Path(outside) / 'cube.fe'
                    foreign.write_bytes((ROOT / 'fe/cube.fe').read_bytes())
                    denied = await call('session_open', {'model': str(foreign)}, error=True)
                    require('outside allowed roots' in str(error_data(denied)), 'Outside-root refusal reason')
                await asyncio.to_thread(bad_utf8, server, engine, project, env)
                print('PASS 5 errors: unknown tool, bad arguments, outside root and invalid UTF-8 refused', flush=True)

                actions = await call('actions_list', {'session': sid})
                require(any(a['id'] == 'mesh.refine' for a in actions.structuredContent['actions']), 'Registry rows missing')
                await call('action_run', {'session': sid, 'id': 'mesh.refine', 'params': {}})
                history = await call('history_get', {'session': sid, 'last': 1})
                require(history.structuredContent['history'][0]['command'] == "'r'", 'Action bypassed shared history/built-in spelling')
                print(f'PASS 6 registry: {len(actions.structuredContent["actions"])} rows; parameterless quoted refine works', flush=True)

                before = (await call('state_get', {'session': sid})).structuredContent
                require('solve' not in before, 'A solve result before any solve')
                await call('action_run', {'session': sid, 'id': 'analysis.solve', 'params': {'steps': 1}})
                await call('action_run', {'session': sid, 'id': 'analysis.solve', 'params': {}})
                history = await call('history_get', {'session': sid, 'last': 2})
                require([row['command'] for row in history.structuredContent['history']] == ['solve 1', 'solve'], 'Solve commands')
                solved = (await call('state_get', {'session': sid, 'fields': ['solve']})).structuredContent['solve']
                require(solved['status'] == 0 and solved['steps'] > 0 and 'stable' in solved['text'], f'Solve result: {solved}')
                print(f'PASS solve action: {solved["text"]}', flush=True)

                denied = await call('engine_command', {'session': sid, 'command': 'system "echo hi"'}, error=True)
                require('--sandbox' in str(error_data(denied)), 'Missing sandbox engine diagnostic')
                await call('engine_command', {'session': sid, 'command': 'print 456'})
                offset = transcript.stat().st_size
                draining = asyncio.create_task(session.call_tool('engine_command', {'session': sid, 'command': 'print 457'}))
                with transcript.open('rb') as log:
                    for _ in range(200):
                        log.seek(offset)
                        if b'completed: ok' in log.read():
                            break
                        await asyncio.sleep(0.005)
                    else:
                        raise AssertionError('No engine completion in transcript')
                await call('session_close', {'session': sid})
                closed = await asyncio.wait_for(draining, timeout=5)
                require(closed.isError and (error_data(closed) or {}).get('outcome') == 'cancelled',
                        'Close during drain returned stale success')
                remaining = await call('session_list', {})
                require(remaining.structuredContent['sessions'] == [], 'Closed session retained')
                print('PASS 7 sandbox: engine refuses system; recovery and session close work', flush=True)

                # FIX-226: 64 edges need several engine replies; the tool answers all of them in order.
                ids_sid = (await call('session_open', {'model': str(ROOT / 'fe/cube.fe')})).structuredContent['session']
                await call('engine_command', {'session': ids_sid, 'command': 'r;r'})
                edge_ids, offset = [], 0
                while len(edge_ids) < 64:
                    edge_page = (await call('elements_query', {'session': ids_sid, 'type': 'edge', 'offset': offset})).structuredContent
                    edge_ids += [e['id'] for e in edge_page['elements']]
                    offset = int(edge_page['next_offset'])
                edge_ids = edge_ids[:64]
                answer = (await call('elements_query', {'session': ids_sid, 'type': 'edge', 'ids': edge_ids})).structuredContent
                require([e['id'] for e in answer['elements']] == edge_ids and answer['more'] is False, 'Every requested ID answered in order')
                await call('elements_query', {'session': ids_sid, 'type': 'edge', 'ids': [str(int(edge_ids[0]) + 2**32)]}, error=True)
                await call('session_close', {'session': ids_sid})
                # FIX-231: a string model is measured in lengths and its bodies in areas.
                string_model = project / 'string-units.fe'
                string_model.write_text('string\nspace_dimension 2\nvertices\n1 0 0\n2 1 0\n3 0 1\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3\nbodies\n1 1\n', encoding='utf-8')
                string_sid = (await call('session_open', {'model': str(string_model)})).structuredContent['session']
                string_state = (await call('state_get', {'session': string_sid})).structuredContent
                require(string_state['units']['area'] == 'model_length' and string_state['bodies']['units']['volume'] == 'model_length^2'
                        and abs(string_state['area'] - 2 - 2**.5) < 1e-6 and abs(string_state['bodies']['rows'][0][2] - .5) < 1e-6, f'String units: {string_state}')
                await call('session_close', {'session': string_sid})
                topology_session = (await call('session_open', {})).structuredContent['session']
                await call('design_new', {'session': topology_session})
                await call('design_edit', {'session': topology_session, 'what': 'Centred gas sphere, liquid fill 0.45', 'ops': [
                    {'op': 'set_units', 'system': 'dimensionless', 'length_scale': '1'},
                    {'op': 'set_gravity', 'enabled': False},
                    {'op': 'add_feature', 'kind': 'DomedTank', 'name': 'Tank', 'role': 'Wall',
                     'dims': {'radius': '1', 'length': '0', 'low_aspect': '1', 'high_aspect': '1', 'wall': '0'}},
                    {'op': 'add_feature', 'kind': 'Sphere', 'name': 'Gas', 'role': 'Gas', 'fluid': 'Water',
                     'dims': {'radius': '(1-0.45)^(1/3)'}},
                    {'op': 'set_mesh', 'target_length': '0.25'},
                    {'op': 'set_study', 'refinements': 0, 'iterations': 10}]})
                generated = (await call('design_generate', {'session': topology_session})).structuredContent
                await call('design_apply', {'session': topology_session})
                await call('engine_command', {'session': topology_session, 'command': 'g 10'})
                topology = (await call('topology_get', {'session': topology_session})).structuredContent
                require(topology['advisory'] and len(topology['regions']) == 1 and not topology['severed'], f'Centred sphere topology: {topology}')
                require(topology['voxel_size'] > 0 and topology['units']['volume'] == 'model_length^3', 'Topology resolution and units')
                energy = (await call('state_get', {'session': topology_session, 'precision': 'full'})).structuredContent['energy']
                model = RAW / 'topology-model.fe'
                model.write_bytes(Path(generated['path']).read_bytes())
                reference = await asyncio.to_thread(cli_energy, cli, model, 'g 10\n')
                require(abs(float(energy) - float(reference)) / max(1, abs(float(reference))) <= 1e-12, 'Topology fixture fresh CLI relative 1e-12')
                topology['cli_parity'] = {'engine_energy': energy, 'cli_energy': reference, 'tolerance': 1e-12}
                (RAW / 'topology.json').write_text(json.dumps(topology, indent=2) + '\n', encoding='utf-8')
                # g leaves the info-only moments current (D-304). A modulus
                # assignment makes one stale without moving the mesh; D-278
                # refuses it and v (show_volumes) evaluates it. FIX-171: the
                # refused read names that refresh.
                current = (await call('moments_get', {'session': topology_session, 'precision': 'full'})).structuredContent
                require(not current.get('warnings') and None not in current['moments']['rows'][0], f'Moments after g are current: {current}')
                await call('engine_command', {'session': topology_session, 'command': 'moment_Gas_z_instance.modulus := 1'})
                stale_result = (await call('moments_get', {'session': topology_session, 'precision': 'full'})).structuredContent
                require(any('top-level v' in w for w in stale_result.get('warnings', [])), 'Stale moments name the v refresh (FIX-171)')
                await call('engine_command', {'session': topology_session, 'command': 'v'})
                moment_result = (await call('moments_get', {'session': topology_session, 'precision': 'full'})).structuredContent
                # Zero-g translation is unconstrained: evolution need not keep
                # the mesh centred. Explicitly centre this fixture using the
                # engine's reported decimal centroid, then verify the moments.
                initial_table = moment_result['moments']
                require(len(initial_table['rows']) == 1, 'Single gas body centering fixture')
                initial = dict(zip(initial_table['columns'], initial_table['rows'][0]))
                require(all(isinstance(initial[key], str) for key in ('centroid_x', 'centroid_y', 'centroid_z')), 'Engine centroid required for centering')
                centering = 'foreach vertex vv do { ' + '; '.join(
                    f'vv.{axis} := vv.{axis} - ({initial["centroid_" + axis]})' for axis in 'xyz') + '; }; recalc'
                await call('engine_command', {'session': topology_session, 'command': centering})
                await call('engine_command', {'session': topology_session, 'command': 'v'})
                moment_result = (await call('moments_get', {'session': topology_session, 'precision': 'full'})).structuredContent
                moment_table = moment_result['moments']
                require(moment_table['units']['M_x'] == '1', 'Dimensionless moment units')
                ratios = []
                for row in moment_table['rows']:
                    values = dict(zip(moment_table['columns'], row))
                    require(all(isinstance(values[key], str) for key in ('volume', 'M_x', 'M_y', 'M_z', 'centroid_x')), 'Full moment strings')
                    volume = float(values['volume'])
                    ratio = sum(float(values[key]) ** 2 for key in ('M_x', 'M_y', 'M_z')) ** 0.5 / volume  # tank R=1
                    require(ratio < 1e-10, f'Centred sphere |M|/(V R): {ratio}')
                    ratios.append(ratio)
                require(ratios, 'No body moment rows')
                report = (await call('results_get', {'session': topology_session, 'precision': 'full'})).structuredContent
                require(report['moments'] == moment_table, 'Results and moments tables disagree')
                centred_energy = (await call('state_get', {'session': topology_session, 'precision': 'full'})).structuredContent['energy']
                centred_cli = await asyncio.to_thread(cli_energy, cli, model, 'g 10\n' + centering + '\nfluid_report();\n')
                require(abs(float(centred_energy) - float(centred_cli)) / max(1, abs(float(centred_cli))) <= 1e-12, 'Centred moments fixture fresh CLI relative 1e-12')
                (RAW / 'moments.json').write_text(json.dumps({'result': moment_result, 'ratios': ratios, 'tolerance': 1e-10}, indent=2) + '\n', encoding='utf-8')
                await call('session_close', {'session': topology_session})
                print('PASS 8 topology: zero-acceleration sphere tank, centred gas at liquid fill 0.45; one region, not severed', flush=True)
                print(f'PASS 9 moments: centred gas sphere |M|/(V R)={max(ratios):.17g} < fixed 1e-10; results table agrees', flush=True)
                fallback = (await call('ui_ask', {'question': 'Choose a schedule', 'options': ['short', 'long']})).structuredContent
                require(fallback.get('needs_confirmation') and fallback.get('question_id'), 'Non-elicitation client needs a pending ticket')
    decisions = iter(('accept', 'decline'))
    async def elicit(_context, request):
        require(request.mode == 'form' and 'answer' in request.requestedSchema['properties'], 'Expected form elicitation')
        action = next(decisions)
        return types.ElicitResult(action=action, content={'answer': 'short'} if action == 'accept' else None)
    with (RAW / 'elicitation.stderr.txt').open('w', encoding='utf-8') as stderr:
        async with stdio_client(params, errlog=stderr) as (read, write):
            async with ClientSession(read, write, read_timeout_seconds=timedelta(seconds=20),
                                     elicitation_callback=elicit) as session:
                await session.initialize()
                question = {'question': 'Choose a schedule', 'options': ['short', 'long']}
                accepted = await session.call_tool('ui_ask', question)
                declined = await session.call_tool('ui_ask', question)
                require(not accepted.isError and accepted.structuredContent['action'] == 'accept' and accepted.structuredContent['content']['answer'] == 'short', 'Validated elicitation answer')
                require(not declined.isError and declined.structuredContent['action'] == 'decline', 'Elicitation decline')
    (RAW / 'interaction.json').write_text(json.dumps({'pending': fallback, 'accepted': accepted.structuredContent, 'declined': declined.structuredContent}, indent=2) + '\n', encoding='utf-8')
    print('PASS 10 interaction: fallback ticket, official-SDK form acceptance and decline', flush=True)
    with (RAW / 'user-text.stderr.txt').open('w', encoding='utf-8') as stderr:
        async with stdio_client(params, errlog=stderr) as (read, write):
            async with ClientSession(read, write, read_timeout_seconds=timedelta(seconds=20)) as session:
                await session.initialize()
                async def call_design(name, arguments):
                    result = await session.call_tool(name, arguments)
                    require(not result.isError, f'{name}: {result.model_dump()}')
                    return result.structuredContent
                sid = (await call_design('session_open', {}))['session']
                await call_design('design_new', {'session': sid, 'template': '01-sessile-drop'})
                await call_design('design_save', {'session': sid, 'path': 'u.fe'})
                await call_design('session_close', {'session': sid})
                marker = b'\n// sdk-user-text-marker\n'
                with (project / 'u.fe').open('ab') as output:
                    output.write(marker)
                sid = (await call_design('session_open', {'design': 'u.fe'}))['session']
                await call_design('design_generate', {'session': sid, 'path': 'a.fe'})
                await call_design('session_close', {'session': sid})
                sid = (await call_design('session_open', {}))['session']
                await call_design('design_open', {'session': sid, 'path': 'u.fe'})
                await call_design('design_generate', {'session': sid, 'path': 'b.fe'})
                await call_design('session_close', {'session': sid})
                a, b = ((project / name).read_bytes() for name in ('a.fe', 'b.fe'))
                require(marker in a and marker in b and a == b, 'User text and generated bytes agree between open routes')
    print('PASS 11 user text: session_open and design_open agree', flush=True)
    print('RESULT PASS (11 groups; official mcp SDK 1.27.1)', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', default='build-mcp-gui/gui/bin/evolver-mcp.exe')
    parser.add_argument('--engine', default='build-native/bin/evolver-engine.exe')
    parser.add_argument('--cli', default='build-native/bin/evolver.exe')
    parser.add_argument('--project', type=Path)
    args = parser.parse_args()
    if args.project:
        asyncio.run(check(args, args.project.resolve()))
    else:
        with tempfile.TemporaryDirectory(prefix='evolver-mcp-conformance-') as project:
            asyncio.run(check(args, Path(project)))


if __name__ == '__main__':
    main()
