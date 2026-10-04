"""Release matrix: identical p1 CLI/bridge commands and printed numbers.

Run from the repository root: py -3 planning/gui/validation/24-numerical.py
No graphics, mocks or client-side numerical calculations are used.
"""
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import threading

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'gui/protocol'))
from client_fixture import Decoder, SESSION, frame, message

OUT = ROOT / 'planning/gui/validation/24-native/numerical'
OUT.mkdir(parents=True, exist_ok=True)
ENV = os.environ.copy()
ENV['EVOLVERPATH'] = str(ROOT / 'fe') + os.pathsep + str(ROOT / 'doc')


def reports(data):
    # Prompt text can precede printf's output on the same line.
    return re.findall(rb'RELEASE_(?:STATE|BODY|VERTEX) [-+0-9][^\r\n]*', data)


def bridge(model, commands, stem):
    output = [bytearray(), bytearray()]
    threads = []
    process = None
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(30)
        try:
            process = subprocess.Popen([
                str(ROOT / 'bin/evolver-engine.exe'), '--bridge',
                str(listener.getsockname()[1]), SESSION, '-p1', str(ROOT / model)
            ], cwd=ROOT, env=ENV, stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            for stream, target in zip((process.stdout, process.stderr), output):
                def drain(stream=stream, target=target):
                    for block in iter(lambda: stream.read(4096), b''):
                        target.extend(block)
                thread = threading.Thread(target=drain)
                thread.start()
                threads.append(thread)
            connection, _ = listener.accept()
            with connection:
                connection.settimeout(120)
                decoder, events = Decoder(), []
                sequence, generation = 0, '0'

                def send(kind, payload, **fields):
                    nonlocal sequence
                    sequence += 1
                    connection.sendall(frame(message(kind, sequence, payload=payload, **fields)))

                def until(kind):
                    nonlocal generation
                    while True:
                        while not events:
                            data = connection.recv(65536)
                            assert data, 'control EOF'
                            events.extend(decoder.feed(data))
                        event = events.pop(0)
                        generation = event.get('model_generation', generation)
                        assert event['message_type'] not in ('protocol_error', 'input_needed'), event
                        if event['message_type'] == kind:
                            return event

                send('hello', {'role': 'client', 'versions': [1]})
                assert until('command_finished')['payload']['outcome'] == 'ok'
                for index, command in enumerate(commands, 1):
                    send('submit_input', {'input_context': 'main', 'text': command,
                         'chunk_index': '0', 'final': True}, request_id=str(index),
                         model_generation=generation)
                    assert until('command_finished')['payload']['outcome'] == 'ok', command
                send('shutdown', {})
                until('shutdown_ack')
                assert process.wait(timeout=15) == 0
        finally:
            if process is not None:
                if process.poll() is None:
                    process.kill()
                process.wait(timeout=15)
            for thread in threads:
                thread.join(timeout=15)
            for name, data in zip(('stdout', 'stderr'), output):
                (OUT / f'{stem}-bridge-{name}.txt').write_bytes(data)
    return reports(output[0])


state = 'printf "RELEASE_STATE %.17g %d %d %d %d %d\\n", total_energy, vertex_count, edge_count, facet_count, body_count, check_count'
body = 'foreach body bb do printf "RELEASE_BODY %d %.17g %.17g %.17g\\n", bb.id, bb.volume, bb.target, bb.pressure'
coordinates = 'foreach vertex vv do { printf "RELEASE_VERTEX %d", vv.id; for ( release_axis := 1; release_axis <= space_dimension; release_axis += 1 ) printf " %.17g", vv.x[release_axis]; printf "\\n"; }'
fixtures = [
    ('cube', 'fe/cube.fe', ['g 10', 'r', 'g 10']),
    ('mound', 'fe/mound.fe', ['g 10', 'r', 'g 10']),
    ('knotty', 'fe/knotty.fe', ['g 5']),
    ('twointor', 'fe/twointor.fe', ['g 5']),
    ('quad', 'fe/quad.fe', ['g 5']),
    ('qmound', 'fe/qmound.fe', ['g 5']),
    ('simplex3', 'fe/simplex3.fe', []),
    ('100grain', 'fe/100grain.fe', ['g 1']),
    ('lagrange2', 'fe/cube.fe', ['lagrange 2', 'g 5']),
]
results = []
for name, model, operations in fixtures:
    commands = ['autodisplay off', 'C', state, body] + operations + ['C', state, body, coordinates]
    path = OUT / f'{name}.cmd'
    path.write_text('\n'.join(commands + ['q', 'q']) + '\n', encoding='utf-8', newline='\n')
    try:
        cli = subprocess.run([str(ROOT / 'bin/evolver.exe'), '-p1', '-x', '-f', str(path),
                              str(ROOT / model)], cwd=ROOT, env=ENV, input=b'',
                             capture_output=True, timeout=120)
        (OUT / f'{name}-cli-stdout.txt').write_bytes(cli.stdout)
        (OUT / f'{name}-cli-stderr.txt').write_bytes(cli.stderr)
        assert cli.returncode == 0, f'CLI exit {cli.returncode}'
        expected = reports(cli.stdout)
        actual = bridge(model, commands, name)
        assert expected and actual == expected, 'CLI/bridge report mismatch'
        states = [line for line in actual if line.startswith(b'RELEASE_STATE')]
        assert len(states) == 2 and all(line.split()[-1] == b'0' for line in states), states
        results.append(f'PASS {name}: {len(actual)} exact report lines; energy/counts/check_count, body volume/target/pressure, every vertex coordinate; tolerance 0 at 17 digits')
    except Exception as error:
        results.append(f'FAIL {name}: {error}')
    print(results[-1], flush=True)
results.append('RESULT ' + ('FAIL' if any(line.startswith('FAIL') for line in results) else 'PASS'))
(OUT / 'checks.txt').write_text('\n'.join(results) + '\n', encoding='utf-8')
sys.exit(1 if results[-1] == 'RESULT FAIL' else 0)
