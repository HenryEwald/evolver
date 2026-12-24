"""evolver-mcp finds its own repository: py -3 gui/mcp/python/check_location.py <evolver-mcp> ...

Starts each server from an unrelated folder without --engine, --cli or --root.
Then it repeats this with a copy of the first server in small mock layouts.
Needs only the standard library and takes a few seconds.
"""
import json, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
failed = 0


def check(name, good, detail=''):
    global failed
    failed += not good
    print('PASS' if good else 'FAIL', name, '' if good else str(detail)[-600:])


def ask(server, project, requests):
    env = {k: v for k, v in os.environ.items() if k != 'EVOLVERPATH'}
    env['PATH'] = 'C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;' + env.get('PATH', '')
    process = subprocess.Popen([str(server), '--mode', 'headless', '--project', str(project)], cwd=project, env=env,
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    replies = []
    try:
        first = {'method': 'initialize', 'params': {'protocolVersion': '2025-06-18', 'capabilities': {},
                                                    'clientInfo': {'name': 'location', 'version': '1'}}}
        for number, request in enumerate([first, *requests], 1):
            text = json.dumps({'jsonrpc': '2.0', 'id': number, **request}) + '\n'
            if number == 2:
                text = '{"jsonrpc":"2.0","method":"notifications/initialized"}\n' + text
            process.stdin.write(text.encode())
            process.stdin.flush()
            while True:
                line = process.stdout.readline()
                if not line:
                    raise OSError('server stopped')
                reply = json.loads(line)
                if reply.get('id') == number:
                    replies.append(reply)
                    break
        process.stdin.close()
        process.wait(20)
    except OSError:
        pass
    finally:
        if process.poll() is None:
            process.kill()
    return replies[1:], process.wait(), process.stderr.read().decode(errors='replace')


def manual(page):
    return {'method': 'resources/read', 'params': {'uri': 'evolver://manual/' + page}}


def tool(name, **arguments):
    return {'method': 'tools/call', 'params': {'name': name, 'arguments': arguments}}


def text(replies, index):
    return json.dumps(replies[index]) if len(replies) > index else 'no reply'


for server in map(Path, sys.argv[1:]):
    server = server.resolve()
    with tempfile.TemporaryDirectory() as project:
        model = ROOT / 'fe/cube.fe'
        replies, code, errors = ask(server, project, [
            manual('commands.htm'), tool('session_open', model=str(model))])
        print(server)
        check('  starts without --engine', len(replies) == 2, errors)
        check('  serves a manual page', 'history list' in text(replies, 0), text(replies, 0)[:300])
        opened = replies[1].get('result', {}) if len(replies) > 1 else {}
        check('  opens fe/cube.fe in its engine', bool(opened) and not opened.get('isError'), text(replies, 1))

server = Path(sys.argv[1]).resolve()
for name, folder, engines, want in (
        ('bin, engine beside it', 'bin', ['bin', 'build-native/bin'], True),
        ('build tree, engine in bin', 'build-mcp-gui/gui/bin', ['bin'], True),
        ('build tree, engine in build-native', 'build-mcp-gui/gui/bin', ['build-native/bin'], True),
        ('no engine', 'bin', [], False)):
    with tempfile.TemporaryDirectory() as d:
        repo = Path(d) / 'repo'
        project = Path(d) / 'project'
        for path in (repo / folder, repo / 'doc', repo / 'fe', project, *(repo / e for e in engines)):
            path.mkdir(parents=True, exist_ok=True)
        (repo / 'doc/commands.htm').write_text('mock manual')
        (repo / 'fe/cube.fe').write_text('')
        copy = repo / folder / 'evolver-mcp.exe'
        shutil.copy(server, copy)
        for e in engines:
            for exe in ('evolver-engine.exe', 'evolver.exe'):
                (repo / e / exe).write_bytes(b'')
        replies, code, errors = ask(copy, project, [manual('commands.htm')])
        if want:
            check(name, 'mock manual' in text(replies, 0), text(replies, 0) + errors)
        else:
            check(name, code == 2 and '--engine' in errors, (code, errors))
        for _ in range(20):  # Windows can hold a program for a moment after it ends
            try:
                copy.unlink()
                break
            except PermissionError:
                time.sleep(0.1)
sys.exit(bool(failed))
